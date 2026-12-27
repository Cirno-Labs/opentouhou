#include "patches/update.h"

#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/io/file.h"
#include "core/io/path.h"
#include "core/io/reader.h"
#include "core/io/writer.h"

#include <stdarg.h>
#include <stdlib.h>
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

// Returns the path of <dir>/<game>/<name><suffix>.
static const char *M_PatchPath(
    ARENA *const arena, const char *const dir, const char *const game,
    const char *const name, const char *const suffix)
{
    const char *const file = M_Format(arena, "%s%s", name, suffix);
    return M_Join(arena, M_Join(arena, dir, game), file);
}

static RESULT M_WriteFile(
    const char *const path, const void *const data, const size_t size)
{
    WRITER writer;
    MUST(Writer_OpenFile(&writer, path));
    Writer_WriteBytes(&writer, data, size);
    return Writer_Close(&writer);
}

// Checks that data is a zip archive with patch.ini at its root, writes it
// to <name>.zip.part, renames that over <name>.zip, and writes the stamp.
// A patch without a stamp leaves no stamp file, so that it is never
// current.
static RESULT M_Install(
    ARENA *const arena, const char *const dir, const char *const game,
    const PATCH_REMOTE *const patch, const uint8_t *const data,
    const size_t size)
{
    const char *const zip = M_PatchPath(arena, dir, game, patch->name, ".zip");
    READER reader;
    Reader_OpenBuffer(&reader, data, size, zip);
    const PATCH_MANIFEST *manifest;
    MUST(PatchFormat_ReadArchive(&reader, patch->name, arena, &manifest));
    const char *const part = M_Format(arena, "%s.part", zip);
    const char *const stamp =
        M_PatchPath(arena, dir, game, patch->name, PATCH_STAMP_SUFFIX);
    RESULT result = M_WriteFile(part, data, size);
    if (IS_OK(result)) {
        result = File_Remove(stamp);
    }
    if (IS_OK(result)) {
        result = File_Rename(part, zip);
    }
    if (!IS_OK(result)) {
        Result_Ignore(File_Remove(part));
        return result;
    }
    if (patch->stamp == nullptr) {
        return OK;
    }
    return M_WriteFile(stamp, patch->stamp, strlen(patch->stamp));
}

static RESULT M_Update(
    ARENA *const arena, const char *const dir, const char *const game,
    const PATCH_REMOTE *const patch, const PATCH_FETCH_FN fetch,
    const M_PROGRESS *const progress)
{
    MUST(File_MakeDir(M_Join(arena, dir, game)));
    PATCH_FETCH fetched = { .url = patch->url };
    const PATCH_FETCH_PROGRESS reports = {
        .received = M_ReportReceived,
        .context = (void *)progress,
    };
    fetch(&fetched, 1, &reports);
    RESULT result = fetched.result;
    fetched.result = OK;
    if (IS_OK(result)) {
        result = M_Install(arena, dir, game, patch, fetched.data, fetched.size);
    }
    PatchFetch_Free(&fetched);
    return result;
}

bool PatchUpdate_IsCurrent(
    const char *const dir, const char *const game,
    const PATCH_REMOTE *const patch)
{
    if (patch->stamp == nullptr) {
        return false;
    }
    ARENA arena;
    Arena_Create(&arena, "stamp", M_ARENA_SIZE);
    const char *const zip = M_PatchPath(&arena, dir, game, patch->name, ".zip");
    const char *const path =
        M_PatchPath(&arena, dir, game, patch->name, PATCH_STAMP_SUFFIX);
    bool current = false;
    READER reader;
    if (File_Exists(zip) && File_Exists(path)
        && Result_Ignore(Reader_OpenFile(&reader, path))) {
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
    const char *const dir, const char *const game,
    const PATCH_REMOTE *const patch, const PATCH_FETCH_FN fetch,
    const PATCH_EVENTS *const events, const PATCH_ENTRY *const entry)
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
    const RESULT result = M_Update(&arena, dir, game, patch, fetch, &progress);
    Arena_Free(&arena);
    return result;
}

static int M_CompareNames(const void *const a, const void *const b)
{
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

// Returns the name of the patch that the entry file of a game folder
// holds, or nullptr when it holds none.
static const char *M_InstalledName(
    ARENA *const arena, const char *const game_dir, const char *const file)
{
    if (Str_EndsWith(file, ".zip")) {
        const int length = (int)(strlen(file) - strlen(".zip"));
        const char *const name = M_Format(arena, "%.*s", length, file);
        return PatchFormat_IsSafeName(name) ? name : nullptr;
    }
    const char *const folder = M_Join(arena, game_dir, file);
    return File_Exists(M_Join(arena, folder, "patch.ini")) ? file : nullptr;
}

RESULT PatchUpdate_ListInstalled(
    const char *const dir, const char *const game, ARENA *const arena,
    PATCH_NAMES *const out)
{
    Array_Create(out, Arena_Allocator(arena));
    const char *const game_dir = M_Join(arena, dir, game);
    if (!File_Exists(game_dir)) {
        return OK;
    }
    FILE_LIST files;
    MUST(File_ListDir(game_dir, Arena_Allocator(arena), &files));
    for (int32_t i = 0; i < files.count; i++) {
        const char *const name =
            M_InstalledName(arena, game_dir, files.items[i]);
        if (name != nullptr) {
            Array_Append(out, name);
        }
    }
    if (out->count > 1) {
        qsort(
            out->items, (size_t)out->count, sizeof(*out->items),
            M_CompareNames);
    }
    int32_t kept = 0;
    for (int32_t i = 0; i < out->count; i++) {
        if (kept == 0 || strcmp(out->items[kept - 1], out->items[i]) != 0) {
            out->items[kept++] = out->items[i];
        }
    }
    out->count = kept;
    return OK;
}

RESULT PatchUpdate_RemovePatch(
    const char *const dir, const char *const game, const char *const name)
{
    ARENA arena;
    Arena_Create(&arena, "remove", M_ARENA_SIZE);
    RESULT result = File_Remove(M_PatchPath(&arena, dir, game, name, ".zip"));
    if (IS_OK(result)) {
        result = File_Remove(
            M_PatchPath(&arena, dir, game, name, PATCH_STAMP_SUFFIX));
    }
    Arena_Free(&arena);
    return result;
}
