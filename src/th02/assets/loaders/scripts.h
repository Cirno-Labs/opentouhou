#pragma once

// The game's scripts and labels, decoded once as text RAM text or glyph
// masks: the pause menu's five lines, the bonus labels, the dialogue boxes
// and portraits, both baked into MAIN.EXE and read from the data folder.

#include "th02/assets/loaders/font_assets.h"
#include "th02/assets/loaders/tiles.h"
#include "th02/display/text.h"
#include "th02/session.h"

#include "core/text/text_overlay.h"
#include "core/vfs.h"

typedef struct {
    FONTS_TRAM_TEXT labels[5];
    ALLOCATOR allocator;
} PAUSE_ASSETS;

typedef struct {
    FONTS_TRAM_TEXT labels[10];
    FONTS_TRAM_TEXT point;
    FONTS_TRAM_TEXT times;
    FONTS_TRAM_TEXT equals;
    ALLOCATOR allocator;
} BONUS_ASSETS;

// The text RAM column of the dialogue box lines, and the cells from it to
// the screen edge, where an overlay line is clipped.
#define DIALOGUE_TEXT_COLUMN 14
#define DIALOGUE_LINE_CELLS (TEXT_COLUMNS - DIALOGUE_TEXT_COLUMN)

typedef struct {
    FONTS_TRAM_TEXT lines[2];
} DIALOGUE_BOX;

typedef struct {
    ALLOCATOR allocator;
    DIALOGUE_BOX *boxes;
    uint8_t count;
    FONTS_TRAM_TEXT blank;
    MPN faces;
} DIALOGUE_ASSETS;

#define ENDING_TEXT_LINE_BYTES 44

typedef struct {
    const FONTS_TEXT *lines;
    uint16_t count;
} ENDING_TEXT_SCRIPT;

typedef enum {
    ENDING_LABEL_VERSION,
    ENDING_LABEL_CREDITS_TITLE,
    ENDING_LABEL_PROGRAM,
    ENDING_LABEL_GRAPHICS_1,
    ENDING_LABEL_GRAPHICS_2,
    ENDING_LABEL_GRAPHICS_3,
    ENDING_LABEL_MUSIC,
    ENDING_LABEL_TESTERS_1,
    ENDING_LABEL_TESTERS_2,
    ENDING_LABEL_TESTERS_3,
    ENDING_LABEL_TESTERS_4,
    ENDING_LABEL_TESTERS_5,
    ENDING_LABEL_THANK_YOU,
    ENDING_LABEL_SCORE,
    ENDING_LABEL_CONTINUES,
    ENDING_LABEL_DIFFICULTY,
    ENDING_LABEL_START_LIVES,
    ENDING_LABEL_START_BOMBS,
    ENDING_LABEL_SKILL,
    ENDING_LABEL_COPYRIGHT,
    ENDING_LABEL_COUNT,
} ENDING_LABEL;

typedef struct {
    FONTS_TEXT text[ENDING_LABEL_COUNT];
} ENDING_LABELS;

typedef struct {
    uint8_t counts[12];
    uint8_t faces[12][22];
    uint8_t stage4_intro[8];
    uint8_t stage4_marisa[11];
    uint8_t stage4_before[3];
    uint8_t stage4_after[5];
    uint8_t stage4_no_continue[5];
    uint8_t stage5_continued[22];
    uint8_t stage5_no_continue[17];
    uint8_t stage5_form_continued[5];
    uint8_t stage5_form_no_continue[4];
    FONTS_TRAM_GLYPH digits[10];
} DIALOGUE_SCRIPTS;

typedef struct {
    FONTS_TRAM_TEXT stages[STAGE_COUNT];
    FONTS_TRAM_TEXT music[12];
    FONTS_TRAM_TEXT blank;
    FONTS_TRAM_TEXT music_blank;
    uint8_t halfwidths[6];
    ALLOCATOR allocator;
} STAGE_TITLE_ASSETS;

// Loads the pause labels; the allocator must free individually.
RESULT Scripts_LoadPauseLabels(
    const TEXT_FONT *font, const ALLOCATOR *allocator, PAUSE_ASSETS *out);

// Loads the bonus labels; the allocator must free individually.
RESULT Scripts_LoadBonusLabels(
    const TEXT_FONT *font, const ALLOCATOR *allocator, BONUS_ASSETS *out);

// Loads up to 64 80-byte boxes; the allocator must free individually. A
// line of the overlay of stage<n>.txt (core/text/text_overlay), keyed
// "<box>.<line>" from 0, replaces that box line with one text RAM glyph
// per code point, clipped at the screen edge. A character that the font
// lacks shows as a blank fullwidth cell, with a warning, as in
// pc98/zun/glyphs. The blank clears the widest line, 36 cells at least.
RESULT Scripts_LoadDialogue(
    VFS *files, uint8_t stage, const TEXT_FONT *font,
    const ALLOCATOR *allocator, DIALOGUE_ASSETS *out);

// Loads the stage and music titles; the allocator must free individually.
RESULT Scripts_LoadStageTitles(
    const TEXT_FONT *font, const ALLOCATOR *allocator, STAGE_TITLE_ASSETS *out);

// Loads the static dialogue tables.
RESULT Scripts_LoadDialogueScripts(
    const TEXT_FONT *font, DIALOGUE_SCRIPTS *out);

// Loads the music room's per-track comments from music.txt, 42 bytes per
// line with the first 40 decoded; out holds track_count*lines_per_track
// entries in track-major order. A line of the overlay of music.txt
// (core/text/text_overlay), keyed "<track>.<line>" from 0, replaces that
// comment line, one glyph per code point. A character that the font lacks
// shows as a blank fullwidth cell, with a warning, as in pc98/zun/glyphs.
RESULT Scripts_LoadMusicComments(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    size_t track_count, size_t lines_per_track, FONTS_TEXT *out);

// Loads 1..100 46-byte text records into a group that outlives the script.
// A line of overlay (the overlay of end1.txt or end2.txt, or nullptr),
// keyed "<record>" from 0, replaces that record, one glyph per code point;
// a character that the font lacks shows as a blank fullwidth cell, with a
// warning, as in pc98/zun/glyphs.
RESULT Scripts_LoadEndingStory(
    READER *reader, const TEXT_OVERLAY *overlay, const TEXT_FONT *font,
    const ALLOCATOR *allocator, ENDING_TEXT_SCRIPT *out);

// Overlays twelve verdict titles on the story's records, keeping CR/LF and
// the following bytes up to each terminator, as retail does. A line of
// overlay (the overlay of end3.txt, or nullptr), keyed "<record>" from 0,
// replaces that title with its line, one glyph per code point; a character
// that the font lacks shows as a blank fullwidth cell, with a warning, as
// in pc98/zun/glyphs.
RESULT Scripts_LoadEndingVerdict(
    READER *story, READER *titles, const TEXT_OVERLAY *overlay,
    const TEXT_FONT *font, const ALLOCATOR *allocator, ENDING_TEXT_SCRIPT *out);

// Copies the built-in ending labels and difficulty strings into the group.
RESULT Scripts_LoadEndingLabels(
    const TEXT_FONT *font, const ALLOCATOR *allocator, ENDING_LABELS *out);
