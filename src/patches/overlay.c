#include "patches/overlay.h"

#include "patches/format.h"

#include "core/archive.h"
#include "core/archive/formats/zip.h"
#include "core/base/arena.h"
#include "core/base/array.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/image.h"
#include "core/io/file.h"
#include "core/io/reader.h"
#include "core/vfs.h"
#include "core/vfs/normalize.h"
#include "stg/anm_image.h"
#include "stg/translator/anm.h"

#include <string.h>

#define M_FONT_DIR "opentouhou/fonts"
#define M_FONT_PREFIX M_FONT_DIR "/"
// Sets the size of the arena that holds one patch.ini.
#define M_ARENA_SIZE ((size_t)1024 * 1024)
// Sets the longest chain of patches that need patches.
#define M_MAX_DEPTH 16

typedef ARRAY(char *) M_IDS;

typedef struct {
    // Holds the source that this one extends.
    VFS_SOURCE base;

    // Mounts each patch folder at "", the highest patch on top.
    VFS *patches;

    // Holds the game's id, the name of its folder in each patch.
    char *game;

    // Copies OVERLAY_GAME's by_last_component.
    bool by_last_component;

    // Copies OVERLAY_GAME's embeds_images.
    bool embeds_images;

    // Holds the game's files, which mount this source.
    VFS *files;

    // Tells whether a read of files is going on below this source.
    bool reading_below;
} M_SOURCE;

static bool M_Has(const M_IDS *const ids, const char *const id)
{
    for (int32_t i = 0; i < ids->count; i++) {
        if (strcmp(ids->items[i], id) == 0) {
            return true;
        }
    }
    return false;
}

// Adds to order the patches that id of game_dir needs, then id, unless
// order has it.
static RESULT M_AddPatch(
    const char *const game_dir, const char *const id, const int32_t depth,
    M_IDS *const order)
{
    if (M_Has(order, id)) {
        return OK;
    }
    FAIL_IF(depth > M_MAX_DEPTH, "the patches of %s need each other", game_dir);
    ARENA arena;
    Arena_Create(&arena, "overlay patch", M_ARENA_SIZE);
    const PATCH_MANIFEST *manifest;
    RESULT result = PatchFormat_LoadPatch(game_dir, id, &arena, &manifest);
    for (int32_t i = 0; IS_OK(result) && i < manifest->needs.count; i++) {
        result =
            M_AddPatch(game_dir, manifest->needs.items[i], depth + 1, order);
    }
    Arena_Free(&arena);
    MUST(result, "%s", id);
    Array_Append(order, Str_Dup(id));
    return OK;
}

// Returns the path that the patch folders have the game file path under,
// or nullptr. Mem_Free releases it.
static char *M_FindPath(const M_SOURCE *const source, const char *const path)
{
    if (strncmp(path, M_FONT_PREFIX, strlen(M_FONT_PREFIX)) == 0) {
        char *const font = Str_Format("fonts/%s", path + strlen(M_FONT_PREFIX));
        if (Vfs_Exists(source->patches, font)) {
            return font;
        }
        Mem_Free(font);
        return nullptr;
    }
    char *const full = Str_Format("%s/%s", source->game, path);
    if (Vfs_Exists(source->patches, full)) {
        return full;
    }
    Mem_Free(full);
    const char *const slash = strrchr(path, '/');
    if (!source->by_last_component || slash == nullptr) {
        return nullptr;
    }
    char *const flat = Str_Format("%s/%s", source->game, slash + 1);
    if (Vfs_Exists(source->patches, flat)) {
        return flat;
    }
    Mem_Free(flat);
    return nullptr;
}

static bool M_IsAnm(const char *const path)
{
    return Str_EndsWith(path, ".anm");
}

// Returns the path of the patches' edits of the ANM file at path, or
// nullptr when no patch has one. Mem_Free releases it.
static char *M_FindEdits(const M_SOURCE *const source, const char *const path)
{
    const char *const slash = strrchr(path, '/');
    const char *const name = slash != nullptr ? slash + 1 : path;
    const int length = (int)(strlen(name) - strlen(".anm"));
    char *const edits =
        Str_Format("%s/anm/%.*s.toml", source->game, length, name);
    if (Vfs_Exists(source->patches, edits)) {
        return edits;
    }
    Mem_Free(edits);
    return nullptr;
}

static bool M_Contains(const VFS_SOURCE *const base, const char *const path)
{
    M_SOURCE *const source = (M_SOURCE *)base;
    const bool anm = M_IsAnm(path);
    if (anm && source->reading_below) {
        return false;
    }
    char *const found = M_FindPath(source, path);
    Mem_Free(found);
    if (found != nullptr || !anm) {
        return found != nullptr;
    }
    char *const edits = M_FindEdits(source, path);
    Mem_Free(edits);
    if (edits == nullptr && !source->embeds_images) {
        return false;
    }
    source->reading_below = true;
    const bool below = Vfs_Exists(source->files, path);
    source->reading_below = false;
    return below;
}

// Lays the picture of reader over the ANM_IMAGE user.
static RESULT M_LayPicture(
    void *const user, [[maybe_unused]] const char *const source_name,
    READER *const reader)
{
    IMAGE layer;
    MUST(Image_Decode(reader, &g_HeapAllocator, &layer));
    const RESULT result = AnmImage_Lay(user, &layer);
    Image_Free(&layer);
    return result;
}

// Lays every patch's picture of image's name over image, from the lowest
// patch up.
static RESULT M_LayPictures(void *const user, const ANM_IMAGE *const image)
{
    const M_SOURCE *const source = user;
    char *name = nullptr;
    if (!Result_Ignore(
            VfsNormalize_Path(image->name, &g_HeapAllocator, &name))) {
        return OK;
    }
    char *const found = M_FindPath(source, name);
    Mem_Free(name);
    const RESULT result = found != nullptr
        ? Vfs_OpenEach(
              source->patches, found, VFS_IN_MEMORY, M_LayPicture,
              (void *)image)
        : OK;
    Mem_Free(found);
    return result;
}

// Adds the edits of reader to the TRANSLATOR_ANM user.
static RESULT M_ReadEdits(
    void *const user, const char *const source_name, READER *const reader)
{
    const size_t size = Reader_Remaining(reader);
    char *const text = Reader_ReadAlloc(reader, size, &g_HeapAllocator);
    const RESULT read = Reader_Result(reader);
    if (IS_OK(read)) {
        TranslatorAnm_Read(user, text, size, source_name);
    }
    Mem_Free(text);
    return read;
}

// Opens the picture at the game path path from the highest patch, or else
// from below.
static RESULT M_OpenPicture(
    void *const user, const char *const path, IMAGE *const out)
{
    M_SOURCE *const source = user;
    char *name = nullptr;
    MUST(VfsNormalize_Path(path, &g_HeapAllocator, &name));
    char *const found = M_FindPath(source, name);
    READER file;
    RESULT opened;
    if (found != nullptr) {
        opened = Vfs_Open(source->patches, found, VFS_IN_MEMORY, &file);
        Mem_Free(found);
    } else {
        source->reading_below = true;
        opened = Vfs_Open(source->files, name, VFS_IN_MEMORY, &file);
        source->reading_below = false;
    }
    Mem_Free(name);
    MUST(opened, "%s", path);
    const RESULT decoded = Image_Decode(&file, &g_HeapAllocator, out);
    Reader_Close(&file);
    return decoded;
}

// Applies every patch's edits of the ANM file at path to its size bytes
// at *data, from the lowest patch up, replacing *data. Failures are logged,
// and *data then stays as it was.
static void M_EditAnm(
    M_SOURCE *const source, const char *const path, uint8_t **const data,
    size_t *const size)
{
    char *const found = M_FindEdits(source, path);
    if (found == nullptr) {
        return;
    }
    TRANSLATOR_ANM *const edit = TranslatorAnm_Create();
    const RESULT read =
        Vfs_OpenEach(source->patches, found, VFS_IN_MEMORY, M_ReadEdits, edit);
    Mem_Free(found);
    uint8_t *edited = nullptr;
    size_t edited_size = 0;
    RESULT applied = OK;
    if (IS_OK(read) && !TranslatorAnm_IsEmpty(edit)) {
        applied = TranslatorAnm_Apply(
            edit, *data, *size, M_OpenPicture, source, &edited, &edited_size);
    }
    TranslatorAnm_Free(edit);
    Result_Log(Result_Prefix(read, "%s", path), LOG_LEVEL_WARNING);
    Result_Log(Result_Prefix(applied, "%s", path), LOG_LEVEL_WARNING);
    if (edited != nullptr) {
        Mem_Free(*data);
        *data = edited;
        *size = edited_size;
    }
}

// Opens the ANM file at path, the highest patch's own copy or else the
// one below this source, with the patches' edits applied, then their
// pictures laid over the images it embeds.
static RESULT M_OpenAnm(
    M_SOURCE *const source, const char *const path, READER *const out)
{
    READER file;
    char *const found = M_FindPath(source, path);
    RESULT opened = OK;
    if (found != nullptr) {
        opened = Vfs_Open(source->patches, found, VFS_IN_MEMORY, &file);
        Mem_Free(found);
    } else {
        source->reading_below = true;
        opened = Vfs_Open(source->files, path, VFS_IN_MEMORY, &file);
        source->reading_below = false;
    }
    MUST(opened, "%s", path);
    size_t size = Reader_Remaining(&file);
    uint8_t *data = Reader_ReadAlloc(&file, size, &g_HeapAllocator);
    const RESULT read = Reader_Result(&file);
    Reader_Close(&file);
    if (!IS_OK(read)) {
        Mem_Free(data);
        MUST(read, "%s", path);
    }
    M_EditAnm(source, path, &data, &size);
    if (source->embeds_images) {
        const RESULT laid = AnmImage_Visit(data, size, M_LayPictures, source);
        Result_Log(Result_Prefix(laid, "%s", path), LOG_LEVEL_WARNING);
    }
    Reader_OpenOwnedBuffer(out, data, size, &g_HeapAllocator, path);
    return OK;
}

static RESULT M_Open(
    VFS_SOURCE *const base, const char *const path, const VFS_MODE mode,
    READER *const out)
{
    M_SOURCE *const source = (M_SOURCE *)base;
    if (M_IsAnm(path)) {
        FAIL_IF(source->reading_below, "%s is not in the patches", path);
        return M_OpenAnm(source, path, out);
    }
    char *const found = M_FindPath(source, path);
    FAIL_IF(found == nullptr, "%s is not in the patches", path);
    const RESULT opened = Vfs_Open(source->patches, found, mode, out);
    Mem_Free(found);
    return opened;
}

static RESULT M_OpenEach(
    VFS_SOURCE *const base, const char *const path, const VFS_MODE mode,
    RESULT (*const visit)(void *user, const char *source_name, READER *file),
    void *const user)
{
    M_SOURCE *const source = (M_SOURCE *)base;
    char *const found = M_IsAnm(path) ? nullptr : M_FindPath(source, path);
    FAIL_IF(found == nullptr, "%s is not in the patches", path);
    const RESULT opened =
        Vfs_OpenEach(source->patches, found, mode, visit, user);
    Mem_Free(found);
    return opened;
}

static void M_List(
    const VFS_SOURCE *const base, const char *const dir,
    void (*const visit)(void *user, const char *name), void *const user)
{
    const M_SOURCE *const source = (const M_SOURCE *)base;
    if (strcmp(dir, M_FONT_DIR) == 0) {
        Vfs_List(source->patches, "fonts", visit, user);
        return;
    }
    char *const game_dir = dir[0] != '\0'
        ? Str_Format("%s/%s", source->game, dir)
        : Str_Dup(source->game);
    Vfs_List(source->patches, game_dir, visit, user);
    Mem_Free(game_dir);
}

static void M_Close(VFS_SOURCE *const base)
{
    M_SOURCE *const source = (M_SOURCE *)base;
    Vfs_Destroy(source->patches);
    Mem_Free(source->game);
    Mem_Free((char *)source->base.name);
    Mem_Free(source);
}

static const VFS_SOURCE_FUNCS m_SourceFuncs = {
    .contains = M_Contains,
    .open = M_Open,
    .list = M_List,
    .close = M_Close,
    .open_each = M_OpenEach,
};

static void M_FreeIds(M_IDS *const ids)
{
    for (int32_t i = 0; i < ids->count; i++) {
        Mem_Free(ids->items[i]);
    }
    Array_Free(ids);
}

// Mounts the patch id of game_dir in patches at priority: its archive
// <id>.zip when that exists, else its folder.
static RESULT M_MountPatch(
    VFS *const patches, const char *const game_dir, const char *const id,
    const int32_t priority)
{
    char *const zip = Str_Format("%s/%s.zip", game_dir, id);
    RESULT result = OK;
    if (File_Exists(zip)) {
        READER reader;
        ARCHIVE *archive = nullptr;
        result = Reader_OpenFile(&reader, zip);
        if (IS_OK(result)) {
            result =
                Archive_Open(&g_ZipFormat, &reader, &g_HeapAllocator, &archive);
        }
        if (IS_OK(result)) {
            Vfs_MountSource(
                patches, "", Archive_ToSource(archive, ""), priority);
        }
    } else {
        char *const folder = Str_Format("%s/%s", game_dir, id);
        result = Vfs_MountDir(patches, "", folder, priority, false);
        Mem_Free(folder);
    }
    Mem_Free(zip);
    return result;
}

// Mounts the patches of order in patches, the last on top.
static RESULT M_MountPatches(
    VFS *const patches, const char *const game_dir, const M_IDS *const order)
{
    for (int32_t i = 0; i < order->count; i++) {
        MUST(M_MountPatch(patches, game_dir, order->items[i], i));
    }
    return OK;
}

RESULT Overlay_Open(
    const char *const dir, const OVERLAY_GAME *const game,
    const char *const ids, VFS *const files, VFS_SOURCE **const out)
{
    *out = nullptr;
    char *const game_dir = Str_Format("%s/%s", dir, game->id);
    M_IDS order;
    Array_Create(&order, &g_HeapAllocator);
    RESULT result = OK;
    for (const char *at = ids; at != nullptr && IS_OK(result);) {
        const size_t length = strcspn(at, ",");
        char *const id = Str_Format("%.*s", (int)length, at);
        result = M_AddPatch(game_dir, id, 0, &order);
        Mem_Free(id);
        at = at[length] == ',' ? at + length + 1 : nullptr;
    }
    VFS *const patches = Vfs_Create(&g_HeapAllocator);
    if (IS_OK(result)) {
        result = M_MountPatches(patches, game_dir, &order);
    }
    M_FreeIds(&order);
    if (!IS_OK(result)) {
        Vfs_Destroy(patches);
        Mem_Free(game_dir);
        return result;
    }
    M_SOURCE *const source = Mem_AllocZ(sizeof(*source));
    source->base.funcs = &m_SourceFuncs;
    source->base.name = Str_Format("%s (%s)", game_dir, ids);
    Mem_Free(game_dir);
    source->patches = patches;
    source->game = Str_Dup(game->id);
    source->by_last_component = game->by_last_component;
    source->embeds_images = game->embeds_images;
    source->files = files;
    *out = &source->base;
    return OK;
}
