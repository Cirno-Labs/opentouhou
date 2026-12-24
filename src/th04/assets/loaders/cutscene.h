#pragma once

#include "th04/assets/loaders/font_assets.h"
#include "th04/input.h"
#include "th04/session.h"
#include "th04/wait.h"

#include "core/base/array.h"
#include "core/vfs.h"
#include "pc98/zun/pi.h"

typedef struct CUTSCENE_DATA CUTSCENE_DATA;

typedef enum {
    CUT_SKIP,
    CUT_TEXT,
    CUT_LINE,
    CUT_BOX,
    CUT_COLOR,
    CUT_WEIGHT,
    CUT_INTERVAL,
    CUT_PAGE,
    CUT_TONE,
    CUT_BLACK_IN,
    CUT_BLACK_OUT,
    CUT_WHITE_IN,
    CUT_WHITE_OUT,
    CUT_MUSIC_FADE,
    CUT_GAIJI,
    CUT_SHAKE,
    CUT_KEY,
    CUT_CLEAR,
    CUT_PICTURE_LOAD,
    CUT_PICTURE_FREE,
    CUT_PICTURE_PALETTE,
    CUT_PICTURE_SHOW,
    CUT_PICTURE_SHOW_PALETTE,
    CUT_QUARTER,
    CUT_QUARTER_MASKED,
    CUT_DELAY,
    CUT_MEASURE,
    CUT_MUSIC_LOAD,
    CUT_MUSIC_STOP,
    CUT_MUSIC_START,
    CUT_EFFECT,
    CUT_STOP,
} CUT_COMMAND_KIND;

typedef struct {
    CUT_COMMAND_KIND kind;
    uint16_t values[2];
    uint16_t offset;
    bool box;
    bool no_key;
    FONTS_TEXT text;
    PI_IMAGE picture;
    char name[37];
} CUT_COMMAND;

typedef ARRAY(CUT_COMMAND) CUT_COMMANDS;

typedef struct {
    CUT_COMMANDS commands;
} CUT_SCRIPT;

struct CUTSCENE_DATA {
    CUT_SCRIPT scripts[CHARACTER_COUNT][SHOT_COUNT][2];
};

typedef struct {
    const CUTSCENE_DATA *data;
} CUTSCENE_ASSETS;

// Preloads all eight ending scripts, picture bindings and glyphs. Keeps
// two-byte CP932 interpreter units and twelve-byte resource-name limits.
// A line of the overlay of a script (core/text/text_overlay), keyed by the
// number of a text run from 0, replaces that run's glyphs, one per code
// point, at the run's first glyph; "\n" in it adds a line break. A run ends
// at "\n", a page, a box end or "\$"; the commands inside it stay.
// A character that the font lacks shows as a blank fullwidth cell, with
// a warning (pc98/zun/glyphs).
// The allocator keeps all storage, including partial loads.
RESULT CutsceneAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    CUTSCENE_ASSETS *out);
