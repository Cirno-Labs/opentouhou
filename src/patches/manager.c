#include "patches/manager.h"

#include "patches/catalog.h"
#include "patches/language.h"
#include "patches/update.h"

#include "core/base/arena.h"
#include "core/base/assert.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "core/io/path.h"

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

// Sets the size of the arena that holds the catalog and its patches.
// catalog.c limits the size of patches.ini and of each patch.ini.
#define M_ARENA_SIZE ((size_t)256 * 1024 * 1024)

// Holds a folder of the old layout, "<repository>/<name>", and the patch of
// the server that replaces it, or nullptr.
typedef struct {
    const char *id;
    const char *by;
} M_OLD;

struct PATCH_MANAGER {
    ARENA arena;
    const char *dir;
    const char *server_url;
    const char **games;
    int32_t game_count;
    PATCH_FETCH_FN fetch;
    const PATCH_CATALOG *catalog;
    // Holds the patches that this manager brought up to date.
    PATCH_REMOTE_LIST done;
    // Holds the folders of the old layout that the update removes, with the
    // patches of the server that replace them.
    ARRAY(M_OLD) old;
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

static bool M_Contains(
    const PATCH_REMOTE_LIST *const list, const char *const name)
{
    for (int32_t i = 0; i < list->count; i++) {
        if (strcmp(list->items[i]->name, name) == 0) {
            return true;
        }
    }
    return false;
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
    PATCH_COUNTS counts;
    const RESULT result = PatchUpdate_Patch(
        manager->dir, patch, manager->games, manager->game_count,
        manager->fetch, events, entry, &counts);
    if (!IS_OK(result)) {
        M_Fail(events, entry, result.message);
        return Result_Prefix(result, "could not download %s", patch->name);
    }
    if (events != nullptr && events->patch_done != nullptr) {
        events->patch_done(events->user, entry, &counts);
    }
    Array_Append(&manager->done, patch);
    return OK;
}

// Fails when the language pack patch lists no file for the games.
static RESULT M_CheckFiles(
    PATCH_MANAGER *const manager, const PATCH_REMOTE *const patch,
    const PATCH_EVENTS *const events)
{
    if (patch->manifest->language == nullptr) {
        return OK;
    }
    bool has_files;
    const RESULT checked = PatchUpdate_HasGameFiles(
        patch, manager->games, manager->game_count, manager->fetch, &has_files);
    if (!IS_OK(checked)) {
        M_Fail(events, M_Entry(manager, patch), checked.message);
        return Result_Prefix(checked, "could not download %s", patch->name);
    }
    if (has_files) {
        return OK;
    }
    ARENA *const arena = &manager->arena;
    const char *programs = "";
    for (int32_t i = 0; i < manager->game_count; i++) {
        programs = M_Format(
            arena, "%s%so%s", programs, i > 0 ? ", " : "", manager->games[i]);
    }
    const char *const title = patch->manifest->title;
    if (strcmp(title, patch->name) == 0) {
        return FAIL("%s has no files for %s", patch->name, programs);
    }
    return FAIL("%s (%s) has no files for %s", title, patch->name, programs);
}

// Returns the patch of the server that replaces the folder id of the old
// layout, or nullptr: for "<repository>/lang_<code>", the language pack
// for <code>, and for another, the patch of the same name.
static const char *M_Replacement(
    const PATCH_CATALOG *const catalog, const char *const id)
{
    const char *const name = strchr(id, '/') + 1;
    const char *const code =
        Str_StartsWith(name, "lang_") ? name + strlen("lang_") : nullptr;
    const PATCH_LISTED *const listed = code != nullptr && code[0] != '\0'
        ? PatchCatalog_FindLanguage(catalog, code)
        : PatchCatalog_Find(catalog, name);
    return listed != nullptr ? listed->name : nullptr;
}

// Adds the installed patches to list, and reports patch_kept for each that
// the server cannot give. Adds the patch that replaces each folder of the
// old layout too, and puts the folder in old. Sets *any to whether a patch
// updates or a folder goes.
static RESULT M_AddInstalled(
    PATCH_MANAGER *const manager, PATCH_REMOTE_LIST *const list,
    const PATCH_EVENTS *const events, bool *const any)
{
    *any = false;
    manager->old.count = 0;
    PATCH_NAMES installed;
    MUST(PatchUpdate_ListInstalled(manager->dir, &manager->arena, &installed));
    PATCH_NAMES old;
    MUST(PatchUpdate_ListOld(manager->dir, &manager->arena, &old));
    *any = old.count > 0;
    for (int32_t i = 0; i < installed.count; i++) {
        *any = *any || !M_Contains(&manager->done, installed.items[i]);
    }
    if (!*any) {
        return OK;
    }
    MUST(M_Connect(manager));
    for (int32_t i = 0; i < old.count; i++) {
        const char *by = M_Replacement(manager->catalog, old.items[i]);
        if (by != nullptr
            && !Result_Ignore(
                PatchCatalog_AddPatch(manager->catalog, by, list))) {
            by = nullptr;
        }
        Array_Append(&manager->old, ((M_OLD) { old.items[i], by }));
    }
    for (int32_t i = 0; i < installed.count; i++) {
        const char *const name = installed.items[i];
        if (M_Contains(list, name) || M_Contains(&manager->done, name)) {
            continue;
        }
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

// Appends to order the patches of list from start that this manager did
// not bring up to date and order lacks, and reports patch_queued for each.
// With reverse, the patches come from the last, so that a patch comes
// before what it needs.
static void M_Queue(
    PATCH_MANAGER *const manager, const PATCH_REMOTE_LIST *const list,
    const int32_t start, const bool reverse, PATCH_REMOTE_LIST *const order,
    const PATCH_EVENTS *const events)
{
    for (int32_t i = start; i < list->count; i++) {
        const PATCH_REMOTE *const patch =
            list->items[reverse ? list->count - 1 - (i - start) : i];
        if (M_Contains(&manager->done, patch->name)
            || M_Contains(order, patch->name)) {
            continue;
        }
        Array_Append(order, patch);
        if (events != nullptr && events->patch_queued != nullptr) {
            events->patch_queued(events->user, M_Entry(manager, patch));
        }
    }
}

static RESULT M_UpdateAll(
    PATCH_MANAGER *const manager, const PATCH_REMOTE_LIST *const order,
    const PATCH_EVENTS *const events)
{
    for (int32_t i = 0; i < order->count; i++) {
        MUST(M_Update(manager, order->items[i], events));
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

// Removes each folder of the old layout that the update found, and
// reports patch_replaced for it.
static RESULT M_RemoveOld(
    PATCH_MANAGER *const manager, const PATCH_EVENTS *const events)
{
    for (int32_t i = 0; i < manager->old.count; i++) {
        const M_OLD *const old = &manager->old.items[i];
        MUST(PatchUpdate_RemoveOld(manager->dir, old->id), "%s", old->id);
        if (events != nullptr && events->patch_replaced != nullptr) {
            events->patch_replaced(events->user, old->id, old->by);
        }
    }
    manager->old.count = 0;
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
    Array_Create(&manager->done, Arena_Allocator(arena));
    Array_Create(&manager->old, Arena_Allocator(arena));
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
    const ALLOCATOR *const allocator = Arena_Allocator(&manager->arena);
    PATCH_REMOTE_LIST list;
    Array_Create(&list, allocator);
    MUST(M_Resolve(manager, name, &list));
    const int32_t target_count = list.count;
    MUST(M_CheckFiles(manager, list.items[target_count - 1], events));
    PATCH_REMOTE_LIST order;
    Array_Create(&order, allocator);
    M_Queue(manager, &list, 0, true, &order, events);
    bool any;
    RESULT result = M_AddInstalled(manager, &list, events, &any);
    if (IS_OK(result)) {
        M_Queue(manager, &list, target_count, false, &order, events);
        result = M_UpdateAll(manager, &order, events);
    }
    if (IS_OK(result)) {
        result = M_RemoveOld(manager, events);
    }
    M_Select(manager);
    return result;
}

RESULT PatchManager_Update(
    PATCH_MANAGER *const manager, const PATCH_EVENTS *const events)
{
    const ALLOCATOR *const allocator = Arena_Allocator(&manager->arena);
    PATCH_REMOTE_LIST list;
    Array_Create(&list, allocator);
    bool any;
    MUST(M_AddInstalled(manager, &list, events, &any));
    if (!any) {
        return OK;
    }
    PATCH_REMOTE_LIST order;
    Array_Create(&order, allocator);
    M_Queue(manager, &list, 0, false, &order, events);
    RESULT result = M_UpdateAll(manager, &order, events);
    if (IS_OK(result)) {
        result = M_RemoveOld(manager, events);
    }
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
