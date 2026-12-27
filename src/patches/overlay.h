#pragma once

#include "core/base/result.h"
#include "core/vfs/types.h"

// Lays the files of patches over a game's files, as one VFS source. Each
// patch serves the files in its folder of the game, and its fonts below
// "opentouhou/fonts". ANM files come from below, edited by every patch's
// anm/<name>.toml for the file <name>.anm.

// Tells how a game's files lie in the patches' folders of the game.
typedef struct {
    // Holds the game's id: the name of its folder in the patches folder,
    // and of its folder in each patch.
    const char *id;

    // Also finds a game file by the last component of its path, as the
    // game's patches keep their files flat.
    bool by_last_component;

    // Lays a patch's picture over the embedded image of the same name in
    // the game's ANM files, sprite by sprite (stg/anm_image.h), after the
    // patches' edits of every ANM file (stg/translator/anm.h) are applied.
    bool embeds_images;
} OVERLAY_GAME;

// Opens the patches ids, separated by commas, of the folder <dir>/<game id>,
// and the patches that they need, as one source over files into *out. Each
// patch is its archive <name>.zip there, else its folder <name>/. A needed
// patch lies below the patch that needs it. Vfs_OpenEach returns every patch's
// copy of a file, from the lowest patch up. Fails when a patch has no
// patch.ini.
RESULT Overlay_Open(
    const char *dir, const OVERLAY_GAME *game, const char *ids, VFS *files,
    VFS_SOURCE **out);
