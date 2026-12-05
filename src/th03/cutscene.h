#pragma once

// Plays predecoded dialogue and ending commands through native display owners.
// Reuses loaded assets and resumes waits on the supplied reference clock.

#include "th03/assets/loaders/data.h"
#include "th03/assets/loaders/fonts.h"
#include "th03/input.h"
#include "th03/wait.h"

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

typedef struct {
    bool sensed;
    bool complete;
} CUTSCENE_EVENTS;

// Decodes campaign scripts into commands and glyph masks before playback.
// Picture commands point into the preloaded images and gaiji into the
// opening bank, so both stay loaded during playback.
RESULT Cutscene_Load(
    VFS *files, const TEXT_FONT *font, const TEXT_GLYPH gaiji[256],
    const ALLOCATOR *allocator, CUTSCENE_ASSETS *out);

void Cutscene_Begin(const CUTSCENE_SCRIPT *script, WAIT_CLOCK *clock);
CUTSCENE_EVENTS Cutscene_Update(const INPUT_FRAME *input);
