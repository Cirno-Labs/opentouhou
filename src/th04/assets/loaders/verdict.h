#pragma once

#include "th04/assets/loaders/font_assets.h"
#include "th04/input.h"
#include "th04/session.h"
#include "th04/wait.h"

#include "core/vfs.h"
#include "pc98/zun/pi.h"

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
    VERDICT_TEXT_COUNT,
} VERDICT_TEXT;

struct VERDICT_DATA {
    PI_IMAGE picture;
    FONTS_TEXT text[VERDICT_TEXT_COUNT];
    FONTS_TEXT commentary[26];
};

typedef struct {
    const VERDICT_DATA *data;
} VERDICT_ASSETS;

// Preloads the verdict picture, compiled labels and 26 fixed commentary
// records. Terminates each record at byte 28 before CP932 conversion. A
// line of the overlay of op/_UDE.TXT (core/text/text_overlay), keyed
// "<record>" from 0, replaces that record's text. A character that the
// font lacks shows as a blank fullwidth cell, with a warning
// (pc98/zun/glyphs).
// The allocator keeps all storage, including partial loads.
RESULT VerdictAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    VERDICT_ASSETS *out);
