#include "patches/manager.h"

#include "patches/catalog.h"
#include "patches/update.h"

#include "core/base/arena.h"
#include "core/base/assert.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "core/io/path.h"

#include <stdarg.h>
#include <string.h>

// Sets the size of the arena that holds the catalog and its patches.
// catalog.c limits the size of the listing and of each patch.ini.
#define M_ARENA_SIZE ((size_t)256 * 1024 * 1024)

struct PATCH_MANAGER {
    ARENA arena;
    const char *dir;
    const char *server_url;
    const char **games;
    int32_t game_count;
    PATCH_FETCH_FN fetch;
    const PATCH_CATALOG *catalog;
    PATCH_SELECTION *selection;
};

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

static void M_Select(PATCH_MANAGER *const manager)
{
    Patch_FreeSelection(manager->selection);
    manager->selection = nullptr;
    if (!Result_Log(
            Patch_Select(manager->dir, nullptr, nullptr, &manager->selection),
            LOG_LEVEL_WARNING)) {
        manager->selection = nullptr;
    }
}

static RESULT M_Connect(PATCH_MANAGER *const manager)
{
    if (manager->catalog == nullptr) {
        MUST(PatchCatalog_Load(
            manager->server_url, manager->fetch, &manager->arena,
            &manager->catalog));
    }
    return OK;
}

static const PATCH_ENTRY *M_Entry(
    PATCH_MANAGER *const manager, const PATCH_REMOTE *const patch)
{
    ARENA *const arena = &manager->arena;
    PATCH_ENTRY *const entry = Arena_AllocZ(arena, sizeof(*entry));
    entry->name = patch->name;
    entry->title = patch->manifest->title;
    entry->dir = M_Format(
        arena, "%s/",
        Path_Join(Arena_Allocator(arena), manager->dir, patch->name));
    entry->manifest = patch->manifest;
    return entry;
}

// Adds the patch name to list, after each patch that it needs.
static RESULT M_Resolve(
    PATCH_MANAGER *const manager, const char *const name,
    PATCH_REMOTE_LIST *const list)
{
    MUST(M_Connect(manager));
    MUST(
        PatchCatalog_AddPatch(manager->catalog, name, list),
        "could not install %s", name);
    return OK;
}

static void M_Fail(
    const PATCH_EVENTS *const events, const PATCH_ENTRY *const entry,
    const char *const reason)
{
    if (events != nullptr && events->patch_failed != nullptr) {
        events->patch_failed(events->user, entry, reason);
    }
}

static RESULT M_Update(
    PATCH_MANAGER *const manager, const PATCH_REMOTE *const patch,
    const PATCH_EVENTS *const events)
{
    const PATCH_ENTRY *const entry = M_Entry(manager, patch);
    const RESULT result =
        PatchUpdate_Patch(manager->dir, patch, manager->fetch, events, entry);
    if (!IS_OK(result)) {
        M_Fail(events, entry, result.message);
        return Result_Prefix(result, "could not download %s", patch->name);
    }
    if (events != nullptr && events->patch_done != nullptr) {
        events->patch_done(events->user, entry);
    }
    return OK;
}

// Fails when the language pack patch has no files for the games.
static RESULT M_CheckFiles(
    PATCH_MANAGER *const manager, const PATCH_REMOTE *const patch)
{
    const PATCH_MANIFEST *const manifest = patch->manifest;
    if (manifest->language == nullptr || manifest->games.count == 0) {
        return OK;
    }
    for (int32_t i = 0; i < manager->game_count; i++) {
        if (PatchFormat_HasName(&manifest->games, manager->games[i])) {
            return OK;
        }
    }
    ARENA *const arena = &manager->arena;
    const char *programs = "";
    for (int32_t i = 0; i < manager->game_count; i++) {
        programs = M_Format(
            arena, "%s%so%s", programs, i > 0 ? ", " : "", manager->games[i]);
    }
    if (strcmp(manifest->title, patch->name) == 0) {
        return FAIL("%s has no files for %s", patch->name, programs);
    }
    return FAIL(
        "%s (%s) has no files for %s", manifest->title, patch->name, programs);
}

// Adds the installed patches to list, and reports patch_kept for each that
// the server cannot give.
static RESULT M_AddInstalled(
    PATCH_MANAGER *const manager, PATCH_REMOTE_LIST *const list,
    const PATCH_EVENTS *const events)
{
    PATCH_NAMES installed;
    MUST(PatchUpdate_ListInstalled(manager->dir, &manager->arena, &installed));
    if (installed.count == 0) {
        return OK;
    }
    MUST(M_Connect(manager));
    for (int32_t i = 0; i < installed.count; i++) {
        const char *const name = installed.items[i];
        const RESULT added =
            PatchCatalog_AddPatch(manager->catalog, name, list);
        if (!IS_OK(added) && events != nullptr
            && events->patch_kept != nullptr) {
            events->patch_kept(events->user, name, added.message);
        }
        Result_Ignore(added);
    }
    return OK;
}

// Downloads the patches of list that are not current, the first count of
// them from the last, so that a patch comes before what it needs, and the
// others in order. Reports patch_current for each current patch, then
// patch_queued for each other before the first download.
static RESULT M_UpdateAll(
    PATCH_MANAGER *const manager, const PATCH_REMOTE_LIST *const list,
    const int32_t count, const PATCH_EVENTS *const events)
{
    ARENA *const arena = &manager->arena;
    const size_t size = (size_t)list->count + 1;
    const PATCH_REMOTE **const order =
        Arena_AllocArrZ(arena, size, sizeof(*order));
    int32_t queued = 0;
    for (int32_t i = 0; i < list->count; i++) {
        const PATCH_REMOTE *const patch =
            list->items[i < count ? count - 1 - i : i];
        if (!PatchUpdate_IsCurrent(manager->dir, patch)) {
            order[queued++] = patch;
        } else if (events != nullptr && events->patch_current != nullptr) {
            events->patch_current(events->user, M_Entry(manager, patch));
        }
    }
    for (int32_t i = 0; i < queued; i++) {
        if (events != nullptr && events->patch_queued != nullptr) {
            events->patch_queued(events->user, M_Entry(manager, order[i]));
        }
    }
    for (int32_t i = 0; i < queued; i++) {
        MUST(M_Update(manager, order[i], events));
    }
    return OK;
}

static bool M_NeedsAny(const PATCH_ENTRY *const entry, const bool *const set)
{
    for (int32_t i = 0; i < entry->dependency_count; i++) {
        if (set[entry->dependencies[i]]) {
            return true;
        }
    }
    return false;
}

// Marks each patch that only the marked patches need. Keeps language
// packs, so that removing a mod never removes the language that a game
// uses.
static void M_MarkRemovals(
    const PATCH_MANAGER *const manager, bool *const removed)
{
    const int32_t count = PatchManager_GetCount(manager);
    bool changed = true;
    while (changed) {
        changed = false;
        for (int32_t i = 0; i < count; i++) {
            const PATCH_ENTRY *const entry = PatchManager_Get(manager, i);
            if (removed[i]
                || (entry->manifest != nullptr
                    && entry->manifest->language != nullptr)) {
                continue;
            }
            bool needed_by_removed = false;
            bool needed_by_kept = false;
            for (int32_t j = 0; j < count; j++) {
                const PATCH_ENTRY *const user = PatchManager_Get(manager, j);
                bool needs = false;
                for (int32_t k = 0; k < user->dependency_count; k++) {
                    needs = needs || (j != i && user->dependencies[k] == i);
                }
                needed_by_removed = needed_by_removed || (needs && removed[j]);
                needed_by_kept = needed_by_kept || (needs && !removed[j]);
            }
            if (needed_by_removed && !needed_by_kept) {
                removed[i] = true;
                changed = true;
            }
        }
    }
}

// Removes the installed patch name and the patches that only it needs.
static RESULT M_Remove(
    PATCH_MANAGER *const manager, const char *const name,
    const PATCH_EVENTS *const events)
{
    const int32_t count = PatchManager_GetCount(manager);
    int32_t index = -1;
    for (int32_t i = 0; i < count; i++) {
        if (strcmp(PatchManager_Get(manager, i)->name, name) == 0) {
            index = i;
        }
    }
    FAIL_IF(index < 0, "there is no installed patch %s", name);
    bool *const removed =
        Arena_AllocArrZ(&manager->arena, (size_t)count, sizeof(bool));
    removed[index] = true;
    for (int32_t i = 0; i < count; i++) {
        const PATCH_ENTRY *const entry = PatchManager_Get(manager, i);
        FAIL_IF(
            i != index && M_NeedsAny(entry, removed), "%s needs %s",
            entry->name, name);
    }
    M_MarkRemovals(manager, removed);
    for (int32_t i = 0; i < count; i++) {
        if (!removed[i]) {
            continue;
        }
        const char *const removed_name = PatchManager_Get(manager, i)->name;
        MUST(
            PatchUpdate_RemovePatch(manager->dir, removed_name), "%s",
            removed_name);
        if (events != nullptr && events->patch_removed != nullptr) {
            events->patch_removed(events->user, removed_name);
        }
    }
    return OK;
}

PATCH_MANAGER *PatchManager_Open(
    const char *const dir, const char *const server_url,
    const char *const *const games, const int32_t game_count,
    const PATCH_FETCH_FN fetch)
{
    PATCH_MANAGER *const manager = Mem_AllocZ(sizeof(*manager));
    ARENA *const arena = &manager->arena;
    Arena_Create(arena, "patches", M_ARENA_SIZE);
    manager->dir = M_Format(arena, "%s", dir);
    manager->server_url = M_Format(arena, "%s", server_url);
    manager->games =
        Arena_AllocArr(arena, (size_t)MAX(game_count, 1), sizeof(char *));
    for (int32_t i = 0; i < game_count; i++) {
        manager->games[i] = M_Format(arena, "%s", games[i]);
    }
    manager->game_count = game_count;
    manager->fetch = fetch;
    M_Select(manager);
    return manager;
}

int32_t PatchManager_GetCount(const PATCH_MANAGER *const manager)
{
    return manager->selection != nullptr
        ? Patch_GetEntryCount(manager->selection)
        : 0;
}

const PATCH_ENTRY *PatchManager_Get(
    const PATCH_MANAGER *const manager, const int32_t i)
{
    ASSERT(manager->selection != nullptr);
    return Patch_GetEntry(manager->selection, i);
}

RESULT PatchManager_ListPatches(
    PATCH_MANAGER *const manager, const PATCH_LISTED **const out,
    int32_t *const count)
{
    *out = nullptr;
    *count = 0;
    MUST(M_Connect(manager));
    *out = manager->catalog->listed;
    *count = manager->catalog->listed_count;
    return OK;
}

RESULT PatchManager_Install(
    PATCH_MANAGER *const manager, const char *const name,
    const PATCH_EVENTS *const events)
{
    PATCH_REMOTE_LIST list;
    Array_Create(&list, Arena_Allocator(&manager->arena));
    MUST(M_Resolve(manager, name, &list));
    const int32_t count = list.count;
    MUST(M_CheckFiles(manager, list.items[count - 1]));
    RESULT result = M_AddInstalled(manager, &list, events);
    if (IS_OK(result)) {
        result = M_UpdateAll(manager, &list, count, events);
    }
    M_Select(manager);
    return result;
}

RESULT PatchManager_Update(
    PATCH_MANAGER *const manager, const PATCH_EVENTS *const events)
{
    PATCH_REMOTE_LIST list;
    Array_Create(&list, Arena_Allocator(&manager->arena));
    MUST(M_AddInstalled(manager, &list, events));
    const RESULT result = M_UpdateAll(manager, &list, 0, events);
    M_Select(manager);
    return result;
}

RESULT PatchManager_Remove(
    PATCH_MANAGER *const manager, const char *const name,
    const PATCH_EVENTS *const events)
{
    M_Select(manager);
    const RESULT result = M_Remove(manager, name, events);
    M_Select(manager);
    return result;
}

void PatchManager_Close(PATCH_MANAGER *const manager)
{
    if (manager == nullptr) {
        return;
    }
    Patch_FreeSelection(manager->selection);
    Arena_Free(&manager->arena);
    Mem_Free(manager);
}
