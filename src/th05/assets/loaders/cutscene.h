#pragma once

#include "th05/assets/loaders/font_assets.h"
#include "th05/session.h"

#include "core/base/array.h"
#include "core/vfs.h"
#include "pc98/zun/pi.h"

// The commands of MAINE's ending scripts, _ED<kind><character>.TXT, with
// their numbers and pictures resolved at load time.
typedef enum {
    CUT_SKIP,
    CUT_TEXT,
    CUT_GAIJI,
    CUT_LINE,
    CUT_BOX,
    CUT_COLOR,
    CUT_COLOR_MAP,
    CUT_WEIGHT,
    CUT_INTERVAL,
    CUT_PAGE,
    CUT_TONE,
    CUT_BLACK_IN,
    CUT_BLACK_OUT,
    CUT_WHITE_IN,
    CUT_WHITE_OUT,
    CUT_MUSIC_FADE,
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

// One script command. A text command carries its Shift-JIS code for the
// color map and its glyph; box marks a text box flip after the command,
// and no_key a flip without the key wait.
typedef struct {
    CUT_COMMAND_KIND kind;
    uint16_t values[2];
    uint16_t code;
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

typedef enum {
    CUT_ENDING_BAD,
    CUT_ENDING_GOOD,
    CUT_ENDING_EXTRA,
    CUT_ENDING_COUNT,
} CUT_ENDING;

typedef struct {
    CUT_SCRIPT scripts[CUT_ENDING_COUNT][CHARACTER_COUNT];
} CUTSCENE_ASSETS;

// Loads all twelve ending scripts with their pictures and glyphs. Fails on a
// script past 8192 bytes or without a stop command. A line of the overlay of a
// script (core/text/text_overlay), keyed by the number of a text run from 0,
// replaces that run's glyphs, one per code point, at the run's first glyph;
// "\n" in it adds a line break. A run ends at "\n", a page, a box end or "\$";
// the commands inside it stay. A character that the font lacks shows as a blank
// fullwidth cell, with a warning (pc98/zun/glyphs). The allocator keeps all
// storage, including partial loads.
RESULT CutsceneAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    CUTSCENE_ASSETS *out);
