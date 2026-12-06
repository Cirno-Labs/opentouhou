#pragma once

// Runs all nine charge-shot families and their shared Reimu hit cadence.

#include "th03/audio.h"
#include "th03/display/draw.h"

#include "pc98/zun/math16.h"
#include "pc98/zun/pi.h"

typedef struct {
    uint8_t damage;
    bool one_hit;
    AUDIO_EFFECT sound;
} CHARGE_HIT;

// An effect or AUDIO_EFFECT_NONE, and the changes to the owning player's
// charged gauge and shot.
typedef struct {
    AUDIO_EFFECT sound;
    bool clear_charge;
    bool stop_shooting;
    bool resume_shooting;
} CHARGE_RESULT;

// Where one player's charge attacks draw: the field clip, the result
// frame and the foreground shift.
typedef struct {
    CLIP clip;
    uint8_t player;
    uint16_t frame;
    int16_t shift;
} CHARGE_DRAW;

// The inclusive box a hit test checks, with its corners precomputed.
typedef struct {
    MATH16_VECTOR center;
    MATH16_VECTOR radius;
    MATH16_VECTOR left;
    MATH16_VECTOR right;
    uint16_t result_frame;
    int16_t foreground_shift;
} CHARGE_TARGET;

// One character's charge shot. init clears the character's state for a
// new battle. begin_round, add_hyper and end_hyper are null for
// characters with nothing to do there.
typedef struct {
    void (*init)(void);
    void (*begin_round)(void);
    CHARGE_RESULT (*add)(uint8_t player, MATH16_VECTOR center);
    CHARGE_RESULT (*add_hyper)(uint8_t player, MATH16_VECTOR center);
    void (*end_hyper)(uint8_t player);
    CHARGE_RESULT (*update)(
        uint8_t player, MATH16_VECTOR center, const MATH16_VECTOR *boss);
    CHARGE_HIT (*hit)(uint8_t player, const CHARGE_TARGET *target);
    void (*draw)(
        CHARGE_DRAW draw, const PI_IMAGE *normal, const PI_IMAGE *extra);
} CHARGE_STRATEGY;

extern const CHARGE_STRATEGY g_ChargeReimu;
extern const CHARGE_STRATEGY g_ChargeMima;
extern const CHARGE_STRATEGY g_ChargeMarisa;
extern const CHARGE_STRATEGY g_ChargeEllen;
extern const CHARGE_STRATEGY g_ChargeKotohime;
extern const CHARGE_STRATEGY g_ChargeKana;
extern const CHARGE_STRATEGY g_ChargeRikako;
extern const CHARGE_STRATEGY g_ChargeChiyuri;
extern const CHARGE_STRATEGY g_ChargeYumemi;

// Resets all charge state for a new battle; character IDs are zero-based.
void Charge_Init(const uint8_t characters[2]);

// Clears only Reimu, Mima, Marisa and Ellen slot flags. Keeps controller
// bytes, shared cadence, payloads and the other five families.
void Charge_BeginRound(void);

// Adds the selected family at center.
CHARGE_RESULT Charge_Add(uint8_t player, MATH16_VECTOR center);

// Adds a Reimu/Ellen Hyper projectile, refreshes Marisa's beam, or starts
// Rikako's player-centered field.
CHARGE_RESULT Charge_AddHyper(uint8_t player, MATH16_VECTOR center);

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
    uint16_t result_frame, int16_t foreground_shift);

// Draws one player's charge attacks from the character's shot sheet
// (16.PI) and extra-attack sheet (EX.PI), without changing state.
void Charge_Draw(
    uint8_t player, const PI_IMAGE *normal, const PI_IMAGE *extra,
    uint16_t result_frame, int16_t foreground_shift);

// Moves center by velocity, wrapping each coordinate to 16 bits.
void Charge_Advance(MATH16_VECTOR *center, MATH16_VECTOR velocity);

// Returns whether center is radius or more outside the playfield.
bool Charge_Outside(MATH16_VECTOR center, int16_t radius);

// Returns whether center lies within margin of the box left..right.
bool Charge_Overlap(
    MATH16_VECTOR center, MATH16_VECTOR left, MATH16_VECTOR right,
    int16_t margin);

// Adds a hit circle at a random point of the box at left, radius*2 wide.
void Charge_Circle(
    uint8_t player, MATH16_VECTOR left, MATH16_VECTOR radius, int16_t shift);

// Returns the width x height sprite at x, y of a 320-wide sheet.
SPRITE_VIEW Charge_View(
    const PI_IMAGE *picture, uint16_t x, uint16_t y, uint16_t width,
    uint16_t height);

// Draws sprite at center plus x, y in the player's field.
void Charge_Put(
    const CHARGE_DRAW *draw, SPRITE_VIEW sprite, MATH16_VECTOR center,
    int16_t x, int16_t y, int16_t color, DRAW_BLEND blend);
