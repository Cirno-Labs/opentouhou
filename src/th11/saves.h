#pragma once

#include "th11/replay.h"

#include "core/base/result.h"
#include "core/io/reader.h"
#include "core/io/writer.h"

#include <stddef.h>
#include <stdint.h>

// Keeps scoreth11.dat and the replays in memory, so a tick never opens a
// file, and reads and writes scoreth11.dat's format.

#define SCORE_CHARACTER_COUNT 2
#define SCORE_PARTNER_COUNT 3
#define SCORE_DIFFICULTY_COUNT 5
#define SCORE_DIFFICULTY_EXTRA 4
// Counts the records of scoreth11.dat: one per shot, character *
// SCORE_PARTNER_COUNT + partner, then one for every shot together.
#define SCORE_SHOT_COUNT 6
#define SCORE_ALL_SHOTS 6
#define SCORE_SHOT_SLOT_COUNT 7
// Marks an ending as seen.
#define SCORE_ENDING_SEEN 1
// Marks an ending as seen on Normal or above.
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
// Counts the random words of the settings record, which a load draws
// from the gameplay generator and nothing reads.
#define SCORE_RANDOM_COUNT 512

// Holds the stage of a high score whose run cleared the game, or Extra.
#define HIGH_SCORE_CLEARED_STAGE 8

// Holds one entry of a high score list. name holds eight CP932 bytes and a
// NUL.
typedef struct {
    int32_t score; // in units of ten points
    uint8_t stage; // 1 to 6, 7 for Extra, or HIGH_SCORE_CLEARED_STAGE
    uint8_t continues;
    uint8_t name[HIGH_SCORE_NAME_BYTES];
    uint8_t reserved;
    int64_t date;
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
    bool cleared; // set with open as the stage is cleared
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

// Holds the "ST" record: the name entered last, the endings each shot saw,
// and the tracks heard, numbered as in musiccmt.txt.
typedef struct {
    uint8_t last_name[HIGH_SCORE_NAME_BYTES];
    uint8_t reserved_15;
    // Holds the SCORE_ENDING_* bits of each shot's bad ending, set anew each
    // time it plays.
    uint8_t bad_endings[SCORE_CHARACTER_COUNT][SCORE_PARTNER_COUNT];
    // Holds the SCORE_ENDING_* bits of each shot's good ending, which opens
    // Extra to it.
    uint8_t cleared[SCORE_CHARACTER_COUNT][SCORE_PARTNER_COUNT];
    // Any good ending was seen.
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

// Counts the numbered replays, replay/th11_01.rpy to replay/th11_25.rpy.
#define SAVED_REPLAY_NUMBERED_COUNT 25
// Counts the replays the replay menu shows: the numbered ones, then those
// named replay/th11_ud????.rpy.
#define SAVED_REPLAY_SLOT_COUNT 75
#define SAVED_REPLAY_PATH_SIZE 0x200
// Sizes the name a replay shows: the 12 bytes from the start of its
// summary, and a zero.
#define SAVED_REPLAY_NAME_BYTES 13

// Holds a replay as the replay menu shows it. valid is false for a missing
// or invalid file.
typedef struct {
    bool valid;
    // Holds the replay's path in Host_GetUserFiles, which the replay path
    // of SCENE_EVENT_START_ARGS takes.
    char path[SAVED_REPLAY_PATH_SIZE];
    REPLAY_SUMMARY summary;
    // Holds the player's name in CP932 bytes, one ASCII cell each, up to
    // the first zero byte.
    char display_name[SAVED_REPLAY_NAME_BYTES];
    // Holds the four bytes after "th11_ud" in the file name, for a replay
    // past the numbered ones.
    char user_label[5];
    REPLAY_CALENDAR calendar;
} SAVED_REPLAY;

// Empties the replay slots and asks for a scan of the replays after the
// tick.
void Saves_RequestReplayScan(void);

// Reads the replays again when a tick asked for it, keeping each file's
// bytes for playback. Runs outside a tick.
void Saves_ScanReplays(void);

// Returns whether the scan asked for has run, even when it found nothing.
bool Saves_AreReplaysReady(void);

// Returns replay slot slot, from 0, or nullptr outside the slots.
const SAVED_REPLAY *Saves_GetSlot(int32_t slot);

// Replaces numbered replay slot, from 0, with the size bytes of data, and
// queues the file for Saves_Write. calendar holds the save's date. Takes
// data, a block from g_HeapAllocator, even on failure.
RESULT Saves_PutReplayFile(
    int32_t slot, uint8_t *data, size_t size, const REPLAY_CALENDAR *calendar);

// Reads scoreth11.dat into memory. Runs outside a tick.
void Saves_Load(void);

// Writes the files that the simulation saved since the last call. Reports
// the first failure. A file that fails to write is dropped, so a later
// call never writes it.
RESULT Saves_Write(void);

// Releases the files in memory and drops the saves not written.
void Saves_Free(void);

// Fills records and settings with the defaults of a new file, then reads
// scoreth11.dat over them as Saves_ReadScoreFile does. Keeps the flags of
// its header for Saves_PutScoreRecords. Logs a failure to read. Draws
// the settings' random words from the gameplay generator first.
void Saves_LoadScoreRecords(
    SCORE_RECORD records[SCORE_SHOT_SLOT_COUNT], SCORE_SETTINGS *settings);

// Replaces scoreth11.dat with the file that Saves_WriteScoreFile writes
// from records and settings, under the flags that Saves_LoadScoreRecords
// kept.
void Saves_PutScoreRecords(
    const SCORE_RECORD records[SCORE_SHOT_SLOT_COUNT],
    const SCORE_SETTINGS *settings);

// Fills file with the defaults of a new file: the default high scores,
// each spell card's index and difficulty, a blank last name and random
// words of 0.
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

// Writes file in scoreth11.dat's format: the header, then each record with
// its checksum, packed with LZSS and encrypted.
void Saves_WriteScoreFile(WRITER *writer, const SCORE_FILE *file);
