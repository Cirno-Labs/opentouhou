#pragma once

// Loads the campaign scripts that cutscenes play, decoded into commands.

#include "th03/assets/loaders/data.h"
#include "th03/assets/loaders/font_assets.h"

#include "core/vfs.h"
#include "pc98/zun/pi.h"

typedef enum {
    CUTSCENE_GLYPH,
    CUTSCENE_LINE,
    CUTSCENE_PAGE,
    CUTSCENE_CLEAR_TEXT,
    CUTSCENE_COLOR,
    CUTSCENE_WEIGHT,
    CUTSCENE_DELAY,
    CUTSCENE_WAIT_OK,
    CUTSCENE_MEASURE,
    CUTSCENE_MEASURE_OK,
    CUTSCENE_INTERVAL,
    CUTSCENE_SHOW_PAGE,
    CUTSCENE_TONE,
    CUTSCENE_BLACK_IN,
    CUTSCENE_BLACK_OUT,
    CUTSCENE_WHITE_IN,
    CUTSCENE_WHITE_OUT,
    CUTSCENE_MUSIC_FADE,
    CUTSCENE_GAIJI,
    CUTSCENE_SHAKE,
    CUTSCENE_KEY,
    CUTSCENE_CLEAR,
    CUTSCENE_PICTURE_SELECT,
    CUTSCENE_PICTURE_SHOW,
    CUTSCENE_PICTURE_KEEP_PALETTE,
    CUTSCENE_PICTURE_RELEASE,
    CUTSCENE_PICTURE_PALETTE,
    CUTSCENE_QUARTER,
    CUTSCENE_MASKED_QUARTER,
    CUTSCENE_MUSIC_STOP,
    CUTSCENE_MUSIC_START,
    CUTSCENE_MUSIC_SWITCH,
    CUTSCENE_EFFECT,
    CUTSCENE_END,
} CUTSCENE_COMMAND_KIND;

typedef struct {
    CUTSCENE_COMMAND_KIND kind;
    uint16_t value;
    uint16_t second;
    union {
        TEXT_GLYPH glyph;
        const TEXT_GLYPH *gaiji[2];
        const PI_IMAGE *picture;
        MUSIC_ID song;
    } data;
} CUTSCENE_COMMAND;

typedef struct {
    const CUTSCENE_COMMAND *commands;
    int32_t count;
} CUTSCENE_SCRIPT;

typedef struct {
    CUTSCENE_SCRIPT dialogue[9][2];
    CUTSCENE_SCRIPT endings[9];
    CUTSCENE_SCRIPT bonus;
} CUTSCENE_ASSETS;

// Decodes campaign scripts into commands and glyph masks before playback.
// Picture commands point into the preloaded images and gaiji into the opening
// bank, so both stay loaded during playback. A line of the overlay of a script
// (core/text/text_overlay), keyed by the number of a text run from 0, replaces
// that run's glyphs, one per code point, at the run's first glyph; "\n" in it
// adds a line break. A run ends at "\n", a page, a clear or "\$"; the commands
// inside it stay. A character that the font lacks shows as a blank fullwidth
// cell, with a warning (pc98/zun/glyphs).
RESULT CutsceneAssets_Load(
    VFS *files, const TEXT_FONT *font, const TEXT_GLYPH gaiji[256],
    const ALLOCATOR *allocator, CUTSCENE_ASSETS *out);
