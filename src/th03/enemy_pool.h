#pragma once

// Runs the forty enemy slots and both players' formation cursors.
// Script updates use player centers from before the current tick's
// player movement.

#include "th03/assets/loaders/gameplay.h"

#include "pc98/zun/math16.h"
#include "pc98/zun/pi.h"

#define ENEMY_COUNT 40

typedef struct {
    MATH16_VECTOR center;
    MATH16_VECTOR velocity;
    uint16_t angle;
    uint16_t script_ip;
    uint16_t instruction_frame;
    int8_t angle_speed;
    uint8_t state;
    uint8_t age;
    uint8_t size;
    uint8_t hp;
    uint8_t player;
    uint8_t formation;
    uint8_t formation_index;
    uint8_t speed;
    uint8_t position_flags;
    uint8_t chain;
} ENEMY;

// The forty enemy slots, which only the EnemyPool_* verbs change.
typedef struct {
    ENEMY slots[ENEMY_COUNT];
} ENEMY_POOL;

extern const ENEMY_POOL *const g_EnemyPool;

// Selects the player's enemy target: the smallest active formation index
// in physical slot order. Returns the default point on a miss or clipped
// aim; a clipped aim keeps the selected index, a miss marks 255. A nonnull
// boss is the already transformed boss point; it bypasses enemy clipping
// and marks 254. CPU aiming and character targeting share the marker, and a
// dodge that does not select a target retains it.
MATH16_VECTOR EnemyPool_SelectTarget(uint8_t player, const MATH16_VECTOR *boss);

// Returns the current formation marker and clears it to zero.
uint8_t EnemyPool_TakeFormation(void);

// Validates scripts and clears state, the target marker too, for a new
// battle. Reads formations until the next Begin; on failure, keeps no
// pointer to them.
RESULT EnemyPool_Begin(const FORMATIONS *formations);

// Frees slots without clearing their payloads; rebuilds formation rings
// with direct RNG draws, excluding formation 1 first on retries.
void EnemyPool_BeginRound(bool retry);

// Spawns for empty playfields, left then right, unless intro_active.
void EnemyPool_UpdateFormations(uint8_t round_speed, bool intro_active);

// Runs movement scripts and recounts running enemies, including scripts
// awaiting SPAWN, and marks spawned enemies in the current collision
// maps. Advances existing explosions without running their scripts.
void EnemyPool_UpdateScripts(const MATH16_VECTOR player_centers[2]);

// Reports a spawned enemy below the top edge, which hits can reach.
bool EnemyPool_IsHittable(uint8_t index);

// Returns true when a hit kills: at zero health or for a one-hit attack.
// Otherwise spends one health step.
bool EnemyPool_Damage(uint8_t index, bool one_hit);

// Starts a killed enemy's explosion in the given chain.
void EnemyPool_Explode(uint8_t index, uint8_t chain);

// Spends one explosion use after a successful combat overlap.
void EnemyPool_AdvanceExplosion(uint8_t index);

// Draws spawned enemies and explosions from the selected 640x192 ENEMY picture,
// with each player's foreground displacement. Leaves simulation unchanged.
void EnemyPool_Draw(const PI_IMAGE *enemy, const int16_t foreground_shift[2]);
