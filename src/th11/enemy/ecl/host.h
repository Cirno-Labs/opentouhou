#pragma once

#include "th11/enemy/pool.h"

// Runs the enemy opcodes that the script VM leaves to its host, each group
// in its own file. The opcodes of bullets, lasers and other modules that
// the host does not reach yet are fatal; unknown opcodes are skipped.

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
