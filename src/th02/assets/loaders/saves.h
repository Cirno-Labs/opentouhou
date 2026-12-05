#pragma once

// The save files: HUUHI.DAT, five sections with checksums and the clear
// markers that unlock Extra, and the import of the original huuma.cfg.

#include "th02/settings.h"

#include "core/io/reader.h"
#include "core/io/writer.h"
#include "core/vfs.h"

#define HIGH_SCORES_SECTIONS 5
#define HIGH_SCORES_PLACES 10
#define HIGH_SCORES_NAME_GLYPHS 7
#define HIGH_SCORES_SECTION_SIZE 182

typedef struct {
    int32_t score;
    uint8_t name_glyphs[HIGH_SCORES_NAME_GLYPHS];
    uint8_t stage;
    uint8_t shot_type;
    uint8_t day;
    uint8_t month;
    int16_t year;
} HIGH_SCORE_RECORD;

typedef struct {
    int16_t cleared;
    HIGH_SCORE_RECORD records[HIGH_SCORES_PLACES];
} HIGH_SCORE_SECTION;

typedef struct {
    HIGH_SCORE_SECTION sections[HIGH_SCORES_SECTIONS];
} HIGH_SCORES;

typedef struct {
    bool game[3];
    bool extra[3];
    bool extra_unlocked;
} HIGH_SCORE_CLEARS;

// Returns the clears; Extra unlocks only with markers 318/118/218 in
// sections 0..2, and Extra clears are bits 0..2 of section 3.
void Saves_GetClears(const HIGH_SCORES *scores, HIGH_SCORE_CLEARS *out);

// Marks a clear in the scores' clear markers and returns its section index,
// or -1 for a normal clear with continues, which marks nothing.
int8_t Saves_MarkClear(
    HIGH_SCORES *scores, uint8_t shot_type, bool extra,
    uint16_t continues_used);

// Loads the user's HUUHI.DAT, or imports the original's while no
// config.ini exists, or else the factory tables, and saves the result when
// the user had none. A corrupt user file is removed, failing the load.
RESULT Saves_LoadScores(VFS *original_files, VFS *user_files, HIGH_SCORES *out);

// Writes HUUHI.DAT to the user files, replacing it atomically.
RESULT Saves_SaveScores(VFS *user_files, const HIGH_SCORES *scores);

// Imports the original settings read-only when config.ini is absent; an
// empty config.ini counts as present.
RESULT Saves_ImportSettings(
    VFS *original_files, const VFS *user_files, SETTINGS *settings);
