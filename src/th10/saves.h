#pragma once

#include "th10/session.h"

#include <stdint.h>

// Holds the records of scoreth10.dat.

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
