#pragma once

#include "th05/assets/loaders/font_assets.h"
#include "th05/input.h"
#include "th05/session.h"
#include "th05/wait.h"

#include "core/vfs.h"
#include "pc98/zun/pi.h"

// _UDE.TXT's 30-byte records.
#define VERDICT_COMMENTS 35

typedef struct VERDICT_DATA VERDICT_DATA;

typedef enum {
    VERDICT_TITLE,
    VERDICT_RANK,
    VERDICT_SCORE,
    VERDICT_MISSES,
    VERDICT_BOMBS,
    VERDICT_COMPLETION,
    VERDICT_ENEMIES,
    VERDICT_ITEMS,
    VERDICT_POINTS,
    VERDICT_GUTS,
    VERDICT_SLOW,
    VERDICT_SKILL,
    VERDICT_TIMES,
    VERDICT_POINT,
    VERDICT_DOT,
    VERDICT_PERCENT,
    VERDICT_UNKNOWN_SCORE,
    VERDICT_UNKNOWN_SKILL,
    VERDICT_STAGE_1,
    VERDICT_STAGE_2,
    VERDICT_STAGE_3,
    VERDICT_STAGE_4,
    VERDICT_STAGE_5,
    VERDICT_STAGE_6,
    VERDICT_FINAL_SCORE,
    VERDICT_TEXT_COUNT,
} VERDICT_TEXT;

struct VERDICT_DATA {
    PI_IMAGE picture;
    FONTS_TEXT text[VERDICT_TEXT_COUNT];
    // Records 0 to 25 rate the skill; 26 on hold the second lines.
    FONTS_TEXT commentary[VERDICT_COMMENTS];
};

typedef struct {
    const VERDICT_DATA *data;
} VERDICT_ASSETS;

// Preloads the verdict picture, compiled labels and the 35 commentary records.
// Terminates each record at byte 28 before CP932 conversion. A line of the
// overlay of op/_UDE.TXT (core/text/text_overlay), keyed "<record>" from 0,
// replaces that record's text. A character that the font lacks shows as a blank
// fullwidth cell, with a warning (pc98/zun/glyphs). The allocator keeps all
// storage, including partial loads.
RESULT VerdictAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    VERDICT_ASSETS *out);
