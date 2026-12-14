#pragma once

#include "th09/anm.h"
#include "th09/side.h"

#include "core/base/result.h"
#include "core/math/vec.h"
#include "stg/timer.h"

#include <stdint.h>

// Runs short-lived effects drawn with ANM scripts, in three pools: one for
// each play area and one for the effects that cross both. Effects draw from
// the gameplay generator as they start, so they are part of the simulation.

// etama.anm's scripts and sprites, in slot ANM_SLOT_BULLET, are numbered
// from this. ascii.anm's sprites, from 0, end below it.
#define EFFECT_FIRST_SCRIPT 0x180
// The slots of each pool that spawning cycles through, and the reserved
// slots after them.
#define EFFECT_SIDE_COUNT 0x100
#define EFFECT_SIDE_RESERVED_COUNT 7
#define EFFECT_SHARED_COUNT 0x320
#define EFFECT_SHARED_RESERVED_COUNT 1
// The most segments a ring draws.
#define EFFECT_RING_SEGMENT_COUNT 0x80

// Selects what an effect shows and how it moves. Scripts pick types by
// number too, so the numbers are fixed. The types that are not named only
// run their script.
typedef enum {
    // Carries a bullet that the player of side from cleared along a curve
    // across the screen to its target, then fires it there on the other
    // side. The type is EFFECT_SEND_BULLET + from; SIDE_SHARED runs it.
    EFFECT_SEND_BULLET = 1,
    // Carries a spirit as EFFECT_SEND_BULLET carries a bullet, as type
    // EFFECT_SEND_SPIRIT + from.
    EFFECT_SEND_SPIRIT = 3,
    // A ring whose script sets its width (scale_x), radius and y radius or
    // wave (pos_offset), angle (rotation.z), ellipse turn or wave start
    // (rotation.y), segments (int_vars[0]) and waves (int_vars[1]). 8, 13,
    // 14 and 15 are the same with other scripts.
    EFFECT_RING = 6,
    EFFECT_PLAYER_AURA = 7, // follows its side's player
    EFFECT_MOVE_OUT = 11, // starts 256 out at angle velocity.x; 12 too
    // The focus areas of the characters follow their side's player, and
    // the players test what lies in them through radius, angle and spread.
    // A circle of radius, which grows to its size: 10, 18, 24, 25 and 33
    // each at its own pace, 25 raised 1.5 radii above the player.
    EFFECT_FOCUS_CIRCLE = 10,
    EFFECT_FOCUS_CONE = 16, // up the play area, its spread across growing
    // A sector of radius 160 and of spread up to pi / 2 about angle, which
    // turns to face away from the player's last move.
    EFFECT_FOCUS_SECTOR = 17,
    // Two arcs of radius beside the player, either side of angle, which
    // turns to face away from the player's last move. 28 is the same with
    // arcs half as wide, set further apart, and an angle of 0.
    EFFECT_FOCUS_TWIN_ARCS = 26,
    // A band down the play area, radius either side of the player; 36 is a
    // band across, and 37 both.
    EFFECT_FOCUS_BAND = 27,
    EFFECT_FOCUS_PETALS = 29, // a circle with six turning petals around it
    EFFECT_FOCUS_SECTOR_UP = 30, // EFFECT_FOCUS_SECTOR of radius 128, up
    // A pentagram of radius, its point at angle, which leans the way the
    // player moves across.
    EFFECT_FOCUS_PENTAGRAM = 31,
    // A circle that shrinks from 640 to nothing, drawn while it shrinks.
    EFFECT_FOCUS_FLASH = 32,
    // A red disc that opens to 64 over 50 frames, then fades in 30 frames
    // with four rings that shake out from it.
    EFFECT_IMPACT = 34,
    // Runs script 7 of its side's player sprites and fires the player's shot
    // table 2 on its frames.
    EFFECT_SHOT_SOURCE = 35,
    EFFECT_TYPE_COUNT = 38,
} EFFECT_TYPE;

// Says what a sent effect (EFFECT_SEND_BULLET, EFFECT_SEND_SPIRIT)
// delivers once its path ends, on the side other than from.
typedef struct {
    SIDE_ID from;
    int16_t sprite; // the bullet type, or the spirit's ECL subroutine
    int16_t color; // the bullet's color, or the spirit's
    // The bullet's speed, or what the spirit adds to its acceleration.
    float speed;
    int8_t sent_count; // the times the bullet crossed before
    float wait; // frames hidden before the path starts
} EFFECT_SEND;

typedef struct EFFECT {
    ANM_VM vm;
    SIDE_ID side; // the pool it runs in
    VEC3 pos; // play-area pixels; screen pixels in SIDE_SHARED
    VEC3 velocity; // as spawned; rings and EFFECT_MOVE_OUT start from it
    VEC3 origin; // the ring's center
    float radius; // the ring's or the focus area's radius
    float angle; // where the ring starts; where the focus area faces
    // A focus area's arc, or how far across it reaches.
    float spread;
    // A ring's shape: its width, its segments, its y radius (an ellipse)
    // or, with waves, how far its radius waves, the ellipse's turn or where
    // the wave starts, and its waves.
    struct {
        float width;
        int32_t segments;
        float radius_y;
        float turn;
        float waves;
    } ring;
    union {
        // A sent effect's Hermite curve across the screen, from start to
        // end with its two tangents, over frames frames, and its load.
        struct {
            VEC3 start;
            VEC3 end;
            VEC3 start_tangent;
            VEC3 end_tangent;
            float frames;
            EFFECT_SEND load;
        } send;
        // EFFECT_IMPACT's disc radius, whether it fades, and how far each
        // point of its four rings shakes.
        struct {
            float radius;
            bool fading;
            float shakes[4][0x20];
        } impact;
    };
    int32_t reserved_slot; // set by EffectPool_SpawnReserved
    TIMER timer;
    int8_t type;
    bool active;
    bool hidden; // still updates, but does not draw
} EFFECT;

// Adds the update element of side's pool at priority 0x13 + side, 0x15
// for SIDE_SHARED too as in the original, and its draw element at the
// same priority, or at 0x1e for SIDE_SHARED. Clears the pool. Adding
// loads etama.anm when it is not loaded yet.
RESULT EffectPool_Register(SIDE_ID side);

// Removes both elements of side's pool.
void EffectPool_Remove(SIDE_ID side);

// Clears every effect of side's pool, keeping where spawning goes next.
void EffectPool_Reset(SIDE_ID side);

// Starts count effects of type at pos in color in side's pool, in free
// slots from the one after the last used. Returns the last effect started,
// or a spare effect that never runs when not all could start.
EFFECT *EffectPool_Spawn(
    SIDE_ID side, EFFECT_TYPE type, VEC3 pos, int32_t count, uint32_t color);

// EffectPool_Spawn with a starting velocity.
EFFECT *EffectPool_SpawnMoving(
    SIDE_ID side, EFFECT_TYPE type, VEC3 pos, VEC3 velocity, int32_t count,
    uint32_t color);

// Starts an effect of type at pos in color in reserved slot slot of side's
// pool and returns it.
EFFECT *EffectPool_SpawnReserved(
    SIDE_ID side, EFFECT_TYPE type, VEC3 pos, int32_t slot, uint32_t color);

// Returns the effect in reserved slot slot of side's pool.
EFFECT *EffectPool_GetReserved(SIDE_ID side, int32_t slot);

// Starts an effect of type, EFFECT_SEND_BULLET or EFFECT_SEND_SPIRIT, of
// send->from in SIDE_SHARED: from pos on the screen to target in the play
// area of the other side. Returns it, or a spare effect that never runs
// when none could start.
EFFECT *EffectPool_Send(
    EFFECT_TYPE type, VEC3 pos, VEC3 target, const EFFECT_SEND *send);

// Sends a spirit of level from side from at pos on screen: draws where it
// lands in the other play area and starts its EFFECT_SEND_SPIRIT in
// SIDE_SHARED, which lands as subroutine sub. The caller sets its speed.
EFFECT *EffectPool_SendSpirit(
    SIDE_ID from, VEC3 pos, int16_t sub, int16_t level);
