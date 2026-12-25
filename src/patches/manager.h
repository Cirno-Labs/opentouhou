#pragma once

#include "patches/fetch.h"
#include "patches/format.h"
#include "patches/select.h"
#include "patches/update.h"

#include "core/base/result.h"
#include "core/base/types.h"

// Installs, updates and removes the patches of a patches folder, from a
// patch server. patches/format.h describes the layout of both.

typedef struct PATCH_MANAGER PATCH_MANAGER;

// Opens the patches folder dir for the games that games names, such as "th06",
// with fetch getting the files of the server at server_url. A folder that
// cannot be read has no patches. Each patch keeps the files that every game
// shares and those of these games.
PATCH_MANAGER *PatchManager_Open(
    const char *dir, const char *server_url, const char *const *games,
    int32_t game_count, PATCH_FETCH_FN fetch);

// Returns the installed patches in byte order of the names, read again after
// each install, update and removal. An index out of range is fatal.
int32_t PatchManager_GetCount(const PATCH_MANAGER *manager);
const PATCH_ENTRY *PatchManager_Get(const PATCH_MANAGER *manager, int32_t i);

// Lists the patches of the server in byte order of the names. The list stays
// valid until the manager closes.
RESULT PatchManager_ListPatches(
    PATCH_MANAGER *manager, const PATCH_LISTED **out, int32_t *count);

// Installs the patch name and every patch that it needs, then updates every
// installed patch. Stops at the first patch that fails.
//
// Fails without changing dir when the server lacks the patch or a patch that
// it needs, or for a language pack with no files for any of the games. A
// failed download reports patch_failed first.
RESULT PatchManager_Install(
    PATCH_MANAGER *manager, const char *name, const PATCH_EVENTS *events);

// Brings every installed patch up to date, each after the patches that it
// needs. A failed download reports patch_failed and stops. A patch that the
// server lacks stays as it is, with patch_kept.
//
// A patch in thcrap's old layout gives way to the server's patch of the same
// name, or for "lang_<code>" to the server's language pack for <code>. Its old
// folder is removed once every patch is up to date, with patch_replaced.
RESULT PatchManager_Update(PATCH_MANAGER *manager, const PATCH_EVENTS *events);

// Removes the installed patch name and the patches that only it needs, but
// never a language pack. Fails, and removes nothing, when another installed
// patch needs it. Files that the patch does not list stay.
RESULT PatchManager_Remove(
    PATCH_MANAGER *manager, const char *name, const PATCH_EVENTS *events);

// Closes manager; nullptr does nothing.
void PatchManager_Close(PATCH_MANAGER *manager);
