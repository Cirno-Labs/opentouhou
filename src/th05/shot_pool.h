#pragma once

#include "th05/session.h"

#include "pc98/zun/bfnt.h"
#include "pc98/zun/math16.h"

// Runs MAIN's 64 player shots and the 24 sprites of shots that hit. Every
// character fires its own volleys at power levels 2..9 through a strategy;
// levels 0 and 1 share one straight shot. The trigger runs an 18-frame
// clock, and each strategy fires on the frames its cycle bits select.

// The 18-frame clock's frames, as the bits a strategy's volley tests.
typedef enum {
    // Frames 18, 12 and 6.
    SHOT_EVERY_6 = 1,
    // Frames 18 and 9.
    SHOT_EVERY_9 = 2,
    // Frames 18, 15, 12, 9, 6 and 3.
    SHOT_EVERY_3 = 4,
    // Frame 18.
    SHOT_EVERY_18 = 8,
} SHOT_CYCLE;

// How a shot steers after it leaves. Homing shots turn to the target for
// 16 frames. Missiles speed up upwards by 1/4 pixel each frame; the left
// one bends right and the right one left by 1/16 pixel each frame.
typedef enum {
    SHOT_STRAIGHT,
    SHOT_HOMING,
    SHOT_MISSILE_LEFT,
    SHOT_MISSILE_RIGHT,
    SHOT_MISSILE,
} SHOT_KIND;

// A shot, as a strategy fills it in. pattern is the global pattern of its
// first cel; angle is the last one Aim set.
typedef struct {
    uint8_t flag;
    uint8_t age;
    MATH16_VECTOR position;
    MATH16_VECTOR previous;
    MATH16_VECTOR velocity;
    uint8_t pattern;
    uint8_t kind;
    uint8_t damage;
    uint8_t angle;
} SHOT;

// One character's volleys at levels 2..9. Each gets the clock's cycle
// bits, nonzero, and returns at once when none of its bits is set.
typedef struct {
    void (*fire[8])(uint8_t cycle);
} SHOT_POOL_STRATEGY;

// The pattern of the shots the options fire.
#define SHOT_OPTION_PATTERN 22

extern const SHOT_POOL_STRATEGY g_ShotPoolReimu;
extern const SHOT_POOL_STRATEGY g_ShotPoolMarisa;
extern const SHOT_POOL_STRATEGY g_ShotPoolMima;
extern const SHOT_POOL_STRATEGY g_ShotPoolYuuka;

// The power 1..128, its level 0..9 and the power items collected at full
// power, up to 42.
typedef struct {
    uint8_t power;
    uint8_t level;
    uint16_t overflow;
} SHOT_POWER;

extern const SHOT_POWER *const g_ShotPower;

// The bomb's part in a hit test: its frame and the player's position,
// from which Marisa's bomb hits.
typedef struct {
    uint8_t frame;
    MATH16_VECTOR player;
} SHOT_BOMB;

// Starts MAIN with power one for rank 0..4. extra selects the Extra
// stage's damage. Borrows a 16 by 16 packed pattern bank covering global
// patterns 20..35 until End. Requires a valid character.
void ShotPool_Begin(
    CHARACTER character, uint8_t rank, bool extra,
    const BFNT_PATTERN_BANK *small_patterns);
void ShotPool_End(void);

// Clears the 64 shots, the hit sprites and their cursor. A shot written
// past the pool's end stays.
void ShotPool_ResetPool(void);

// Stops the trigger's clock.
void ShotPool_ResetFiring(void);

// Makes the next UpdateFire stop the clock without firing, even when the
// trigger is pressed, as Marisa's bomb does on each of its laser frames.
void ShotPool_BlockFiring(void);

// Sets power 1..128 without refreshing the shot level or HUD.
void ShotPool_SetPower(uint8_t power);

// Selects the shot level from power and draws the power HUD.
void ShotPool_RefreshLevel(void);
void ShotPool_ResetOverflow(void);

// Adds with WORD arithmetic, then clamps the count to 42.
uint16_t ShotPool_AddOverflow(uint8_t amount);

// Starts the 18-frame clock when pressed while it stands, then fires the
// volley of the clock's frame from the player's position and advances it.
// Returns whether to play sound effect 1, on frames 18, 12 and 6.
bool ShotPool_UpdateFire(bool pressed, MATH16_VECTOR player);

// Takes a shot for the current volley: alive at the player, flying up at
// 12 pixels per frame with pattern 20. Skips the slot after each one it
// takes, and may take the record past the pool's end, which nothing
// updates. Returns nullptr when the pool is full.
SHOT *ShotPool_Add(void);

// Moves a shot from the player to the left (side -1) or right (side 1)
// option, distance pixels further out.
void ShotPool_MoveToOption(SHOT *shot, int8_t side, uint8_t distance);

// Sets the velocity to 12 pixels per frame at the angle and stores it.
void ShotPool_Aim(SHOT *shot, uint8_t angle);

// Picks an angle from minimum up to maximum - 1; the width must be a
// power of two.
uint8_t ShotPool_RandomAngle(uint8_t minimum, uint8_t maximum);

// Returns how many shots a volley fires: none when the cycle has neither
// bit, count plus extra when it has the secondary bit, count otherwise.
uint8_t ShotPool_CountVolley(
    uint8_t cycle, uint8_t primary, uint8_t secondary, uint8_t count,
    uint8_t extra);

// Moves shots and hit sprites, steering homing shots towards homing, and
// caches the live shots for the hit tests and Draw. Homing X -15984
// denotes no target.
void ShotPool_Update(MATH16_VECTOR homing);

// Hits the cached shots in the box around center, turning each into a hit
// sprite with a spark on every second hit, and adds the damage to Score.
// Each shot deals its damage divided by the hit count so far, at least
// one. bomb is nullptr unless the player bombs; frame is the stage frame.
uint16_t ShotPool_Hit(
    MATH16_VECTOR center, MATH16_VECTOR radius, bool against_boss,
    const SHOT_BOMB *bomb, uint16_t frame);

// Hit without the bomb and boss rules, reflecting each shot that hits as
// a bullet of the current template at a random angle, except on three of
// every four frames at rank 0. Reports a reflected bullet on the player.
uint16_t ShotPool_HitReflect(
    MATH16_VECTOR center, MATH16_VECTOR radius, MATH16_VECTOR player,
    uint16_t frame, bool *player_hit);

// Marks the 16 by 16 boxes at the previous positions of every shot and
// hit sprite.
void ShotPool_Invalidate(void);

// Draws the cached shots that did not hit, then the hit sprites.
void ShotPool_Draw(bool scroll_active);
