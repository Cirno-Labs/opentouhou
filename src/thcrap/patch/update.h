#pragma once

#include "thcrap/patch/fetch.h"
#include "thcrap/patch/repo.h"
#include "thcrap/patch/select.h"

#include "core/base/arena.h"
#include "core/base/array.h"
#include "core/base/result.h"

// Keeps the files of patches in a patches folder, as manager.h describes:
// fetching updates and writing them to disk.

// Holds what the update of one patch did to its files.
typedef struct {
    int32_t downloaded;
    int32_t up_to_date;
    int32_t removed;
} PATCH_COUNTS;

// Reports what an install, an update or a removal does. patch_queued
// comes for each patch that an install or an update brings up to date,
// before the call fetches a file of any patch. patch_started comes when
// the update of a patch starts to fetch files, with the number of files
// that it fetches, and only when that is more than 0. file_progress comes
// as the bytes of a file arrive: received of size, where size is 0 while
// it is unknown. file_done comes when a file has arrived with the right
// CRC-32. patch_done comes when the update of a patch ends with success,
// with what it did. patch_failed comes instead when the update of a patch
// fails, with the reason, and the call then reports failure. patch_kept
// comes when an update leaves an installed patch as it is because the
// network cannot give it. patch_removed comes for each patch that a
// removal removes.
//
// file is the path of the file in the patch, such as "th06/msg1.dat.jdiff".
// A patch of these events is an entry of the network, which holds the id,
// the title, the dir and patch_js only. Each callback may be nullptr.
typedef struct {
    void *user;
    void (*patch_queued)(void *user, const PATCH_ENTRY *patch);
    void (*patch_started)(void *user, const PATCH_ENTRY *patch, int32_t files);
    void (*file_progress)(
        void *user, const PATCH_ENTRY *patch, const char *file, size_t received,
        size_t size);
    void (*file_done)(void *user, const PATCH_ENTRY *patch, const char *file);
    void (*patch_done)(
        void *user, const PATCH_ENTRY *patch, const PATCH_COUNTS *counts);
    void (*patch_failed)(
        void *user, const PATCH_ENTRY *patch, const char *reason);
    void (*patch_kept)(void *user, const char *id, const char *reason);
    void (*patch_removed)(void *user, const char *id);
} PATCH_EVENTS;

// Holds one patch in a patches folder.
typedef struct {
    // Holds the id, "<repository id>/<patch name>".
    const char *id;
    // Tells whether patch.js lets the patch update, which it does unless
    // its "update" is false.
    bool update;
} PATCH_INSTALLED;

typedef ARRAY(PATCH_INSTALLED) PATCH_INSTALLED_LIST;

// Brings the files of a patch in the patches folder dir up to date with
// its files.js, which comes from the first server of the patch that gives
// it, for the games that games names. Paths with an empty, "." or ".."
// part, a '\' or a ':' are left out. A .part file from an earlier update
// that stopped is replaced or removed. Reports to events with entry as
// the patch, except patch_done; events may be nullptr.
RESULT PatchUpdate_Patch(
    const char *dir, const PATCH_REMOTE *patch, const char *const *games,
    int32_t game_count, PATCH_FETCH_FN fetch, const PATCH_EVENTS *events,
    const PATCH_ENTRY *entry, PATCH_COUNTS *counts);

// Fetches the files.js of a patch as PatchUpdate_Patch does, and sets *out
// to whether it lists a file below "<game>/" for one of games.
RESULT PatchUpdate_HasGameFiles(
    const PATCH_REMOTE *patch, const char *const *games, int32_t game_count,
    PATCH_FETCH_FN fetch, bool *out);

// Lists the patches of the patches folder dir, each <repository>/<patch>/
// with a patch.js, in byte order of their ids. The list and its strings
// come from arena. A missing folder has no patches. A patch.js that does
// not parse lets the patch update.
RESULT PatchUpdate_ListInstalled(
    const char *dir, ARENA *arena, PATCH_INSTALLED_LIST *out);

// Removes a patch from the patches folder dir as PatchManager_Remove
// describes. Without patch.js, Patch_Select no longer reads what is left.
RESULT PatchUpdate_RemovePatch(const char *dir, const char *id);
