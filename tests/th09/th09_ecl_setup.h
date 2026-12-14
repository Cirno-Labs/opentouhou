#pragma once

#include "tests/th09/th09_ecl_builder.h"
#include "th09/enemy.h"

#include <stdint.h>

// Sets up the ECL tests: enemy.ecl and each character's file from two
// builders, both sides' players as Reimu, their effect, bullet and enemy
// pools, and enemies of SIDE_P1 that run those files.

#define ECL_SETUP_ALL 0xff
// Is the first enemy and turn script, which shows a sprite for 1000
// frames.
#define ECL_SETUP_SCRIPTS 16

// Appends an instruction for every difficulty to builder b, with the
// argument words that follow mask.
#define ECL_INSTR(b_, sub_, time_, opcode_, mask_, ...)                        \
    EclBuilder_Instr(                                                          \
        b_, sub_, time_, opcode_, ECL_SETUP_ALL, mask_,                        \
        (const uint32_t[]) { __VA_ARGS__ },                                    \
        (int32_t)(sizeof((const uint32_t[]) { __VA_ARGS__ }) / 4))
#define ECL_NOARGS(b_, sub_, time_, opcode_)                                   \
    EclBuilder_Instr(b_, sub_, time_, opcode_, ECL_SETUP_ALL, 0, nullptr, 0)
#define ECL_F(x_) EclBuilder_Float(x_)

// Hold enemy.ecl and each character's plXX.ecl.
extern ECL_BUILDER g_EclSetupEnemy;
extern ECL_BUILDER g_EclSetupCharacter;

// Prepares the test's folder and the sprites, with both builders empty.
void EclSetup_Prepare(const char *case_name);

// Writes both builders' files, and opens the folder again.
void EclSetup_WriteFiles(void);

// Writes g_EclSetupCharacter as the file of character alone.
void EclSetup_WriteCharacter(int32_t character);

// Writes the files, then registers both players and all the pools, which
// load them.
void EclSetup_Register(void);

// Spawns an enemy of SIDE_P1 at pos on subroutine sub of file, and runs
// its first frame.
ENEMY *EclSetup_Spawn(ECL_FILE file, int32_t sub, VEC3 pos, bool mirrored);

// Runs count frames of enemy's scripts, which must go on.
void EclSetup_Frames(ENEMY *enemy, int32_t count);

// Removes what EclSetup_Register registered and frees the folder.
void EclSetup_Teardown(void);
