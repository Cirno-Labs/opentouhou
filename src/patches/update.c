#include "patches/update.h"

#include "core/archive.h"
#include "core/archive/formats/zip.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/io/file.h"
#include "core/io/path.h"
#include "core/io/reader.h"
#include "core/io/writer.h"

#include <stdarg.h>
#include <string.h>

// Sets the size of the arena of one update or removal, which holds paths.
#define M_ARENA_SIZE ((size_t)16 * 1024 * 1024)

typedef struct {
    const PATCH_EVENTS *events;
    const PATCH_ENTRY *entry;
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

static void M_ReportReceived(
    void *const context, const PATCH_FETCH *const fetch, const size_t received,
    const size_t expected)
{
    const M_PROGRESS *const progress = context;
    const PATCH_EVENTS *const events = progress->events;
    if (events->patch_progress != nullptr) {
        events->patch_progress(
            events->user, progress->entry, received, expected);
    }
}

// Removes the file or the folder at path with everything in it.
static RESULT M_RemoveTree(const char *const path, ARENA *const arena)
{
    if (!File_Exists(path)) {
        return OK;
    }
    FILE_LIST names;
    if (Result_Ignore(File_ListDir(path, Arena_Allocator(arena), &names))) {
        for (int32_t i = 0; i < names.count; i++) {
            MUST(M_RemoveTree(M_Join(arena, path, names.items[i]), arena));
        }
    }
    return File_Remove(path);
}

static RESULT M_WriteEntry(
    ARCHIVE *const archive, const ARCHIVE_ENTRY *const entry,
    const char *const path)
{
    uint8_t *data;
    MUST(Archive_Read(archive, entry, &data));
    const size_t size = ArchiveEntry_GetSize(entry);
    WRITER writer;
    RESULT result = Writer_OpenFile(&writer, path);
    if (IS_OK(result)) {
        Writer_WriteBytes(&writer, data, size);
        result = Writer_Close(&writer);
    }
    Allocator_Free(&g_HeapAllocator, data, size);
    return result;
}

// Writes every entry of archive below "<name>/" into the folder staged.
static RESULT M_Unpack(
    ARCHIVE *const archive, const char *const name, const char *const staged,
    ARENA *const arena)
{
    const char *const prefix = M_Format(arena, "%s/", name);
    MUST(File_MakeDir(staged));
    for (int32_t i = 0; i < Archive_GetCount(archive); i++) {
        const ARCHIVE_ENTRY *const entry = Archive_GetEntry(archive, i);
        const char *const entry_name = ArchiveEntry_GetName(entry);
        FAIL_IF(
            !Str_StartsWith(entry_name, prefix), "%s is outside %s", entry_name,
            prefix);
        char *const relative =
            M_Format(arena, "%s", entry_name + strlen(prefix));
        const size_t length = strlen(relative);
        const bool folder = length > 0 && relative[length - 1] == '/';
        if (folder) {
            relative[length - 1] = '\0';
        }
        if (relative[0] == '\0') {
            continue;
        }
        FAIL_IF(
            !PatchFormat_IsSafePath(relative), "%s is not a valid path",
            entry_name);
        char *const path = M_Join(arena, staged, relative);
        if (folder) {
            MUST(File_MakeDir(path));
            continue;
        }
        char *const parent = M_Format(arena, "%s", path);
        *strrchr(parent, '/') = '\0';
        MUST(File_MakeDir(parent));
        MUST(M_WriteEntry(archive, entry, path), "%s", entry_name);
    }
    FAIL_IF(
        !File_Exists(M_Join(arena, staged, "patch.ini")), "there is no %s",
        M_Format(arena, "%spatch.ini", prefix));
    return OK;
}

static RESULT M_WriteStamp(const char *const path, const char *const stamp)
{
    WRITER writer;
    MUST(Writer_OpenFile(&writer, path));
    Writer_WriteBytes(&writer, stamp, strlen(stamp));
    return Writer_Close(&writer);
}

// Unpacks the archive data of the patch into the folder staged, with its
// stamp.
static RESULT M_Stage(
    const uint8_t *const data, const size_t size,
    const PATCH_REMOTE *const patch, const char *const staged,
    ARENA *const arena)
{
    READER reader;
    const char *const file = M_Format(arena, "%s.zip", patch->name);
    Reader_OpenBuffer(&reader, data, size, file);
    ARCHIVE *archive;
    MUST(Archive_Open(&g_ZipFormat, &reader, &g_HeapAllocator, &archive));
    RESULT result = M_Unpack(archive, patch->name, staged, arena);
    Archive_Close(archive);
    if (IS_OK(result) && patch->stamp != nullptr) {
        result =
            M_WriteStamp(M_Join(arena, staged, PATCH_STAMP_FILE), patch->stamp);
    }
    return result;
}

static RESULT M_Update(
    ARENA *const arena, const char *const dir, const PATCH_REMOTE *const patch,
    const PATCH_FETCH_FN fetch, const M_PROGRESS *const progress)
{
    MUST(File_MakeDir(dir));
    PATCH_FETCH fetched = { .url = patch->url };
    const PATCH_FETCH_PROGRESS reports = {
        .received = M_ReportReceived,
        .context = (void *)progress,
    };
    fetch(&fetched, 1, &reports);
    RESULT result = fetched.result;
    fetched.result = OK;
    const char *const target = M_Join(arena, dir, patch->name);
    const char *const staged = M_Format(arena, "%s.new", target);
    if (IS_OK(result)) {
        result = M_RemoveTree(staged, arena);
    }
    if (IS_OK(result)) {
        result = M_Stage(fetched.data, fetched.size, patch, staged, arena);
    }
    PatchFetch_Free(&fetched);
    if (IS_OK(result)) {
        result = M_RemoveTree(target, arena);
    }
    if (IS_OK(result)) {
        return File_Rename(staged, target);
    }
    Result_Ignore(M_RemoveTree(staged, arena));
    return result;
}

bool PatchUpdate_IsCurrent(
    const char *const dir, const PATCH_REMOTE *const patch)
{
    if (patch->stamp == nullptr) {
        return false;
    }
    ARENA arena;
    Arena_Create(&arena, "stamp", M_ARENA_SIZE);
    const char *const folder = M_Join(&arena, dir, patch->name);
    const char *const path = M_Join(&arena, folder, PATCH_STAMP_FILE);
    bool current = false;
    READER reader;
    if (File_Exists(path) && Result_Ignore(Reader_OpenFile(&reader, path))) {
        const size_t size = Reader_Size(&reader);
        const char *const stamp =
            Reader_ReadAlloc(&reader, size, Arena_Allocator(&arena));
        current = Result_Ignore(Reader_Result(&reader))
            && size == strlen(patch->stamp)
            && memcmp(stamp, patch->stamp, size) == 0;
        Reader_Close(&reader);
    }
    Arena_Free(&arena);
    return current;
}

RESULT PatchUpdate_Patch(
    const char *const dir, const PATCH_REMOTE *const patch,
    const PATCH_FETCH_FN fetch, const PATCH_EVENTS *const events,
    const PATCH_ENTRY *const entry)
{
    const PATCH_EVENTS none = {};
    ARENA arena;
    Arena_Create(&arena, "update", M_ARENA_SIZE);
    const M_PROGRESS progress = {
        .events = events != nullptr ? events : &none,
        .entry = entry,
    };
    if (progress.events->patch_started != nullptr) {
        progress.events->patch_started(progress.events->user, entry);
    }
    const RESULT result = M_Update(&arena, dir, patch, fetch, &progress);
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

RESULT PatchUpdate_RemovePatch(const char *const dir, const char *const name)
{
    ARENA arena;
    Arena_Create(&arena, "remove", M_ARENA_SIZE);
    const RESULT result = M_RemoveTree(M_Join(&arena, dir, name), &arena);
    Arena_Free(&arena);
    return result;
}
