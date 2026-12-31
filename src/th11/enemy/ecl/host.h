#pragma once

#include "th11/enemy/pool.h"

// Runs the enemy opcodes that the script VM leaves to its host, each group
// in its own file. The opcodes of modules that the host does not reach yet
// are fatal; unknown opcodes are skipped.

// Runs an enemy's opcodes and serves its variables (ecl/vars.h). Each enemy
// copies it and sets context to itself.
extern const ECL_HOST g_EclEnemyHost;

// Runs a spawn instruction of enemy, which starts another enemy.
ECL_STEP EnemyEcl_ExecuteSpawn(ENEMY *enemy, const ECL_INSTR *instr);

// Runs a move instruction of enemy on its abs or rel motion.
ECL_STEP EnemyEcl_ExecuteMove(ENEMY *enemy, const ECL_INSTR *instr);

// Runs a sprite instruction of enemy on one of its ANM slots.
ECL_STEP EnemyEcl_ExecuteAnm(ENEMY *enemy, const ECL_INSTR *instr);

// Runs an instruction that changes enemy itself, such as its life, flags
// or spell card.
ECL_STEP EnemyEcl_ExecuteSelf(ENEMY *enemy, const ECL_INSTR *instr);

// Runs a bullet instruction of enemy: sets up or fires one of its
// shooters, or clears the bullets and lasers around it.
ECL_STEP EnemyEcl_ExecuteShot(ENEMY *enemy, const ECL_INSTR *instr);

// Runs a laser instruction of enemy: spawns a laser from shooter 0, or
// changes or cancels the lasers of an id.
ECL_STEP EnemyEcl_ExecuteLaser(ENEMY *enemy, const ECL_INSTR *instr);

// Runs a world instruction of enemy: shakes, dialogue and stage-wide clears.
ECL_STEP EnemyEcl_ExecuteWorld(ENEMY *enemy, const ECL_INSTR *instr);

// Returns where enemy's shooter index fires from: its final.pos plus the
// shooter's offset, or its origin plus the offset while it has one.
VEC3 EnemyEcl_ShotPos(const ENEMY *enemy, int32_t index);
