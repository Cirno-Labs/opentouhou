#pragma once

#include "patches/catalog.h"
#include "patches/fetch.h"
#include "patches/format.h"
#include "patches/select.h"

#include "core/base/arena.h"
#include "core/base/result.h"

// Downloads patches into a patches folder and removes them.

// Ends the name of the file beside an installed archive <name>.zip that
// holds the stamp of the server's archive.
#define PATCH_STAMP_SUFFIX ".stamp"

// Reports the progress of an install, an update or a removal. Each callback
// may be nullptr. A patch here is a server entry: only its name, title, game,
// path and manifest are set.
typedef struct {
    // Holds the first argument of every callback.
    void *user;

    // Reports a patch that the call will download, before any download.
    void (*patch_queued)(void *user, const PATCH_ENTRY *patch);

    // Reports that the archive of a patch starts to download.
    void (*patch_started)(void *user, const PATCH_ENTRY *patch);

    // Reports the bytes of the archive received so far; size is 0 while
    // unknown.
    void (*patch_progress)(
        void *user, const PATCH_ENTRY *patch, size_t received, size_t size);

    // Reports a patch whose archive is now installed.
    void (*patch_done)(void *user, const PATCH_ENTRY *patch);

    // Reports a patch whose download failed; the call then reports failure.
    void (*patch_failed)(
        void *user, const PATCH_ENTRY *patch, const char *reason);

    // Reports an installed patch left as it is because its stamp matches the
    // server's archive.
    void (*patch_current)(void *user, const PATCH_ENTRY *patch);

    // Reports an installed patch left as it is because the server lacks it.
    void (*patch_kept)(void *user, const char *name, const char *reason);

    void (*patch_removed)(void *user, const char *name);
} PATCH_EVENTS;

// Returns whether <dir>/<game>/<name>.zip is the archive of patch: the
// stamp file beside it holds the stamp of patch. A patch without a stamp
// is never current.
bool PatchUpdate_IsCurrent(
    const char *dir, const char *game, const PATCH_REMOTE *patch);

// Downloads the archive of patch to <dir>/<game>/<name>.zip, and writes
// the stamp of patch beside it. Fails when the download is no zip archive
// with patch.ini at its root, and leaves the old archive as it was. Reports
// to events with entry as the patch; events may be nullptr.
RESULT PatchUpdate_Patch(
    const char *dir, const char *game, const PATCH_REMOTE *patch,
    PATCH_FETCH_FN fetch, const PATCH_EVENTS *events, const PATCH_ENTRY *entry);

// Lists the patches installed in <dir>/<game>, in byte order: each archive
// <name>.zip and each folder with a patch.ini. The list and its strings
// come from arena. A missing folder has no patches.
RESULT PatchUpdate_ListInstalled(
    const char *dir, const char *game, ARENA *arena, PATCH_NAMES *out);

// Removes the archive <dir>/<game>/<name>.zip and its stamp. Leaves a
// folder <name>/ as it is.
RESULT PatchUpdate_RemovePatch(
    const char *dir, const char *game, const char *name);
