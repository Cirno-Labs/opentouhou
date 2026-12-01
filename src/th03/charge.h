#pragma once

// Runs all nine charge-shot families and their shared Reimu hit cadence.

#include "th03/random.h"

#include "pc98/zun/math16.h"
#include "pc98/zun/pi.h"

typedef struct {
    uint8_t damage;
    bool one_hit;
    int16_t sound;
} CHARGE_HIT;

// A sound ID or -1, and the changes to the owning player's charged gauge
// and shot.
typedef struct {
    int16_t sound;
    bool clear_charge;
    bool stop_shooting;
    bool resume_shooting;
} CHARGE_RESULT;

// Resets all charge state for a new battle; character IDs are zero-based.
void Charge_Init(const uint8_t characters[2]);

// Clears only Reimu, Mima, Marisa and Ellen slot flags. Keeps controller
// bytes, shared cadence, payloads and the other five families.
void Charge_BeginRound(void);

// Adds the selected family at center.
CHARGE_RESULT Charge_Add(uint8_t player, MATH16_VECTOR center, RANDOM *random);

// Adds a Reimu/Ellen Hyper projectile, refreshes Marisa's beam, or starts
// Rikako's player-centered field.
CHARGE_RESULT Charge_AddHyper(
    uint8_t player, MATH16_VECTOR center, RANDOM *random);

// Ends the player-centered Rikako field when Hyper finishes.
void Charge_EndHyper(uint8_t player);

// Advances one player's family and its effects on charge/firing state.
// boss is the transformed target point, or null for enemy targeting.
// Ordinary family updates emit at most one sound.
CHARGE_RESULT Charge_Update(
    uint8_t player, MATH16_VECTOR center, const MATH16_VECTOR *boss);

// Tests an inclusive box and applies the family's hit effects and random
// hit circles. sound is -1 unless the hit starts Yumemi's explosion.
CHARGE_HIT Charge_Hit(
    uint8_t player, MATH16_VECTOR center, MATH16_VECTOR radius,
    uint16_t result_frame, RANDOM *random, int16_t foreground_shift);

// Draws one player's charge attacks from the character's shot sheet
// (16.PI) and extra-attack sheet (EX.PI), without changing state.
void Charge_Draw(
    uint8_t player, const PI_IMAGE *normal, const PI_IMAGE *extra,
    uint16_t result_frame, int16_t foreground_shift);
