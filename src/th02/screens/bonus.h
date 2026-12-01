#pragma once

// The stage-clear and Extra-clear bonus screen: awarding it, drawing it,
// and the waits that hold it on screen.

#include "th02/assets/scripts.h"
#include "th02/input.h"

typedef enum {
    BONUS_RANK,
    BONUS_PERFORMANCE,
    BONUS_BOMBS,
    BONUS_MISSES,
    BONUS_START_BOMBS,
    BONUS_START_LIVES,
    BONUS_EXTRA_CLEAR,
    BONUS_EXTRA_MISSES,
    BONUS_EXTRA_BOMBS,
    BONUS_EXTRA_TIME,
} BONUS_LABEL;

typedef struct {
    int8_t rank;
    int16_t performance;
    int16_t point_items;
    uint8_t bombs_used;
    uint8_t misses;
    uint8_t start_bombs;
    uint8_t start_lives;
    uint32_t sigma_frames;
} BONUS_RUN;

typedef struct {
    int16_t sum;
    int32_t amount;
    uint16_t keys;
} BONUS_RESULT;

typedef struct {
    bool complete;
} BONUS_EVENTS;

// Clears the bonus wait state, once at startup.
void Bonus_Init(void);

// Awards the bonus, then starts the given number of release/press waits;
// returns the amount and the sensed keys.
BONUS_RESULT Bonus_Begin(
    const BONUS_ASSETS *assets, const BONUS_RUN *run, bool extra, uint8_t waits,
    const INPUT_SAMPLE *input);

// Runs one wait frame, ignoring movement and Space.
BONUS_EVENTS Bonus_Update(const INPUT_SAMPLE *input);
