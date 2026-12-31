#pragma once

#include "tests/th11/th11_ecl_builder.h"
#include "th11/enemy/pool.h"

#include <stdint.h>

// Runs the enemy pool on a written stage for the enemy tests, with the
// real item, popup and spell card owners and a fake player.

// Checks that actual has the same bits as expected.
void EnemySetup_CheckFloat(float actual, float expected);

// Writes a stage whose main runs count instructions of initial, then
// registers the enemy pool on it with every owner that it reads.
void EnemySetup_BeginWith(const TH11_ECL_INSTR *initial, int32_t count);

// Begins with a main that only waits.
void EnemySetup_Begin(void);

// Begins on the original stage 1 and Reimu A's shot type.
void EnemySetup_BeginRetail(void);

// Removes what a begin registered.
void EnemySetup_End(void);

// Spawns an enemy with 100 life that runs main.
ENEMY *EnemySetup_Spawn(void);

// Spawns an enemy and makes it boss 0, which a spell card needs.
void EnemySetup_SpawnBoss(void);

// Enables the pool and runs frames updates.
void EnemySetup_Run(int32_t frames);

// Runs one instruction of opcode on enemy, with count args, through its
// host; the jump instructions target the sub "other".
ECL_STEP EnemySetup_Exec(
    ENEMY *enemy, int16_t opcode, ECL_ARG *args, int32_t count, uint16_t mask);

// Runs opcode on enemy with one integer argument.
void EnemySetup_Int(ENEMY *enemy, int16_t opcode, int32_t value);
