#pragma once

// Runs the 320 bullets, shared spawn settings and 48 six-point trails.
// Spawn settings persist across players and calls, including Add's changes.

#include "th03/playfield.h"

#include "pc98/zun/math16.h"
#include "pc98/zun/pi.h"

typedef enum {
    BULLET_PELLET = 1,
    BULLET_STANDARD,
    BULLET_TRANSFER,
    BULLET_CLOUD,
    BULLET_CUSTOM,
    BULLET_ACCELERATING_PELLET,
    BULLET_ACCELERATING_STANDARD,
    BULLET_ACCELERATING_CUSTOM,
} BULLET_TYPE;

typedef enum {
    BULLET_SINGLE,
    BULLET_AIMED,
    BULLET_FAN2,
    BULLET_FAN2_MEDIUM,
    BULLET_FAN2_WIDE,
    BULLET_FAN2_AIMED,
    BULLET_FAN2_MEDIUM_AIMED,
    BULLET_FAN2_WIDE_AIMED,
    BULLET_FAN3,
    BULLET_FAN3_MEDIUM,
    BULLET_FAN3_WIDE,
    BULLET_FAN3_AIMED,
    BULLET_FAN3_MEDIUM_AIMED,
    BULLET_FAN3_WIDE_AIMED,
    BULLET_FAN4,
    BULLET_FAN4_MEDIUM,
    BULLET_FAN4_WIDE,
    BULLET_FAN4_AIMED,
    BULLET_FAN4_MEDIUM_AIMED,
    BULLET_FAN4_WIDE_AIMED,
    BULLET_FAN5,
    BULLET_FAN5_MEDIUM,
    BULLET_FAN5_WIDE,
    BULLET_FAN5_AIMED,
    BULLET_FAN5_MEDIUM_AIMED,
    BULLET_FAN5_WIDE_AIMED,
    BULLET_RANDOM_SINGLE,
    BULLET_RANDOM,
    BULLET_RANDOM_SPEED,
    BULLET_RANDOM_AIMED,
    BULLET_RING4 = 32,
    BULLET_RING2,
    BULLET_MIRROR,
    BULLET_RING8,
    BULLET_RING16,
    BULLET_RING32,
    BULLET_RING,
    BULLET_RING2_AIMED,
    BULLET_RING4_AIMED,
    BULLET_RING8_AIMED,
    BULLET_RING16_AIMED,
    BULLET_RING32_AIMED,
    BULLET_RING_AIMED,
} BULLET_PATTERN;

typedef enum {
    BULLET_IMAGE_STANDARD,
    BULLET_IMAGE_FALLING,
} BULLET_IMAGE;

typedef struct {
    const PI_IMAGE *normal[2];
    const PI_IMAGE *extra[2];
    const PI_IMAGE *frame;
} BULLET_IMAGES;

typedef struct {
    PLAYFIELD_FRAME frame;
    uint8_t base_speed;
    bool bombs[2];
    bool damage_all[2];
    // An active Gauge attack in a field blocks transfers into it.
    bool blocks_transfer[2];
    // Tests a pellet against the explosions and applies what they do;
    // a hit turns the pellet into a transfer. Combat_CheckPellet in play.
    bool (*check_pellet)(
        uint8_t player, MATH16_VECTOR center, const PLAYFIELD_FRAME *frame);
} BULLET_INPUT;

void BulletPool_Init(void);

// Frees slots and restarts trail allocation, retaining all payloads and
// spawn settings. Does not refill or reset the random ring.
void BulletPool_BeginRound(void);

// Resets only angle, count, animation, collision and trail settings.
// Run once before either player's attacks in each battle update.
void BulletPool_BeginUpdate(void);

void BulletPool_SetOrigin(uint8_t player, MATH16_VECTOR center);

// Supports attacks that change one retained field without firing.
void BulletPool_SetPlayer(uint8_t player);
void BulletPool_SetCenterX(int16_t x);
void BulletPool_SetCenterY(int16_t y);
void BulletPool_SetType(BULLET_TYPE type);
void BulletPool_SetPattern(BULLET_PATTERN pattern);
void BulletPool_SetSpeed(uint8_t speed);
void BulletPool_SetAngle(uint8_t angle);

// Turns the shared spawn angle after Add's retained group changes.
void BulletPool_AdvanceAngle(int8_t delta);

// Negates the retained angle after earlier additions have changed it.
void BulletPool_ReverseAngle(void);

// Adds to the retained speed with byte wrap, without firing.
void BulletPool_AdvanceSpeed(int8_t delta);
void BulletPool_SetCount(uint8_t count);

// Enables the retained vertical acceleration used by accelerating kinds.
void BulletPool_SetGravity(void);
void BulletPool_SetAnimated(bool animated);
void BulletPool_SetTrail(bool trail);
void BulletPool_SetImage(uint8_t source_player, BULLET_IMAGE image);

// Allocates first-free slots. source_player selects the standard picture,
// independently of the destination field. Adds base_speed as a byte,
// clamping to 16..128; restores only the template speed afterward.
// Random groups use count+1 bullets, N-rings count bullets. Transfer
// pellets ignore the group and use round_speed and both current shifts.
void BulletPool_Add(
    uint8_t source_player, uint8_t base_speed, uint8_t round_speed,
    const int16_t foreground_shift[2]);

// Runs ascending slots, including new allocations in later slots. Resolves
// explosion chains before allocating a transfer and freeing its pellet.
void BulletPool_Update(const BULLET_INPUT *input);

// Draws sprite bullets, then clouds, then pellets, without advancing state.
// The pictures are each character's shot sheet (16.PI), extra-attack
// sheet (EX.PI) and the enemy sheet (EN2.PI).
void BulletPool_Draw(
    const BULLET_IMAGES *images, const int16_t foreground_shift[2]);
