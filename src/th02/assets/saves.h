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

// Fills the factory tables, names of six bullet glyphs dated 1900-01-01,
// with no clears.
void Saves_DefaultScores(HIGH_SCORES *scores);

// Reads one section, checking its checksums but not its field ranges.
RESULT Saves_ReadSection(READER *reader, HIGH_SCORE_SECTION *out);

// Writes one section with fresh checksums.
RESULT Saves_WriteSection(WRITER *writer, const HIGH_SCORE_SECTION *section);

// Reads all five sections, Extra included; failure leaves out unchanged.
RESULT Saves_ReadScores(READER *reader, HIGH_SCORES *out);
RESULT Saves_WriteScores(WRITER *writer, const HIGH_SCORES *scores);

// Returns the clears; Extra unlocks only with markers 318/118/218 in
// sections 0..2, and Extra clears are bits 0..2 of section 3.
void Saves_GetClears(const HIGH_SCORES *scores, HIGH_SCORE_CLEARS *out);

// Records a clear and returns its section index, or -1 for a normal clear
// with continues.
int8_t Saves_RecordClear(
    HIGH_SCORES *scores, uint8_t shot_type, bool extra,
    uint16_t continues_used);

RESULT Saves_LoadScores(VFS *original_files, VFS *user_files, HIGH_SCORES *out);

// Writes HUUHI.DAT to the user files, replacing it atomically.
RESULT Saves_SaveScores(VFS *user_files, const HIGH_SCORES *scores);

RESULT Saves_ReadSettings(READER *reader, TH02_SETTINGS *out);

// Imports the original settings read-only when config.ini is absent; an
// empty config.ini counts as present.
RESULT Saves_ImportSettings(
    VFS *original_files, const VFS *user_files, TH02_SETTINGS *settings);
