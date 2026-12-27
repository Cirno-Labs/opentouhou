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
#include <stdlib.h>
#include <string.h>

// Sets the size of the arena that holds the catalog and its patches.
// catalog.c limits the size of the listing and of each patch.ini.
#define M_ARENA_SIZE ((size_t)256 * 1024 * 1024)

// Holds one game of the manager.
typedef struct {
    const char *id;

    // Holds the listing of the game's patches, or nullptr before the first
    // use.
    const PATCH_CATALOG *catalog;

    // Holds the installed patches of the game, or nullptr when the folder
    // cannot be read.
    PATCH_SELECTION *selection;
} M_GAME;

struct PATCH_MANAGER {
    ARENA arena;
    const char *dir;
    const char *server_url;
    M_GAME *games;
    int32_t game_count;
    PATCH_FETCH_FN fetch;

    // Holds the installed patches of every game, game after game, with the
    // dependencies as indices of entries.
    PATCH_ENTRY *entries;
    int32_t entry_count;

    // Holds the patches of every game's listing, in byte order of the names,
    // with the games whose listing has each.
    PATCH_LISTED *listed;
    int32_t listed_count;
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

// Reads the installed patches of every game again into entries.
static void M_Select(PATCH_MANAGER *const manager)
{
    ARENA *const arena = &manager->arena;
    int32_t total = 0;
    for (int32_t g = 0; g < manager->game_count; g++) {
        M_GAME *const game = &manager->games[g];
        Patch_FreeSelection(game->selection);
        game->selection = nullptr;
        const RESULT selected =
            Patch_Select(manager->dir, game->id, nullptr, &game->selection);
        if (!Result_Log(selected, LOG_LEVEL_WARNING)) {
            game->selection = nullptr;
        } else {
            total += Patch_GetEntryCount(game->selection);
        }
    }
    manager->entries =
        Arena_AllocArrZ(arena, (size_t)total + 1, sizeof(PATCH_ENTRY));
    manager->entry_count = 0;
    for (int32_t g = 0; g < manager->game_count; g++) {
        const PATCH_SELECTION *const selection = manager->games[g].selection;
        const int32_t base = manager->entry_count;
        const int32_t count =
            selection != nullptr ? Patch_GetEntryCount(selection) : 0;
        for (int32_t i = 0; i < count; i++) {
            const PATCH_ENTRY *const entry = Patch_GetEntry(selection, i);
            int32_t *const dependencies = Arena_AllocArrZ(
                arena, (size_t)entry->dependency_count + 1, sizeof(int32_t));
            for (int32_t j = 0; j < entry->dependency_count; j++) {
                dependencies[j] = base + entry->dependencies[j];
            }
            PATCH_ENTRY *const copy = &manager->entries[manager->entry_count++];
            *copy = *entry;
            copy->dependencies = dependencies;
        }
    }
}

// Loads the listing of game unless it is loaded.
static RESULT M_Connect(PATCH_MANAGER *const manager, M_GAME *const game)
{
    if (game->catalog == nullptr) {
        MUST(PatchCatalog_Load(
            manager->server_url, game->id, manager->fetch, &manager->arena,
            &game->catalog));
    }
    return OK;
}

static const PATCH_ENTRY *M_Entry(
    PATCH_MANAGER *const manager, const M_GAME *const game,
    const PATCH_REMOTE *const patch)
{
    ARENA *const arena = &manager->arena;
    const ALLOCATOR *const allocator = Arena_Allocator(arena);
    PATCH_ENTRY *const entry = Arena_AllocZ(arena, sizeof(*entry));
    entry->name = patch->name;
    entry->title = patch->manifest->title;
    entry->game = game->id;
    entry->path = Path_Join(
        allocator, Path_Join(allocator, manager->dir, game->id),
        M_Format(arena, "%s.zip", patch->name));
    entry->manifest = patch->manifest;
    return entry;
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
    PATCH_MANAGER *const manager, const M_GAME *const game,
    const PATCH_REMOTE *const patch, const PATCH_EVENTS *const events)
{
    const PATCH_ENTRY *const entry = M_Entry(manager, game, patch);
    const RESULT result = PatchUpdate_Patch(
        manager->dir, game->id, patch, manager->fetch, events, entry);
    if (!IS_OK(result)) {
        M_Fail(events, entry, result.message);
        return Result_Prefix(
            result, "could not download %s for o%s", patch->name, game->id);
    }
    if (events != nullptr && events->patch_done != nullptr) {
        events->patch_done(events->user, entry);
    }
    return OK;
}

// Adds the installed patches of game to list, and reports patch_kept for
// each that the game's listing cannot give.
static RESULT M_AddInstalled(
    PATCH_MANAGER *const manager, M_GAME *const game,
    PATCH_REMOTE_LIST *const list, const PATCH_EVENTS *const events)
{
    PATCH_NAMES installed;
    MUST(PatchUpdate_ListInstalled(
        manager->dir, game->id, &manager->arena, &installed));
    if (installed.count == 0) {
        return OK;
    }
    MUST(M_Connect(manager, game));
    for (int32_t i = 0; i < installed.count; i++) {
        const char *const name = installed.items[i];
        const RESULT added = PatchCatalog_AddPatch(game->catalog, name, list);
        if (!IS_OK(added) && events != nullptr
            && events->patch_kept != nullptr) {
            events->patch_kept(events->user, name, added.message);
        }
        Result_Ignore(added);
    }
    return OK;
}

// Downloads the patches of list that are not current into the folder of
// game, the first count of them from the last, so that a patch comes before
// what it needs, and the others in order. Reports patch_current for each
// current patch, then patch_queued for each other before the first
// download.
static RESULT M_UpdateAll(
    PATCH_MANAGER *const manager, const M_GAME *const game,
    const PATCH_REMOTE_LIST *const list, const int32_t count,
    const PATCH_EVENTS *const events)
{
    ARENA *const arena = &manager->arena;
    const size_t size = (size_t)list->count + 1;
    const PATCH_REMOTE **const order =
        Arena_AllocArrZ(arena, size, sizeof(*order));
    int32_t queued = 0;
    for (int32_t i = 0; i < list->count; i++) {
        const PATCH_REMOTE *const patch =
            list->items[i < count ? count - 1 - i : i];
        if (!PatchUpdate_IsCurrent(manager->dir, game->id, patch)) {
            order[queued++] = patch;
        } else if (events != nullptr && events->patch_current != nullptr) {
            events->patch_current(events->user, M_Entry(manager, game, patch));
        }
    }
    for (int32_t i = 0; i < queued; i++) {
        if (events != nullptr && events->patch_queued != nullptr) {
            events->patch_queued(
                events->user, M_Entry(manager, game, order[i]));
        }
    }
    for (int32_t i = 0; i < queued; i++) {
        MUST(M_Update(manager, game, order[i], events));
    }
    return OK;
}

// Returns the product names of the games of manager, such as "oth06, oth07".
static const char *M_ListProducts(PATCH_MANAGER *const manager)
{
    const char *products = "";
    for (int32_t i = 0; i < manager->game_count; i++) {
        products = M_Format(
            &manager->arena, "%s%so%s", products, i > 0 ? ", " : "",
            manager->games[i].id);
    }
    return products;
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
    const int32_t count = manager->entry_count;
    bool changed = true;
    while (changed) {
        changed = false;
        for (int32_t i = 0; i < count; i++) {
            const PATCH_ENTRY *const entry = &manager->entries[i];
            if (removed[i]
                || (entry->manifest != nullptr
                    && entry->manifest->language != nullptr)) {
                continue;
            }
            bool needed_by_removed = false;
            bool needed_by_kept = false;
            for (int32_t j = 0; j < count; j++) {
                const PATCH_ENTRY *const user = &manager->entries[j];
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

// Removes the patch of entry, or reports it kept when it remains as a
// folder.
static RESULT M_RemoveEntry(
    PATCH_MANAGER *const manager, const PATCH_ENTRY *const entry,
    const PATCH_EVENTS *const events)
{
    MUST(
        PatchUpdate_RemovePatch(manager->dir, entry->game, entry->name), "%s",
        entry->name);
    PATCH_NAMES installed;
    MUST(PatchUpdate_ListInstalled(
        manager->dir, entry->game, &manager->arena, &installed));
    if (PatchFormat_HasName(&installed, entry->name)) {
        if (events != nullptr && events->patch_kept != nullptr) {
            const char *const reason = M_Format(
                &manager->arena, "%s/%s/%s is a folder", manager->dir,
                entry->game, entry->name);
            events->patch_kept(events->user, entry->name, reason);
        }
        return OK;
    }
    if (events != nullptr && events->patch_removed != nullptr) {
        events->patch_removed(events->user, entry->name);
    }
    return OK;
}

// Removes the installed patch name of every game and the patches that only
// it needs.
static RESULT M_Remove(
    PATCH_MANAGER *const manager, const char *const name,
    const PATCH_EVENTS *const events)
{
    const int32_t count = manager->entry_count;
    bool *const removed =
        Arena_AllocArrZ(&manager->arena, (size_t)count + 1, sizeof(bool));
    bool found = false;
    for (int32_t i = 0; i < count; i++) {
        removed[i] = strcmp(manager->entries[i].name, name) == 0;
        found = found || removed[i];
    }
    FAIL_IF(!found, "there is no installed patch %s", name);
    for (int32_t i = 0; i < count; i++) {
        const PATCH_ENTRY *const entry = &manager->entries[i];
        FAIL_IF(
            !removed[i] && M_NeedsAny(entry, removed), "%s needs %s",
            entry->name, name);
    }
    M_MarkRemovals(manager, removed);
    for (int32_t i = 0; i < count; i++) {
        if (removed[i]) {
            MUST(M_RemoveEntry(manager, &manager->entries[i], events));
        }
    }
    return OK;
}

static int M_CompareListed(const void *const a, const void *const b)
{
    return strcmp(
        ((const PATCH_LISTED *)a)->name, ((const PATCH_LISTED *)b)->name);
}

// Merges the listings of the games into listed, each patch once with the
// games whose listing has it.
static void M_MergeListings(PATCH_MANAGER *const manager)
{
    ARENA *const arena = &manager->arena;
    int32_t total = 0;
    for (int32_t g = 0; g < manager->game_count; g++) {
        total += manager->games[g].catalog->listed_count;
    }
    PATCH_LISTED *const listed =
        Arena_AllocArrZ(arena, (size_t)total + 1, sizeof(*listed));
    int32_t count = 0;
    for (int32_t g = 0; g < manager->game_count; g++) {
        const M_GAME *const game = &manager->games[g];
        for (int32_t i = 0; i < game->catalog->listed_count; i++) {
            const PATCH_LISTED *const patch = &game->catalog->listed[i];
            PATCH_LISTED *merged = nullptr;
            for (int32_t j = 0; j < count && merged == nullptr; j++) {
                if (strcmp(listed[j].name, patch->name) == 0) {
                    merged = &listed[j];
                }
            }
            if (merged == nullptr) {
                merged = &listed[count++];
                *merged = *patch;
                Array_Create(&merged->games, Arena_Allocator(arena));
            }
            Array_Append(&merged->games, game->id);
        }
    }
    if (count > 1) {
        qsort(listed, (size_t)count, sizeof(*listed), M_CompareListed);
    }
    manager->listed = listed;
    manager->listed_count = count;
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
    manager->games = Arena_AllocArrZ(
        arena, (size_t)MAX(game_count, 1), sizeof(*manager->games));
    for (int32_t i = 0; i < game_count; i++) {
        manager->games[i].id = M_Format(arena, "%s", games[i]);
    }
    manager->game_count = game_count;
    manager->fetch = fetch;
    M_Select(manager);
    return manager;
}

int32_t PatchManager_GetCount(const PATCH_MANAGER *const manager)
{
    return manager->entry_count;
}

const PATCH_ENTRY *PatchManager_Get(
    const PATCH_MANAGER *const manager, const int32_t i)
{
    ASSERT(i >= 0 && i < manager->entry_count);
    return &manager->entries[i];
}

RESULT PatchManager_ListPatches(
    PATCH_MANAGER *const manager, const PATCH_LISTED **const out,
    int32_t *const count)
{
    *out = nullptr;
    *count = 0;
    if (manager->listed == nullptr) {
        for (int32_t g = 0; g < manager->game_count; g++) {
            MUST(M_Connect(manager, &manager->games[g]));
        }
        M_MergeListings(manager);
    }
    *out = manager->listed;
    *count = manager->listed_count;
    return OK;
}

// Fills lists, one for each game, with the patch name and what it needs
// from the listing of that game. Fails when no listing has the patch.
static RESULT M_Resolve(
    PATCH_MANAGER *const manager, const char *const name,
    PATCH_REMOTE_LIST *const lists)
{
    RESULT connected = OK;
    bool any_connected = false;
    bool listed = false;
    for (int32_t g = 0; g < manager->game_count; g++) {
        M_GAME *const game = &manager->games[g];
        const RESULT result = M_Connect(manager, game);
        if (IS_OK(result)) {
            any_connected = true;
            listed =
                listed || PatchCatalog_Find(game->catalog, name) != nullptr;
        } else if (IS_OK(connected)) {
            connected = result;
        } else {
            Result_Ignore(result);
        }
    }
    if (!any_connected && manager->game_count > 0) {
        return connected;
    }
    Result_Ignore(connected);
    FAIL_IF(
        !listed, "the patch server has no patch %s for %s", name,
        M_ListProducts(manager));
    for (int32_t g = 0; g < manager->game_count; g++) {
        const M_GAME *const game = &manager->games[g];
        if (game->catalog != nullptr
            && PatchCatalog_Find(game->catalog, name) != nullptr) {
            MUST(PatchCatalog_AddPatch(game->catalog, name, &lists[g]));
        }
    }
    return OK;
}

RESULT PatchManager_Install(
    PATCH_MANAGER *const manager, const char *const name,
    const PATCH_EVENTS *const events)
{
    const size_t size = (size_t)MAX(manager->game_count, 1);
    PATCH_REMOTE_LIST *const lists =
        Arena_AllocArrZ(&manager->arena, size, sizeof(*lists));
    for (int32_t g = 0; g < manager->game_count; g++) {
        Array_Create(&lists[g], Arena_Allocator(&manager->arena));
    }
    MUST(M_Resolve(manager, name, lists), "could not install %s", name);
    RESULT result = OK;
    for (int32_t g = 0; g < manager->game_count && IS_OK(result); g++) {
        const int32_t count = lists[g].count;
        if (count > 0) {
            M_GAME *const game = &manager->games[g];
            result = M_AddInstalled(manager, game, &lists[g], events);
            if (IS_OK(result)) {
                result = M_UpdateAll(manager, game, &lists[g], count, events);
            }
        }
    }
    M_Select(manager);
    return result;
}

RESULT PatchManager_Update(
    PATCH_MANAGER *const manager, const PATCH_EVENTS *const events)
{
    RESULT result = OK;
    for (int32_t g = 0; g < manager->game_count && IS_OK(result); g++) {
        M_GAME *const game = &manager->games[g];
        PATCH_REMOTE_LIST list;
        Array_Create(&list, Arena_Allocator(&manager->arena));
        result = M_AddInstalled(manager, game, &list, events);
        if (IS_OK(result)) {
            result = M_UpdateAll(manager, game, &list, 0, events);
        }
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
    for (int32_t g = 0; g < manager->game_count; g++) {
        Patch_FreeSelection(manager->games[g].selection);
    }
    Arena_Free(&manager->arena);
    Mem_Free(manager);
}
