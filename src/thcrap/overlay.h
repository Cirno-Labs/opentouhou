#pragma once

#include "core/base/result.h"
#include "core/vfs/types.h"

// Opens opentouhou patches, the folders with a patch.ini that the thpatch
// importer writes, as one source over a game's files. A patch serves its
// files from its folder of the game, its translation's TOML files included,
// and its fonts from its fonts folder below "opentouhou/fonts".

// Tells how a game's files lie in the patches' folders of the game.
typedef struct {
    const char *id; // the game's id, the name of its patch folders
    // A game file is also found by the last component of its path, as the
    // game's patches keep their files flat.
    bool by_last_component;
    // The game's ANM files embed their images: a patch's picture named
    // like an embedded image lies over it, sprite by sprite, from the
    // lowest patch up (stg/anm_image.h), in the highest patch's own ANM
    // file or else in the one below the patches.
    bool embeds_images;
} OVERLAY_GAME;

// Opens the patches ids of the folder dir for game, each with the patches
// that the key needs of its patch.ini names, split at spaces, as one source
// over files, the game's files, into *out. ids are separated by commas. A
// needed patch lies below the patch that needs it. Vfs_OpenEach gets the
// copy of each patch that has the file, from the lowest patch up, so that
// every patch's translation counts (core/text/translation.h).
// Fails when a patch has no patch.ini.
RESULT Overlay_Open(
    const char *dir, const OVERLAY_GAME *game, const char *ids, VFS *files,
    VFS_SOURCE **out);
