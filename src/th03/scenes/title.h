#pragma once

// The title reveal and the menu boxes with OP's input and seed call order.

#include "th03/assets/loaders/fonts.h"
#include "th03/scene.h"

#include "core/vfs.h"
#include "pc98/zun/pi.h"

typedef struct {
    PI_IMAGE title;
    PI_IMAGE background;
    BFNT window;
    TEXT_GLYPH gaiji[256];
    TEXT_GLYPH space;
} TITLE_ASSETS;

// Loads title pictures, menu window patterns and resolved text masks.
// Allocates all storage from allocator.
RESULT Title_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    TITLE_ASSETS *out);

// Reveals the title once per opening process; a return from a menu screen
// fades back in and resumes the blocked menu iteration.
extern const SCENE_STRATEGY g_SceneTitle;

// Starts OP.EXE again: resets selection, the Music Room and the title's
// started flag, then begins the title, or the versus selection a finished
// match returns to.
extern const SCENE_STRATEGY g_SceneOpening;
