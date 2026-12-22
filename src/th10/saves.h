#pragma once

#include "th10/session.h"

#include "core/base/result.h"
#include "core/io/reader.h"
#include "core/io/writer.h"

#include <stddef.h>
#include <stdint.h>

// Keeps scoreth10.dat in memory, so a tick never opens a file, and reads
// and writes its format. The file is read and written through
// Host_GetUserFiles, after the tick that saved it.

// Counts the records of scoreth10.dat: one per shot, character *
// SHOT_TYPE_COUNT + shot type, then one for every shot together.
#define SCORE_SHOT_COUNT (CHARACTER_COUNT * SHOT_TYPE_COUNT)
#define SCORE_ALL_SHOTS SCORE_SHOT_COUNT
#define SCORE_SHOT_SLOT_COUNT (SCORE_SHOT_COUNT + 1)

#define HIGH_SCORE_LIST_SIZE 10
#define HIGH_SCORE_NAME_BYTES 9
#define SPELL_CARD_COUNT 110
#define SPELL_CARD_NAME_BYTES 0x80
// Counts the stages that practice offers, 1 to 6, on each difficulty but
// Extra.
#define PRACTICE_STAGE_COUNT 6
// Counts the tracks whose hearing scoreth10.dat records.
#define SCORE_BGM_COUNT 32
// Counts the random words of the settings record, which the original
// draws from the gameplay RNG and never reads.
#define SCORE_RANDOM_COUNT 512

// Holds one entry of a high score list. name holds eight CP932 bytes and a
// NUL.
typedef struct {
    int32_t score; // in units of ten points
    uint8_t stage;
    uint8_t continues;
    uint8_t name[HIGH_SCORE_NAME_BYTES];
    uint8_t reserved;
    uint32_t date;
    float slowdown;
} HIGH_SCORE;

// Holds the record of one spell card: its name once met, the captures and
// attempts, its index and its difficulty.
typedef struct {
    uint8_t name[SPELL_CARD_NAME_BYTES];
    int32_t captures;
    int32_t attempts;
    int32_t index;
    int32_t difficulty;
} SPELL_CARD_HISTORY;

// Holds the best score of one practice stage, and whether it is open.
typedef struct {
    int32_t score; // in units of ten points
    uint8_t reserved;
    bool open;
    uint8_t reserved_06[2];
} PRACTICE_SCORE;

// Holds the "CR" record of one shot, or of every shot together.
typedef struct {
    HIGH_SCORE high_scores[DIFFICULTY_COUNT][HIGH_SCORE_LIST_SIZE];
    int32_t play_count;
    int32_t play_frames;
    // Counts the clears of each difficulty, Extra included.
    int32_t clears[DIFFICULTY_COUNT];
    PRACTICE_SCORE practice[DIFFICULTY_EXTRA][PRACTICE_STAGE_COUNT];
    SPELL_CARD_HISTORY spell_cards[SPELL_CARD_COUNT];
} SCORE_RECORD;

// Holds the "ST" record: the name entered last, the shots that cleared
// the game, which opens Extra to them, and the tracks heard, numbered as
// in musiccmt.txt.
typedef struct {
    uint8_t last_name[HIGH_SCORE_NAME_BYTES];
    uint8_t reserved_15[7];
    bool cleared[CHARACTER_COUNT][SHOT_TYPE_COUNT];
    uint8_t reserved_22[4];
    bool bgm_heard[SCORE_BGM_COUNT];
    uint16_t random[SCORE_RANDOM_COUNT];
    uint8_t reserved_446[2];
} SCORE_SETTINGS;

// Holds what scoreth10.dat holds.
typedef struct {
    // Holds the flags of the file header, which a save keeps.
    uint32_t flags;
    SCORE_RECORD records[SCORE_SHOT_SLOT_COUNT];
    SCORE_SETTINGS settings;
} SCORE_FILE;

// Reads scoreth10.dat into memory. A missing file counts as empty.
void Saves_Load(void);

// Writes the files that the simulation saved since the last call. Reports
// the failure. A file that fails to write is dropped, so a later call
// never writes it.
RESULT Saves_Write(void);

// Releases the files in memory and drops the saves not written.
void Saves_Free(void);

// Fills records and settings with the defaults of a new file
// (Saves_ResetScoreFile) and draws the random words of settings from the
// gameplay RNG, then reads scoreth10.dat, as the simulation last saved it
// or as it was read, over them as Saves_ReadScoreFile does. Keeps the
// flags of its header for Saves_PutScoreRecords. Logs a failure to read.
void Saves_LoadScoreRecords(
    SCORE_RECORD records[SCORE_SHOT_SLOT_COUNT], SCORE_SETTINGS *settings);

// Replaces scoreth10.dat with the file that Saves_WriteScoreFile writes
// from records and settings, under the flags that Saves_LoadScoreRecords
// kept.
void Saves_PutScoreRecords(
    const SCORE_RECORD records[SCORE_SHOT_SLOT_COUNT],
    const SCORE_SETTINGS *settings);

// Fills file with the defaults of a new file: in each record, the ten
// high scores of each difficulty, "--------" on stage 1 from 1,000,000
// down to 100,000, and each spell card's index and difficulty; a blank
// last name and random words of 0.
void Saves_ResetScoreFile(SCORE_FILE *file);

// Returns the number of spell cards of difficulty.
int32_t Saves_CountSpellCards(int32_t difficulty);

// Reads a score file into file: removes the cipher of stg/crypt, unpacks
// the records with LZSS and copies each record whose version, checksum and
// size are right over the one of file. Reports failure, and sets the
// flags to those of a new file, when the magic or the version does not
// match, when a record has an unknown tag or when one reaches past the
// data. The records copied before the failure stay, as in the original.
RESULT Saves_ReadScoreFile(READER *reader, SCORE_FILE *file);

// Writes file as the original saves it: the header, then each record with
// its checksum, packed with LZSS and encrypted.
void Saves_WriteScoreFile(WRITER *writer, const SCORE_FILE *file);
