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
// run their script. m_Types in effect_pool.c lists the types that run;
// the others, 1, 2, 7, 10, 16 to 18 and 24 to 37, need the players,
// bullets and enemies, and are added with them.
typedef enum {
    // A spirit that SIDE_P1 sends (4 for SIDE_P2's), in SIDE_SHARED: it
    // flies from pos to the other play area's velocity along a curve that
    // two random turns bend, then lands there as an enemy
    // (EnemyPool_SpawnSpirit).
    EFFECT_SPIRIT = 3,
    // A ring whose script sets its width (scale_x), radius and y radius or
    // wave (pos_offset), angle (rotation.z), ellipse turn or wave start
    // (rotation.y), segments (int_vars[0]) and waves (int_vars[1]). 8, 13,
    // 14 and 15 are the same with other scripts.
    EFFECT_RING = 6,
    EFFECT_MOVE_OUT = 11, // starts 256 out at angle velocity.x; 12 too
    EFFECT_TYPE_COUNT = 38,
} EFFECT_TYPE;

typedef struct EFFECT {
    ANM_VM vm;
    SIDE_ID side; // the pool it runs in
    VEC3 pos; // play-area pixels; screen pixels in SIDE_SHARED
    VEC3 velocity; // as spawned; rings and EFFECT_MOVE_OUT start from it
    VEC3 origin; // the ring's center
    float radius; // the ring's radius
    float angle; // where the ring starts
    // A character's focus area: its arc, or how far across it reaches.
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
    // EFFECT_SPIRIT's flight: from start to end on screen, bent by the two
    // tangents, over frames; and what lands, set by its sender.
    struct {
        VEC3 start;
        VEC3 end;
        VEC3 tangent_start;
        VEC3 tangent_end;
        float frames;
        float acceleration; // added to the enemy's
        int16_t sub;
        int16_t level;
    } spirit;
    int32_t reserved_slot; // set by EffectPool_SpawnReserved
    TIMER timer;
    int8_t type;
    bool active;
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

// Sends a spirit of level from side from at pos on screen: draws where it
// lands in the other play area and starts its EFFECT_SPIRIT in SIDE_SHARED,
// which lands as subroutine sub. The caller sets its acceleration.
EFFECT *EffectPool_SendSpirit(
    SIDE_ID from, VEC3 pos, int16_t sub, int16_t level);
