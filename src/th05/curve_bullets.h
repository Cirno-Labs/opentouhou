#pragma once

#include "core/base/result.h"
#include "core/vfs.h"
#include "pc98/zun/math16.h"

// Runs the seven curve bullets of the bosses that fire them: heads that
// slow down to a quarter pixel per frame, then speed up again, turning
// towards the player all the while, each trailed by its last 16
// positions. The template and the heads live in the boss's custom slots,
// which the boss also uses for other entities; the pool owns only the
// trails. Nothing but Update and End frees a trail, so trails that are
// still live when a boss falls carry over into the next stage.

#define CURVE_BULLET_COUNT 7
#define CURVE_BULLET_TRAIL_NODES 16
#define CURVE_BULLET_CELS 16

// A trail's stage. A head's state only reads as free or not.
typedef enum {
    CURVE_BULLET_FREE,
    CURVE_BULLET_DECELERATE,
    CURVE_BULLET_SPEED_UP,
} CURVE_BULLET_STATE;

// The 32 by 32 one-bit cels, one per sixteenth of a half turn.
typedef struct {
    uint8_t bytes[CURVE_BULLET_CELS][128];
} CURVE_BULLET_SPRITES;

// What bosses set before adding a curve bullet. Speed is in Q4.4 pixels
// per frame; only the low byte of color reaches the trail. Laid out as the
// original's 26-byte custom slot, so that other views of the boss's slots
// share its bytes; the unused ones are never written.
typedef struct {
    uint8_t unused_flag;
    uint8_t angle;
    MATH16_VECTOR origin;
    uint8_t unused_motion[12];
    uint16_t color;
    uint8_t unused_hit[4];
    uint8_t speed;
    uint8_t unused_end;
} CURVE_BULLET_TEMPLATE;

// A curve bullet's head. Add skips a slot whose state is not free and
// never resets its age; Update frees the state with its trail. Laid out as
// the original's 26-byte custom slot, like the template.
typedef struct {
    uint8_t state;
    uint8_t angle;
    MATH16_VECTOR position;
    MATH16_VECTOR previous;
    MATH16_VECTOR velocity;
    uint16_t age;
    uint16_t unused_value;
    int16_t sprite;
    uint8_t unused_hit[4];
    uint8_t speed;
    uint8_t unused_end;
} CURVE_BULLET_HEAD;

// The boss's custom slots that curve bullets use: slot 0 holds the
// template, slots 1..7 the heads.
typedef struct {
    CURVE_BULLET_TEMPLATE template;
    CURVE_BULLET_HEAD heads[CURVE_BULLET_COUNT];
} CURVE_BULLET_SLOTS;

// Reads the 2048 bytes of LS00.BB in the main namespace, allowing
// trailing data.
RESULT CurveBullets_Load(VFS *files, CURVE_BULLET_SPRITES *out);

// Starts MAIN's curve bullets with every trail free. Borrows the sprites
// until End.
void CurveBullets_Begin(const CURVE_BULLET_SPRITES *sprites);

// Stops the pool and frees every trail.
void CurveBullets_End(void);

// Starts a decelerating curve bullet from the template in the first slot
// whose head and trail are both free, with every trail node on the
// origin. Drops the request when no slot is free.
void CurveBullets_Add(CURVE_BULLET_SLOTS *slots);

// Moves the live curve bullets on the stage frame: shifts each trail by
// one node, frees the bullet once the trail's last node leaves the
// playfield by half a cel, moves the head, changes its speed by a
// sixteenth of a pixel, two on odd frames while speeding up, and turns
// it towards player. Sets player_hit when a trail node behind the
// first one comes within 6 pixels of player on both axes, or the moved
// head within 8, without checking invincibility. Speeds and the turn
// divisor wrap as bytes: a template speed of 0 decelerates on from 255,
// and a speed of 224 while speeding up divides by zero, which is fatal.
void CurveBullets_Update(
    CURVE_BULLET_SLOTS *slots, MATH16_VECTOR player, uint16_t frame,
    bool *player_hit);

// Draws every other trail node from the last, then the head, in the low
// four bits of the trail's color, unscrolled. Skips cels whose top-left
// corner lies outside X 0..415 or Y -16..383 on screen and wraps the
// others' negative tops into the 400 VRAM rows.
void CurveBullets_Draw(const CURVE_BULLET_SLOTS *slots);
