#pragma once

#include "patches/catalog.h"
#include "patches/fetch.h"
#include "patches/format.h"
#include "patches/select.h"

#include "core/base/arena.h"
#include "core/base/array.h"
#include "core/base/result.h"

// Fetches the files of patches into a patches folder and removes them.

// Holds what the update of one patch did to its files.
typedef struct {
    int32_t downloaded;
    int32_t up_to_date;

    // Counts the files removed because files.txt no longer lists them.
    int32_t removed;
} PATCH_COUNTS;

// Reports the progress of an install, an update or a removal. Each callback
// may be nullptr. A patch here is a server entry: only its name, title, dir
// and manifest are set. file is a path inside the patch, such as
// "th06/msg1.dat.jdiff".
typedef struct {
    // Holds the first argument of every callback.
    void *user;

    // Reports a patch that the call will bring up to date, before any fetch.
    void (*patch_queued)(void *user, const PATCH_ENTRY *patch);

    // Reports that a patch starts to fetch files, when it fetches any.
    void (*patch_started)(void *user, const PATCH_ENTRY *patch, int32_t files);

    // Reports the bytes of a file received so far; size is 0 while unknown.
    void (*file_progress)(
        void *user, const PATCH_ENTRY *patch, const char *file, size_t received,
        size_t size);

    // Reports a file that arrived with the right size and SHA-256.
    void (*file_done)(void *user, const PATCH_ENTRY *patch, const char *file);
    void (*patch_done)(
        void *user, const PATCH_ENTRY *patch, const PATCH_COUNTS *counts);

    // Reports a patch whose update failed; the call then reports failure.
    void (*patch_failed)(
        void *user, const PATCH_ENTRY *patch, const char *reason);

    // Reports an installed patch left as it is because the server lacks it.
    void (*patch_kept)(void *user, const char *name, const char *reason);
    void (*patch_removed)(void *user, const char *name);

    // Reports an old-layout folder that an update removed, and the patch
    // that replaced it, or nullptr.
    void (*patch_replaced)(void *user, const char *old, const char *by);
} PATCH_EVENTS;

// Brings the files of the patch in the patches folder dir up to date with its
// files.txt, for the games that games names. Reports to events with entry as
// the patch; events may be nullptr.
RESULT PatchUpdate_Patch(
    const char *dir, const PATCH_REMOTE *patch, const char *const *games,
    int32_t game_count, PATCH_FETCH_FN fetch, const PATCH_EVENTS *events,
    const PATCH_ENTRY *entry, PATCH_COUNTS *counts);

// Fetches the files.txt of patch and sets *out to whether it lists a file for
// one of games.
RESULT PatchUpdate_HasGameFiles(
    const PATCH_REMOTE *patch, const char *const *games, int32_t game_count,
    PATCH_FETCH_FN fetch, bool *out);

// Lists the patches installed in dir, in byte order. The list and its strings
// come from arena. A missing folder has no patches.
RESULT PatchUpdate_ListInstalled(
    const char *dir, ARENA *arena, PATCH_NAMES *out);

// Lists the patches of dir in thcrap's old layout, as "<repository>/<name>",
// in byte order. The list and its strings come from arena.
RESULT PatchUpdate_ListOld(const char *dir, ARENA *arena, PATCH_NAMES *out);

// Removes the patch name from dir, as PatchManager_Remove describes.
RESULT PatchUpdate_RemovePatch(const char *dir, const char *name);

// Removes the old-layout patch id, "<repository>/<name>", from dir, and its
// repository folder once it holds no other patch. Files that the patch does
// not list stay.
RESULT PatchUpdate_RemoveOld(const char *dir, const char *id);
