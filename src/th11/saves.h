#pragma once

#include "th11/replay.h"

#include "core/base/result.h"
#include "core/io/reader.h"
#include "core/io/writer.h"

#include <stddef.h>
#include <stdint.h>

// Owns cached score and replay bytes and queued user-file output.
// Reads and writes score and settings records field by field.

#define SCORE_CHARACTER_COUNT 2
#define SCORE_PARTNER_COUNT 3
#define SCORE_DIFFICULTY_COUNT 5
#define SCORE_DIFFICULTY_EXTRA 4
#define SCORE_SHOT_COUNT 6
#define SCORE_ALL_SHOTS 6
#define SCORE_SHOT_SLOT_COUNT 7
#define SCORE_ENDING_SEEN 1
#define SCORE_ENDING_NORMAL_CLEAR 0x10

#define HIGH_SCORE_LIST_SIZE 10
#define HIGH_SCORE_NAME_BYTES 9
#define SPELL_CARD_COUNT 175
#define SPELL_CARD_NAME_BYTES 0x80
// Counts the stages that practice offers, 1 to 6, on each difficulty but
// Extra.
#define PRACTICE_STAGE_COUNT 6
// Counts the tracks whose hearing scoreth11.dat records.
#define SCORE_BGM_COUNT 32
// Counts the random words of the settings record, which the original
// draws from the gameplay RNG and never reads.
#define SCORE_RANDOM_COUNT 512

// Holds the stage of a high score whose run cleared the game, or Extra.
#define HIGH_SCORE_CLEARED_STAGE 8

// Holds a high score with an eight-byte CP932 name and NUL.
typedef struct {
    // Counts units of ten points.
    int32_t score;
    // Holds 1..6, 7 for Extra, or HIGH_SCORE_CLEARED_STAGE.
    uint8_t stage;
    uint8_t continues;
    uint8_t name[HIGH_SCORE_NAME_BYTES];
    uint8_t reserved;
    int64_t date;
    float slowdown;
} HIGH_SCORE;

// Holds a spell card's history and format identifiers.
typedef struct {
    uint8_t name[SPELL_CARD_NAME_BYTES];
    int32_t captures;
    int32_t attempts;
    int32_t index;
    int32_t difficulty;
} SPELL_CARD_HISTORY;

// Holds the best score of one practice stage, and whether it is open.
typedef struct {
    // Counts units of ten points.
    int32_t score;
    // Is set with open when the stage is cleared.
    bool cleared;
    bool open;
    uint8_t reserved_06[2];
} PRACTICE_SCORE;

// Holds the "CR" record of one shot, or of every shot together.
typedef struct {
    HIGH_SCORE high_scores[SCORE_DIFFICULTY_COUNT][HIGH_SCORE_LIST_SIZE];
    int32_t play_count;
    int32_t play_frames;
    // Counts the clears of each difficulty, Extra included.
    int32_t clears[SCORE_DIFFICULTY_COUNT];
    PRACTICE_SCORE practice[SCORE_DIFFICULTY_EXTRA][PRACTICE_STAGE_COUNT];
    SPELL_CARD_HISTORY spell_cards[SPELL_CARD_COUNT];
} SCORE_RECORD;

// Holds the ST settings record and raw ending flags.
// Uses musiccmt.txt numbering for heard tracks.
typedef struct {
    uint8_t last_name[HIGH_SCORE_NAME_BYTES];
    uint8_t reserved_15;
    // Stores SCORE_ENDING_* bits, assigned each time an ending runs.
    uint8_t bad_endings[SCORE_CHARACTER_COUNT][SCORE_PARTNER_COUNT];
    // Stores good-ending SCORE_ENDING_* bits.
    uint8_t cleared[SCORE_CHARACTER_COUNT][SCORE_PARTNER_COUNT];
    uint8_t any_cleared;
    uint8_t reserved_23[3];
    bool bgm_heard[SCORE_BGM_COUNT];
    uint16_t random[SCORE_RANDOM_COUNT];
    uint8_t reserved_446[2];
} SCORE_SETTINGS;

// Holds what scoreth11.dat holds.
typedef struct {
    // Holds the flags of the file header, which a save keeps.
    uint32_t flags;
    SCORE_RECORD records[SCORE_SHOT_SLOT_COUNT];
    SCORE_SETTINGS settings;
} SCORE_FILE;

#define SAVED_REPLAY_NUMBERED_COUNT 25
#define SAVED_REPLAY_SLOT_COUNT 75
#define SAVED_REPLAY_PATH_SIZE 0x200

typedef struct {
    bool valid;
    char path[SAVED_REPLAY_PATH_SIZE];
    REPLAY_SUMMARY summary;
    // Hold CP932 byte glyphs for ASCII's byte cells, not Unicode text.
    char display_name[HIGH_SCORE_NAME_BYTES];
    char user_label[5];
    REPLAY_CALENDAR calendar;
} SAVED_REPLAY;

// Invalidates cached replay entries and requests a fresh host scan, without IO.
void Saves_RequestReplayScan(void);

// Fulfils a requested scan outside ticks, keeping raw playback bytes.
void Saves_ScanReplays(void);

// Reports completion even when no readable replay files exist.
bool Saves_AreReplaysReady(void);

// Borrows a cached entry, or returns nullptr for an out-of-range slot.
const SAVED_REPLAY *Saves_GetSlot(int32_t slot);

// Consumes data on every path. Parses and caches a numbered replay and
// queues its user-file write, with calendar already sampled outside ticks.
RESULT Saves_PutReplayFile(
    int32_t slot, uint8_t *data, size_t size, const REPLAY_CALENDAR *calendar);

// Reads scoreth11.dat into memory.
void Saves_Load(void);

// Writes the files that the simulation saved since the last call. Reports
// the first failure. A file that fails to write is dropped, so a later
// call never writes it.
RESULT Saves_Write(void);

// Releases the files in memory and drops the saves not written.
void Saves_Free(void);

// Fills records and settings with the defaults of a new file, then reads
// scoreth11.dat over them as Saves_ReadScoreFile does. Keeps the flags of
// its header for Saves_PutScoreRecords. Logs a failure to read.
// Draws 512 gameplay RNG words before applying cached settings.
void Saves_LoadScoreRecords(
    SCORE_RECORD records[SCORE_SHOT_SLOT_COUNT], SCORE_SETTINGS *settings);

// Replaces scoreth11.dat with the file that Saves_WriteScoreFile writes
// from records and settings, under the flags that Saves_LoadScoreRecords
// kept.
void Saves_PutScoreRecords(
    const SCORE_RECORD records[SCORE_SHOT_SLOT_COUNT],
    const SCORE_SETTINGS *settings);

// Fills file with new-file defaults. Leaves random words zero.
void Saves_ResetScoreFile(SCORE_FILE *file);

// Returns the number of spell cards of difficulty.
int32_t Saves_CountSpellCards(int32_t difficulty);

// Returns the difficulty of spell card card, from 0.
int32_t Saves_GetSpellCardDifficulty(int32_t card);

// Reads a score file into file, over the records it already holds.
// Reports failure, and sets the flags to those of a new file, when the
// magic or the version does not match, when a record has an unknown tag
// or when one reaches past the data. The records copied before the
// failure stay.
RESULT Saves_ReadScoreFile(READER *reader, SCORE_FILE *file);

// Writes file as the original saves it: the header, then each record with
// its checksum, packed with LZSS and encrypted.
void Saves_WriteScoreFile(WRITER *writer, const SCORE_FILE *file);
