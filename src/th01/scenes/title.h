#pragma once

// OP: the title sequence and its main menu.

#include "th01/display/text.h"
#include "th01/scene.h"

#include "core/vfs.h"
#include "pc98/zun/pi.h"

typedef struct {
    PI_IMAGE title;
    PI_IMAGE revealed;
    PI_IMAGE window;
    GAME_TEXT_FONT font;
} TITLE_ASSETS;

// Opens the canonical UTF-8 archive name, with a literal CP932 fallback
// for POSIX data folders, and mounts it above loose files.
RESULT Title_MountArchive(VFS *vfs);

// Decodes the images and caches the menu glyphs from rom into allocator.
// Discard the whole allocation group on failure.
RESULT Title_LoadAssets(
    VFS *vfs, const FONT_ROM *rom, const ALLOCATOR *allocator,
    TITLE_ASSETS *out);

// Runs OP from its fade-in to the main menu, which starts a run, pushes the
// options or quits.
extern const SCENE_STRATEGY g_SceneTitle;
