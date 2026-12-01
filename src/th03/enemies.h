#pragma once

// Owns the forty enemy slots and both players' formation cursors.
// Script updates use player centers from before the current tick's
// player movement.

#include "th03/assets/scripts.h"
#include "th03/random.h"

#include "pc98/zun/math16.h"
#include "pc98/zun/pi.h"

typedef struct {
    MATH16_VECTOR center;
    uint8_t state;
    uint8_t age;
    uint8_t size;
    uint8_t player;
    uint8_t chain;
} ENEMY_SLOT;

typedef struct {
    MATH16_VECTOR center;
    uint8_t formation_index;
} ENEMY_TARGET;

// Selects the smallest active formation index in physical slot order.
// Returns the default point on a miss or clipped aim; a clipped aim keeps
// the selected index. A miss has index 255.
ENEMY_TARGET Enemies_FindTarget(uint8_t player);

// Validates scripts and clears state for a new MAIN lifetime. Borrows
// immutable formations until the next Begin; failure clears the binding.
RESULT Enemies_Begin(const FORMATIONS *formations);

// Frees slots without clearing their payloads; rebuilds formation rings
// with direct RNG draws, excluding formation 1 first on retries.
void Enemies_BeginRound(RANDOM *random, bool retry);

// Spawns for empty playfields, left then right, unless intro_active.
void Enemies_UpdateFormations(uint8_t round_speed, bool intro_active);

// Runs movement scripts and recounts running enemies, including scripts
// awaiting SPAWN, and stamps spawned enemies into the current collision
// maps. Advances existing explosions without running their scripts.
void Enemies_UpdateScripts(const MATH16_VECTOR player_centers[2]);

// Reports a spawned enemy below the top edge, which hits can reach.
bool Enemies_IsHittable(uint8_t index);

// Returns true when a hit kills: at zero health or for a one-hit attack.
// Otherwise spends one health step.
bool Enemies_Damage(uint8_t index, bool one_hit);

// Starts a killed enemy's explosion in the given chain.
void Enemies_Explode(uint8_t index, uint8_t chain);

// Returns one of the forty enemy slot records for combat.
ENEMY_SLOT Enemies_GetSlot(uint8_t index);

// Spends one explosion use after a successful combat overlap.
void Enemies_AdvanceExplosion(uint8_t index);

// Draws spawned enemies and explosions from the selected 640x192 ENEMY picture,
// with each player's foreground displacement. Leaves simulation unchanged.
void Enemies_Draw(const PI_IMAGE *enemy, const int16_t foreground_shift[2]);
