#include "patches/update.h"

#include "core/base/string.h"
#include "core/hash/sha256.h"
#include "core/io/file.h"
#include "core/io/path.h"
#include "core/io/reader.h"
#include "core/io/writer.h"
#include "core/json/parse.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Sets how many files are fetched into memory before they are written.
#define M_FETCH_BATCH 32

// Sets the largest files.txt that an update accepts.
#define M_MAX_FILE_LIST_SIZE ((size_t)8 * 1024 * 1024)

// Sets the size of the arena of one update, which holds files.txt and the
// paths of its files, or files.js for a removal of the old layout.
#define M_ARENA_SIZE ((size_t)64 * 1024 * 1024)

typedef enum {
    M_ENTRY_KEEP,
    M_ENTRY_FETCH,
    M_ENTRY_ARRIVED,
    M_ENTRY_DELETE,
} M_ENTRY_STATE;

typedef struct {
    const char *path;
    char *file;
    char *part;
    const char *sha256;
    uint64_t size;
    M_ENTRY_STATE state;
} M_ENTRY;

typedef ARRAY(M_ENTRY) M_ENTRY_LIST;

typedef struct {
    const PATCH_EVENTS *events;
    const PATCH_ENTRY *entry;
    // Holds the batch that is being fetched, to check each file as it ends.
    const PATCH_FETCH *fetches;
    M_ENTRY *const *batch;
} M_PROGRESS;

static char *M_Join(
    ARENA *const arena, const char *const a, const char *const b)
{
    return Path_Join(Arena_Allocator(arena), a, b);
}

PRINTF_FORMAT(2, 3)
static char *M_Format(ARENA *const arena, const char *const fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    char *const heap = Str_FormatV(fmt, args);
    va_end(args);
    char *const copy = Str_DupWith(Arena_Allocator(arena), heap);
    Mem_Free(heap);
    return copy;
}

static bool M_IsWanted(
    const char *const path, const char *const *const games,
    const int32_t game_count)
{
    const char *const slash = strchr(path, '/');
    if (slash == nullptr) {
        return true;
    }
    for (int32_t i = 0; i < game_count; i++) {
        const size_t length = strlen(games[i]);
        if ((size_t)(slash - path) == length
            && strncmp(path, games[i], length) == 0) {
            return true;
        }
    }
    return false;
}

// Returns the URL of path below folder, with every byte other than an
// unreserved byte or '/' percent-escaped, and the SHA-256 of the file as
// its query.
static char *M_FileUrl(
    ARENA *const arena, const char *const folder, const char *const path,
    const char *const sha256)
{
    static const char hex[] = "0123456789ABCDEF";
    const size_t folder_length = strlen(folder);
    const size_t query_size = sizeof("?sha256=") + SHA256_HEX_SIZE;
    char *const url =
        Arena_Alloc(arena, folder_length + strlen(path) * 3 + query_size);
    memcpy(url, folder, folder_length);
    char *out = url + folder_length;
    for (const unsigned char *c = (const unsigned char *)path; *c != '\0';
         c++) {
        if ((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z')
            || (*c >= '0' && *c <= '9') || strchr("-._~/", *c) != nullptr) {
            *out++ = (char)*c;
        } else {
            *out++ = '%';
            *out++ = hex[*c >> 4];
            *out++ = hex[*c & 15];
        }
    }
    snprintf(out, query_size, "?sha256=%s", sha256);
    return url;
}

// Returns whether data has size and the SHA-256 sha256.
static bool M_Matches(
    const void *const data, const size_t size, const uint64_t expected_size,
    const char *const sha256)
{
    if (size != expected_size) {
        return false;
    }
    char hex[SHA256_HEX_SIZE];
    Sha256_ComputeHex(data, size, hex);
    return strcmp(hex, sha256) == 0;
}

// Returns whether the file at path has size and the SHA-256 sha256.
static bool M_FileMatches(
    const char *const path, const uint64_t size, const char *const sha256)
{
    READER reader;
    if (!File_Exists(path) || !Result_Ignore(Reader_OpenFile(&reader, path))) {
        return false;
    }
    if (Reader_Size(&reader) != size) {
        Reader_Close(&reader);
        Result_Ignore(Reader_Result(&reader));
        return false;
    }
    void *const data =
        Reader_ReadAlloc(&reader, (size_t)size, &g_HeapAllocator);
    Reader_Close(&reader);
    const bool matches = Result_Ignore(Reader_Result(&reader))
        && M_Matches(data, (size_t)size, size, sha256);
    Mem_Free(data);
    return matches;
}

static RESULT M_WriteFile(
    const char *const path, const void *const data, const size_t size)
{
    WRITER writer;
    MUST(Writer_OpenFile(&writer, path));
    const uint8_t *const bytes = data;
    for (size_t i = 0; i < size; i++) {
        Writer_WriteU8(&writer, bytes[i]);
    }
    return Writer_Close(&writer);
}

static RESULT M_MakeParent(ARENA *const arena, const char *const path)
{
    char *const parent = M_Format(arena, "%s", path);
    char *const slash = strrchr(parent, '/');
    if (slash == nullptr) {
        return OK;
    }
    *slash = '\0';
    return File_MakeDir(parent);
}

// Reads files.txt into entries, with each file to keep or to fetch, and
// each file that old, the files.txt installed before, lists and files does
// not, to delete.
static RESULT M_ReadEntries(
    ARENA *const arena, const char *const patch_dir,
    const PATCH_FILE_INFO_LIST *const files,
    const PATCH_FILE_INFO_LIST *const old, const char *const *const games,
    const int32_t game_count, M_ENTRY_LIST *const entries)
{
    for (int32_t i = 0; i < files->count; i++) {
        const PATCH_FILE_INFO *const info = &files->items[i];
        if (!M_IsWanted(info->path, games, game_count)) {
            continue;
        }
        M_ENTRY entry = {
            .path = info->path,
            .file = M_Join(arena, patch_dir, info->path),
            .sha256 = info->sha256,
            .size = info->size,
            .state = M_ENTRY_FETCH,
        };
        entry.part = M_Format(arena, "%s.part", entry.file);
        MUST(File_Remove(entry.part));
        if (M_FileMatches(entry.file, entry.size, entry.sha256)) {
            entry.state = M_ENTRY_KEEP;
        }
        Array_Append(entries, entry);
    }
    for (int32_t i = 0; i < old->count; i++) {
        const char *const path = old->items[i].path;
        bool listed = false;
        for (int32_t j = 0; j < files->count && !listed; j++) {
            listed = strcmp(files->items[j].path, path) == 0;
        }
        if (!listed) {
            M_ENTRY entry = {
                .path = path,
                .file = M_Join(arena, patch_dir, path),
                .state = M_ENTRY_DELETE,
            };
            entry.part = M_Format(arena, "%s.part", entry.file);
            MUST(File_Remove(entry.part));
            Array_Append(entries, entry);
        }
    }
    return OK;
}

// Takes one batch of fetched files: writes each that has the right size
// and SHA-256 to its .part file. Keeps the first failure in *first.
static void M_TakeBatch(
    ARENA *const arena, PATCH_FETCH *const fetches, M_ENTRY **const batch,
    const int32_t count, RESULT *const first)
{
    for (int32_t i = 0; i < count; i++) {
        M_ENTRY *const entry = batch[i];
        PATCH_FETCH *const fetch = &fetches[i];
        RESULT result = fetch->result;
        fetch->result = OK;
        if (IS_OK(result)
            && !M_Matches(
                fetch->data, fetch->size, entry->size, entry->sha256)) {
            result = FAIL(
                "%s does not have the size and SHA-256 of files.txt",
                fetch->url);
        }
        if (IS_OK(result)) {
            result = M_MakeParent(arena, entry->part);
        }
        if (IS_OK(result)) {
            result = M_WriteFile(entry->part, fetch->data, fetch->size);
        }
        PatchFetch_Free(fetch);
        if (IS_OK(result)) {
            entry->state = M_ENTRY_ARRIVED;
        } else if (IS_OK(*first)) {
            *first = result;
        } else {
            Result_Ignore(result);
        }
    }
}

static void M_ReportReceived(
    void *const context, const PATCH_FETCH *const fetch, const size_t received,
    const size_t expected)
{
    const M_PROGRESS *const progress = context;
    const PATCH_EVENTS *const events = progress->events;
    if (events->file_progress != nullptr) {
        events->file_progress(
            events->user, progress->entry,
            progress->batch[fetch - progress->fetches]->path, received,
            expected);
    }
}

static void M_ReportEnded(void *const context, const PATCH_FETCH *const fetch)
{
    const M_PROGRESS *const progress = context;
    const PATCH_EVENTS *const events = progress->events;
    const M_ENTRY *const entry = progress->batch[fetch - progress->fetches];
    if (events->file_done != nullptr
        && M_Matches(fetch->data, fetch->size, entry->size, entry->sha256)) {
        events->file_done(events->user, progress->entry, entry->path);
    }
}

// Fetches every entry still to fetch.
static RESULT M_FetchEntries(
    ARENA *const arena, const PATCH_REMOTE *const patch,
    const PATCH_FETCH_FN fetch, M_PROGRESS *const progress,
    M_ENTRY_LIST *const entries)
{
    int32_t total = 0;
    for (int32_t i = 0; i < entries->count; i++) {
        total += entries->items[i].state == M_ENTRY_FETCH;
    }
    const PATCH_EVENTS *const events = progress->events;
    if (total > 0 && events->patch_started != nullptr) {
        events->patch_started(events->user, progress->entry, total);
    }
    const PATCH_FETCH_PROGRESS fetch_progress = {
        .received = M_ReportReceived,
        .ended = M_ReportEnded,
        .context = progress,
    };
    RESULT first = OK;
    int32_t index = 0;
    while (true) {
        M_ENTRY *batch[M_FETCH_BATCH];
        PATCH_FETCH fetches[M_FETCH_BATCH] = {};
        int32_t count = 0;
        for (; index < entries->count && count < M_FETCH_BATCH; index++) {
            M_ENTRY *const entry = &entries->items[index];
            if (entry->state == M_ENTRY_FETCH) {
                fetches[count].url =
                    M_FileUrl(arena, patch->url, entry->path, entry->sha256);
                batch[count++] = entry;
            }
        }
        if (count == 0) {
            break;
        }
        progress->fetches = fetches;
        progress->batch = batch;
        fetch(fetches, count, &fetch_progress);
        M_TakeBatch(arena, fetches, batch, count, &first);
    }
    int32_t missing = 0;
    for (int32_t i = 0; i < entries->count; i++) {
        missing += entries->items[i].state == M_ENTRY_FETCH;
    }
    if (missing == 0) {
        Result_Ignore(first);
        return OK;
    }
    for (int32_t i = 0; i < entries->count; i++) {
        if (entries->items[i].state == M_ENTRY_ARRIVED) {
            Result_Ignore(File_Remove(entries->items[i].part));
        }
    }
    return Result_Prefix(first, "%d files did not arrive", missing);
}

// Fetches the files.txt of the patch and parses it into out.
static RESULT M_FetchFileList(
    ARENA *const arena, const PATCH_REMOTE *const patch,
    const PATCH_FETCH_FN fetch, const uint8_t **const text, size_t *const size,
    PATCH_FILE_INFO_LIST *const out)
{
    PATCH_FETCH list = { .url = M_Format(arena, "%sfiles.txt", patch->url) };
    fetch(&list, 1, nullptr);
    const RESULT result = list.result;
    list.result = OK;
    if (IS_OK(result) && list.size > M_MAX_FILE_LIST_SIZE) {
        PatchFetch_Free(&list);
        return FAIL("files.txt is larger than %zu bytes", M_MAX_FILE_LIST_SIZE);
    }
    if (!IS_OK(result)) {
        PatchFetch_Free(&list);
        return result;
    }
    uint8_t *const copy = Arena_Alloc(arena, list.size + 1);
    if (list.size > 0) {
        memcpy(copy, list.data, list.size);
    }
    *text = copy;
    *size = list.size;
    PatchFetch_Free(&list);
    MUST(
        PatchFormat_ParseFiles((const char *)copy, *size, arena, out),
        "files.txt");
    return OK;
}

static RESULT M_Update(
    ARENA *const arena, const char *const dir, const PATCH_REMOTE *const patch,
    const char *const *const games, const int32_t game_count,
    const PATCH_FETCH_FN fetch, M_PROGRESS *const progress,
    PATCH_COUNTS *const counts)
{
    const char *const patch_dir = M_Join(arena, dir, patch->name);
    MUST(File_MakeDir(patch_dir));
    const uint8_t *list_text;
    size_t list_size;
    PATCH_FILE_INFO_LIST files;
    MUST(M_FetchFileList(arena, patch, fetch, &list_text, &list_size, &files));
    const char *const list_path = M_Join(arena, patch_dir, "files.txt");
    PATCH_FILE_INFO_LIST old;
    if (!File_Exists(list_path)
        || !Result_Ignore(PatchFormat_LoadFiles(list_path, arena, &old))) {
        Array_Create(&old, Arena_Allocator(arena));
    }
    M_ENTRY_LIST entries;
    Array_Create(&entries, Arena_Allocator(arena));
    MUST(M_ReadEntries(
        arena, patch_dir, &files, &old, games, game_count, &entries));
    MUST(M_FetchEntries(arena, patch, fetch, progress, &entries));
    for (int32_t i = 0; i < entries.count; i++) {
        const M_ENTRY *const entry = &entries.items[i];
        if (entry->state == M_ENTRY_ARRIVED) {
            MUST(File_Rename(entry->part, entry->file));
            counts->downloaded++;
        } else if (entry->state == M_ENTRY_KEEP) {
            counts->up_to_date++;
        } else if (entry->state == M_ENTRY_DELETE && File_Exists(entry->file)) {
            MUST(File_Remove(entry->file));
            counts->removed++;
        }
    }
    MUST(M_WriteFile(list_path, list_text, list_size));
    MUST(M_WriteFile(
        M_Join(arena, patch_dir, "patch.ini"), patch->text, patch->size));
    return OK;
}

static RESULT M_HasGameFiles(
    ARENA *const arena, const PATCH_REMOTE *const patch,
    const char *const *const games, const int32_t game_count,
    const PATCH_FETCH_FN fetch, bool *const out)
{
    const uint8_t *text;
    size_t size;
    PATCH_FILE_INFO_LIST files;
    MUST(M_FetchFileList(arena, patch, fetch, &text, &size, &files));
    for (int32_t i = 0; i < files.count; i++) {
        const char *const path = files.items[i].path;
        if (strchr(path, '/') != nullptr
            && M_IsWanted(path, games, game_count)) {
            *out = true;
            return OK;
        }
    }
    return OK;
}

RESULT PatchUpdate_HasGameFiles(
    const PATCH_REMOTE *const patch, const char *const *const games,
    const int32_t game_count, const PATCH_FETCH_FN fetch, bool *const out)
{
    *out = false;
    ARENA arena;
    Arena_Create(&arena, "files", M_ARENA_SIZE);
    const RESULT result =
        M_HasGameFiles(&arena, patch, games, game_count, fetch, out);
    Arena_Free(&arena);
    return result;
}

// Fetches each file whose size or SHA-256 differs from files.txt into its
// .part file, and moves the files into place only once all have arrived,
// so a failed update changes nothing. files.txt and patch.ini come last.
RESULT PatchUpdate_Patch(
    const char *const dir, const PATCH_REMOTE *const patch,
    const char *const *const games, const int32_t game_count,
    const PATCH_FETCH_FN fetch, const PATCH_EVENTS *const events,
    const PATCH_ENTRY *const entry, PATCH_COUNTS *const counts)
{
    *counts = (PATCH_COUNTS) {};
    const PATCH_EVENTS none = {};
    M_PROGRESS progress = {
        .events = events != nullptr ? events : &none,
        .entry = entry,
    };
    ARENA arena;
    Arena_Create(&arena, "update", M_ARENA_SIZE);
    const RESULT result = M_Update(
        &arena, dir, patch, games, game_count, fetch, &progress, counts);
    Arena_Free(&arena);
    return result;
}

RESULT PatchUpdate_ListInstalled(
    const char *const dir, ARENA *const arena, PATCH_NAMES *const out)
{
    Array_Create(out, Arena_Allocator(arena));
    if (!File_Exists(dir)) {
        return OK;
    }
    FILE_LIST names;
    MUST(File_ListDir(dir, Arena_Allocator(arena), &names));
    for (int32_t i = 0; i < names.count; i++) {
        const char *const patch_dir = M_Join(arena, dir, names.items[i]);
        if (File_Exists(M_Join(arena, patch_dir, "patch.ini"))) {
            Array_Append(out, names.items[i]);
        }
    }
    return OK;
}

RESULT PatchUpdate_ListOld(
    const char *const dir, ARENA *const arena, PATCH_NAMES *const out)
{
    Array_Create(out, Arena_Allocator(arena));
    if (!File_Exists(dir)) {
        return OK;
    }
    FILE_LIST repos;
    MUST(File_ListDir(dir, Arena_Allocator(arena), &repos));
    for (int32_t i = 0; i < repos.count; i++) {
        const char *const repo_dir = M_Join(arena, dir, repos.items[i]);
        FILE_LIST names;
        if (!Result_Ignore(
                File_ListDir(repo_dir, Arena_Allocator(arena), &names))) {
            continue;
        }
        for (int32_t j = 0; j < names.count; j++) {
            const char *const patch_dir =
                M_Join(arena, repo_dir, names.items[j]);
            if (File_Exists(M_Join(arena, patch_dir, "patch.js"))) {
                Array_Append(
                    out,
                    M_Format(arena, "%s/%s", repos.items[i], names.items[j]));
            }
        }
    }
    return OK;
}

static int M_CompareLength(const void *const a, const void *const b)
{
    const size_t length_a = strlen(*(char *const *)a);
    const size_t length_b = strlen(*(char *const *)b);
    return length_a < length_b ? 1 : length_a > length_b ? -1 : 0;
}

typedef ARRAY(char *) M_FOLDERS;

// Removes the file path of the patch in patch_dir, with its .part file,
// and adds the folders above it, up to patch_dir, to folders.
static RESULT M_RemoveFile(
    ARENA *const arena, const char *const patch_dir, const char *const path,
    M_FOLDERS *const folders)
{
    if (!PatchFormat_IsSafePath(path)) {
        return OK;
    }
    char *const file = M_Join(arena, patch_dir, path);
    MUST(File_Remove(file));
    MUST(File_Remove(M_Format(arena, "%s.part", file)));
    const size_t root = strlen(file) - strlen(path);
    for (char *slash = strrchr(file, '/');
         slash != nullptr && (size_t)(slash - file) > root;
         slash = strrchr(file, '/')) {
        *slash = '\0';
        Array_Append(folders, M_Format(arena, "%s", file));
    }
    return OK;
}

// Removes the record files of a patch, then folders deepest first and
// patch_dir, each only when it is empty.
static RESULT M_RemoveFolders(
    const char *const patch_dir, const char *const *const records,
    M_FOLDERS *const folders)
{
    for (int32_t i = 0; records[i] != nullptr; i++) {
        MUST(File_Remove(records[i]));
    }
    if (folders->count > 1) {
        qsort(
            folders->items, (size_t)folders->count, sizeof(folders->items[0]),
            M_CompareLength);
    }
    for (int32_t i = 0; i < folders->count; i++) {
        Result_Ignore(File_Remove(folders->items[i]));
    }
    Result_Ignore(File_Remove(patch_dir));
    return OK;
}

static RESULT M_Remove(
    ARENA *const arena, const char *const dir, const char *const name)
{
    const char *const patch_dir = M_Join(arena, dir, name);
    M_FOLDERS folders;
    Array_Create(&folders, Arena_Allocator(arena));
    const char *const list_path = M_Join(arena, patch_dir, "files.txt");
    PATCH_FILE_INFO_LIST files;
    if (File_Exists(list_path)
        && Result_Ignore(PatchFormat_LoadFiles(list_path, arena, &files))) {
        for (int32_t i = 0; i < files.count; i++) {
            MUST(M_RemoveFile(arena, patch_dir, files.items[i].path, &folders));
        }
    }
    const char *const records[] = {
        list_path,
        M_Join(arena, patch_dir, "patch.ini"),
        nullptr,
    };
    return M_RemoveFolders(patch_dir, records, &folders);
}

RESULT PatchUpdate_RemovePatch(const char *const dir, const char *const name)
{
    ARENA arena;
    Arena_Create(&arena, "remove", M_ARENA_SIZE);
    const RESULT result = M_Remove(&arena, dir, name);
    Arena_Free(&arena);
    return result;
}

static RESULT M_RemoveOld(
    ARENA *const arena, const char *const dir, const char *const id)
{
    const char *const patch_dir = M_Join(arena, dir, id);
    M_FOLDERS folders;
    Array_Create(&folders, Arena_Allocator(arena));
    const char *const files_js = M_Join(arena, patch_dir, "files.js");
    READER reader;
    if (File_Exists(files_js)
        && Result_Ignore(Reader_OpenFile(&reader, files_js))) {
        const size_t size = Reader_Size(&reader);
        char *const text =
            Reader_ReadAlloc(&reader, size, Arena_Allocator(arena));
        Reader_Close(&reader);
        JSON_VALUE *files = nullptr;
        if (Result_Ignore(Reader_Result(&reader))
            && Result_Ignore(
                Json_Parse(text, size, Arena_Allocator(arena), &files))
            && files->type == JSON_OBJECT) {
            for (int32_t i = 0; i < files->object.count; i++) {
                MUST(M_RemoveFile(
                    arena, patch_dir, files->object.members[i].key, &folders));
            }
        }
    }
    const char *const records[] = {
        files_js,
        M_Join(arena, patch_dir, "patch.js"),
        nullptr,
    };
    MUST(M_RemoveFolders(patch_dir, records, &folders));
    char *const repo_dir = M_Format(arena, "%s", patch_dir);
    *strrchr(repo_dir, '/') = '\0';
    FILE_LIST left;
    MUST(File_ListDir(repo_dir, Arena_Allocator(arena), &left));
    if (left.count == 1 && strcmp(left.items[0], "repo.js") == 0) {
        MUST(File_Remove(M_Join(arena, repo_dir, "repo.js")));
    }
    Result_Ignore(File_Remove(repo_dir));
    return OK;
}

RESULT PatchUpdate_RemoveOld(const char *const dir, const char *const id)
{
    ARENA arena;
    Arena_Create(&arena, "remove", M_ARENA_SIZE);
    const RESULT result = M_RemoveOld(&arena, dir, id);
    Arena_Free(&arena);
    return result;
}
