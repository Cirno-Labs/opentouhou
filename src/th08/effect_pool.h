#pragma once

#include "th08/anm.h"

#include "core/base/result.h"
#include "core/math/vec.h"
#include "stg/timer.h"

#include <stdint.h>

// Runs short-lived effects drawn with ANM scripts. Effects draw from the
// gameplay generator as they start, so they are part of the simulation; the
// stage includes this module and draws the petals, as the original does.

// etama.anm's scripts, which the bullet pool loads into slot 6, and the
// stage's effect sprites in slot 9 are numbered from these. etama.anm
// starts after ascii.anm's sprites, which reach 0x122.
#define EFFECT_FIRST_SCRIPT 0x180
#define EFFECT_STAGE_FIRST_SCRIPT 0x500
#define EFFECT_COUNT 0x200
#define EFFECT_IN_ORDER_COUNT 0x80
#define EFFECT_RESERVED_COUNT 0xd
// The most segments a ring draws.
#define EFFECT_RING_SEGMENT_COUNT 0x80

// Selects what an effect shows and how it moves. Enemy scripts pick types
// by number too, so the numbers are fixed. The types that are not named
// only run their script, but for rings 36 and 37, which this module does
// not run, and the bombs' rings (EFFECT_BOMB_RING), whose update the bomb
// sets.
typedef enum {
    EFFECT_EXPLOSION = 0,
    EFFECT_EXPLOSION_SPIN = 1,
    EFFECT_EXPLOSION_LARGE = 2,
    EFFECT_BOMB_SPARK = 3, // where a bomb hits an enemy
    EFFECT_PARTICLE = 4, // plus a color from 0 to 7; drifts to a stop
    EFFECT_SHOCKWAVE = 12,
    EFFECT_ORBIT = 13, // circles its owner; 14 and 15 are the same
    EFFECT_CHARGE = 17, // converges over 60 frames
    EFFECT_CHARGE_LONG = 18, // converges over 240 frames
    EFFECT_PETAL = 19, // falls around the stage camera
    EFFECT_SPARK = 20,
    EFFECT_BURST = 21, // bursts out at angle velocity.x; 26 is the same
    EFFECT_PLAYER_AURA = 22, // follows the player while its script runs
    EFFECT_SPELL_CIRCLE = 25,
    EFFECT_CHARGE_ALT = 27, // EFFECT_CHARGE with another script
    // A ring of radius velocity.y, velocity.z wide, from angle velocity.x,
    // whose script sets its width (scale_x) and radius (pos.x).
    EFFECT_RING = 35,
    // Rings that the bombs start, whose update the bomb sets: 41 to 46 and
    // 48, each with its own script.
    EFFECT_BOMB_RING = 41,
    // A ring whose script sets its width, radius and y radius or wave
    // (pos.y), angle (rotation.z), ellipse turn or wave start (rotation.y),
    // segments (int_vars[0]) and waves (int_vars[1]).
    EFFECT_RING_FULL = 40,
    EFFECT_RING_TIMED = 50, // 32 segments, width, radii; ends at frame 120
    // Falls as a petal in the stage's color scale, drawn drifting away from
    // the player.
    EFFECT_BOSS_PETAL = 51,
    EFFECT_RING_FADE = 53, // width, radii, angle; ends once transparent
    EFFECT_RING_FULL_NEAR = 56, // EFFECT_RING_FULL drawn with the bullets
    EFFECT_MOVE_OUT = 60, // starts 256 out at angle velocity.x; 61 too
    EFFECT_STAGE_SPARKLE = 62, // where the stage records its sparkles
    EFFECT_BOSS_PETAL_HIGH = 63, // scattered twice as high, rising
    // EFFECT_RING_FULL centered on its sprite, its radius from
    // float_vars[1]. The stage draws it instead of the effects' lists.
    EFFECT_RING_AT_SPRITE = 64,
} EFFECT_TYPE;

typedef struct EFFECT {
    ANM_VM vm;
    VEC3 pos;
    VEC3 velocity; // as spawned; petals, bursts and rings start from it
    VEC3 step; // added to pos, or to true_pos for petals, each frame
    VEC3 acceleration; // added to step each frame
    VEC3 true_pos; // a petal's position in the stage
    VEC3 origin; // the orbit's center; where a converging effect ends
    VEC3 axis; // the orbit's axis; a converging effect's direction
    VEC4 rotation; // the orbit's quaternion
    float radius; // the orbit's or the ring's radius
    float angle; // the orbit's angle; where the ring starts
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
    TIMER timer;
    int8_t type;
    bool active;
    bool fade_out; // set by the owner to fade an orbit out over 16 frames
    int8_t fade_frames;
    // 0 draws in the play area, 2 projected through the current camera; 1,
    // 3 and 4 with the petals: 1 projected, 3 in 3D, 4 in the play area.
    int8_t draw_list;
    bool near; // draws with the bullets, from draw list 0
    // Keeps it updating through the deathbomb freeze, which holds the rest.
    bool always_updates;
    // Runs in place of the update of the type when set, until it returns
    // false. The bombs set it on their rings.
    bool (*update)(struct EFFECT *effect);
} EFFECT;

// Adds the update element (priority 13) and the draw element (priority
// 12). Adding loads the stage's effect sprites into slot 9, those of the
// Last Spell in its practice, and sets the stage's spell backgrounds.
RESULT EffectPool_Register(void);

// Removes both elements and releases the stage's effect sprites.
void EffectPool_Remove(void);

// Starts count effects of type at pos in color, in free slots from the
// one after the last used, with depth writes off. Returns the last effect
// started, or a spare effect that never runs when no slot was free.
EFFECT *EffectPool_Spawn(
    EFFECT_TYPE type, VEC3 pos, int32_t count, uint32_t color);

// EffectPool_Spawn with a starting velocity, keeping the depth writes of the
// script.
EFFECT *EffectPool_SpawnMoving(
    EFFECT_TYPE type, VEC3 pos, VEC3 velocity, int32_t count, uint32_t color);

// Starts count effects of type at pos in color in the first free slots of
// EFFECT_IN_ORDER_COUNT more, keeping the depth writes of the script and
// the ring shape and petal fields of the effect before. Returns as
// EffectPool_Spawn.
EFFECT *EffectPool_SpawnInOrder(
    EFFECT_TYPE type, VEC3 pos, int32_t count, uint32_t color);

// Starts an effect of type at pos in color in reserved slot slot, from 0
// to EFFECT_RESERVED_COUNT - 1, with depth writes off, and returns it.
EFFECT *EffectPool_SpawnReserved(
    EFFECT_TYPE type, VEC3 pos, int32_t slot, uint32_t color);

// EffectPool_SpawnReserved with a starting velocity.
EFFECT *EffectPool_SpawnReservedMoving(
    EFFECT_TYPE type, VEC3 pos, VEC3 velocity, int32_t slot, uint32_t color);

// Ends the effect in reserved slot slot.
void EffectPool_EndReserved(int32_t slot);

// Returns the effect in reserved slot slot, ended or not.
const EFFECT *EffectPool_GetReserved(int32_t slot);

// Moves the boss petals of EFFECT_BOSS_PETAL by offset.
void EffectPool_OffsetPetals(VEC3 offset);

// Draws the ring of a ring effect, as the stage draws its own.
void EffectPool_DrawRing(const EFFECT *effect);

// Draws the petals, as the stage's draw does after its layers. Effects
// quality 0 and 1 draw none.
void EffectPool_DrawPetals(void);

// Draws the effects that draw with the bullets, as the bullets' draw does.
void EffectPool_DrawNear(void);
