#pragma once

// Owns both players' controls, health, weapons and Hyper state, CPU charge
// thresholds, movement history and shared velocity.

#include "th03/playfield.h"
#include "th03/random.h"
#include "th03/session.h"

#include "pc98/zun/bfnt.h"
#include "pc98/zun/math16.h"
#include "pc98/zun/pi.h"

typedef struct {
    const MATH16_VECTOR *boss_target;
    uint32_t frame;
    uint16_t result_frame;
    int16_t palette_tone;
    int16_t foreground_shift;
    bool banner;
} PLAYER_INPUT;

typedef struct {
    bool suppress_collision;
    bool damage_all;
    bool spent_bomb;
} PLAYER_ACTION;

typedef struct {
    uint16_t gauge_available;
    uint16_t gauge_charged;
    int8_t halfhearts;
    uint8_t bombs;
    bool hyper_active;
} PLAYER_HUD;

typedef struct {
    uint8_t halfhearts;
    bool hit;
    bool defeated;
} PLAYER_HIT;

typedef struct {
    bool active;
    bool started;
    bool finished;
    int16_t foreground_shift;
    int16_t palette_tone;
} PLAYER_LOSS;

// Starts a MAIN lifetime with zero-based character IDs 0..8.
void Player_Init(const uint8_t characters[2]);

// Resets round health, protection and motion, then rolls 64 thresholds
// each with direct RNG draws. Keeps base speeds, movement history, normal
// poses, knockback angle/length and shared velocity.
void Player_BeginRound(RANDOM *random);

// Advances human/CPU controls, motion, charge, ordinary weapons and Hyper.
// Posts sounds in call order. damage_all requests one frame on this field;
// suppress_collision covers knockback, charge release and active Hyper.
// Loss and hit queries run separately in battle order.
PLAYER_ACTION Player_Update(
    uint8_t player, uint16_t keys, RANDOM *random, SESSION *session,
    const PLAYER_INPUT *input);

// Queries the player's four-tile collision box, updates damage and skill,
// and starts knockback or defeat. suppressed covers charge/Hyper/defeat and
// the controls update's knockback flag. tone and shift are simulation state.
PLAYER_HIT Player_CheckHit(
    uint8_t player, SESSION *session, uint8_t cpu_damage_additional,
    int16_t tone, int16_t foreground_shift, bool suppressed);

// Advances a loss countdown and the shared explosion geometry. Active
// ticks request two reset frames. started requests sound 14, the explosion
// phase and damage to the other field; finished requests the winner,
// round-win HUD, banner phase and result-frame reset. The battle's banner
// phase must skip this call, including the second player's same-tick call.
PLAYER_LOSS Player_UpdateLoss(
    uint8_t player, int16_t foreground_shift, uint16_t result_frame);

MATH16_VECTOR Player_GetCenter(uint8_t player);

// Supplies the counters and gauge state drawn by HUD.
PLAYER_HUD Player_GetHud(uint8_t player);

// Increases each player's next-hit damage up to six at the ring refill.
void Player_AdvanceDamage(void);

// Adds available gauge up to 4080 outside Hyper. Round retries retain it.
void Player_AddGauge(uint8_t player, uint8_t amount);

// Advances the player's charge-shot family, which may clear the charged
// gauge or lock and unlock ordinary firing. boss is as for Charge_Update.
void Player_UpdateCharge(uint8_t player, const MATH16_VECTOR *boss);

// Tests an Extra or Boss target against shots, charge and even-frame Bomb
// damage, without consuming chain explosions.
// Banner defeat and targets above the top edge suppress the whole test.
uint8_t Player_HitAttack(
    uint8_t player, MATH16_VECTOR center, MATH16_VECTOR radius, bool bomb,
    bool banner, RANDOM *random, const PLAYFIELD_FRAME *frame);

// Restores a CPU retry's position, keeping shared velocity and normal pose.
void Player_RestoreCenter(uint8_t player, MATH16_VECTOR center);

// Attempts one exact direction without human conflicting-key retries.
// Invalid and idle input clear velocity; only valid input moves the center.
bool Player_Move(uint8_t player, uint16_t direction);

// Draws both base poses or loss explosions, then both glow and charge
// overlays. Uses nine-cell 32x32 CH.BF2 banks and 16-cell 32x16 ZIKICW.BF2.
// page_back selects protected glow poses; drawing does not advance state.
void Player_Draw(
    const BFNT *const patterns[2], const BFNT *rings, const PI_IMAGE *enemy,
    const int16_t foreground_shift[2], uint16_t result_frame, bool page_back);
