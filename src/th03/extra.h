#pragma once

// Owns the nine Extra-attack families and Ellen's retained trails.

#include "th03/bullets.h"
#include "th03/playfield.h"

// Kotohime's detonation pattern, which Gauge sets.
typedef struct {
    uint8_t count;
    bool reverse;
    BULLET_TYPE type;
} EXTRA_PATTERN;

typedef struct {
    PLAYFIELD_FRAME frame;
    EXTRA_PATTERN pattern;
    uint8_t bullet_speed;
    bool bombs[2];
    bool banner;
} EXTRA_INPUT;

// Starts a MAIN lifetime with zero-based character IDs 0..8.
void Extra_Init(const uint8_t characters[2]);

// Frees slots, retaining payloads and Ellen's histories.
void Extra_BeginRound(void);

// Launches the selected family toward the opponent's field, taking the
// first free slots. Ellen and Kana draw randomness even when saturated.
void Extra_Add(
    uint8_t owner, MATH16_VECTOR center, RANDOM *random,
    const PLAYFIELD_FRAME *frame);

// Adds an attack from a Gauge or Boss pattern. Yumemi uses slots 8..15;
// Kotohime uses slot 8 or overwrites slot 9 and flies from the player.
// Mima and Chiyuri do not use this allocator.
void Extra_AddSpecial(
    uint8_t owner, MATH16_VECTOR center, uint8_t angle, uint8_t mode,
    const PLAYFIELD_FRAME *frame);

// Updates one owner's attacks and stamps the opponent's collision map.
void Extra_Update(uint8_t owner, RANDOM *random, const EXTRA_INPUT *input);

// Draws one owner's attacks from its selected 16.PI/EX.PI and EN2.PI.
// Reimu's animation advances only here, once per actual battle draw.
void Extra_Draw(
    uint8_t owner, const PI_IMAGE *normal, const PI_IMAGE *extra,
    const PI_IMAGE *frame, const int16_t foreground_shift[2]);
