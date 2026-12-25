#include "thcrap/overlay.h"

#include "core/base/array.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/ini.h"
#include "core/io/reader.h"
#include "core/vfs.h"

#include <string.h>

#define M_FONT_DIR "opentouhou/fonts"
#define M_FONT_PREFIX M_FONT_DIR "/"
#define M_MAX_DEPTH 16 // of patches that need patches

typedef ARRAY(char *) M_IDS;

typedef struct {
    VFS_SOURCE base;
    VFS *patches; // each patch folder at "", the highest patch on top
    char *game;
    bool by_last_component;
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

// Adds to order the patches that id needs, then id, unless order has it.
static RESULT M_AddPatch(
    const char *const dir, const char *const id, const int32_t depth,
    M_IDS *const order)
{
    if (M_Has(order, id)) {
        return OK;
    }
    FAIL_IF(depth > M_MAX_DEPTH, "the patches of %s need each other", dir);
    char *const path = Str_Format("%s/%s/patch.ini", dir, id);
    INI *ini = nullptr;
    const RESULT loaded = Ini_Load(path, &g_HeapAllocator, &ini);
    Mem_Free(path);
    MUST(loaded);
    const char *const needs = Ini_Get(ini, "", "needs");
    RESULT added = OK;
    for (const char *at = needs; at != nullptr && IS_OK(added);) {
        at += strspn(at, " \t");
        const size_t length = strcspn(at, " \t");
        if (length == 0) {
            break;
        }
        char *const need = Str_Format("%.*s", (int)length, at);
        added = M_AddPatch(dir, need, depth + 1, order);
        Mem_Free(need);
        at += length;
    }
    Ini_Free(ini);
    MUST(added);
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

static bool M_Contains(const VFS_SOURCE *const base, const char *const path)
{
    const M_SOURCE *const source = (const M_SOURCE *)base;
    char *const found = M_FindPath(source, path);
    Mem_Free(found);
    return found != nullptr;
}

static RESULT M_Open(
    VFS_SOURCE *const base, const char *const path, const VFS_MODE mode,
    READER *const out)
{
    M_SOURCE *const source = (M_SOURCE *)base;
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
    char *const found = M_FindPath(source, path);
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

// Mounts the patches of order in patches, the last on top.
static RESULT M_MountPatches(
    VFS *const patches, const char *const dir, const M_IDS *const order)
{
    for (int32_t i = 0; i < order->count; i++) {
        char *const path = Str_Format("%s/%s", dir, order->items[i]);
        const RESULT mounted = Vfs_MountDir(patches, "", path, i, false);
        Mem_Free(path);
        MUST(mounted);
    }
    return OK;
}

RESULT Overlay_Open(
    const char *const dir, const char *const game, const bool by_last_component,
    const char *const ids, VFS_SOURCE **const out)
{
    *out = nullptr;
    M_IDS order;
    Array_Create(&order, &g_HeapAllocator);
    RESULT result = OK;
    for (const char *at = ids; at != nullptr && IS_OK(result);) {
        const size_t length = strcspn(at, ",");
        char *const id = Str_Format("%.*s", (int)length, at);
        result = M_AddPatch(dir, id, 0, &order);
        Mem_Free(id);
        at = at[length] == ',' ? at + length + 1 : nullptr;
    }
    VFS *const patches = Vfs_Create(&g_HeapAllocator);
    if (IS_OK(result)) {
        result = M_MountPatches(patches, dir, &order);
    }
    M_FreeIds(&order);
    if (!IS_OK(result)) {
        Vfs_Destroy(patches);
        return result;
    }
    M_SOURCE *const source = Mem_AllocZ(sizeof(*source));
    source->base.funcs = &m_SourceFuncs;
    source->base.name = Str_Format("%s (%s)", dir, ids);
    source->patches = patches;
    source->game = Str_Dup(game);
    source->by_last_component = by_last_component;
    *out = &source->base;
    return OK;
}
