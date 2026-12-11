#pragma once

#include <stdint.h>

// Runs the enemies: walks the timelines of the stage (ecl/file.h) to spawn
// them, runs their scripts, moves them, damages them and kills them.

#define ECL_TIMELINE_COUNT 16
#define ECL_THREAD_COUNT 4

// Selects one of the pattern functions that an enemy script calls once
// (opcode 136) or sets as the frame function of its state (opcode 137).
// Scripts pick them by number, so the numbers are fixed. Each function
// receives the instruction that selected it.
typedef enum {
    ECL_FUNC_NONE = -1,
    // Sets the alpha and radius of the ring of the ASCII layer from ints 0
    // and floats 0.
    ECL_FUNC_SET_RING = 0,
    ECL_FUNC_FLASH = 1,
    ECL_FUNC_BOUNCE_OFF_SIDES = 2,
    ECL_FUNC_START_TWIN_EFFECTS_A = 3,
    ECL_FUNC_BOUNCE_BULLETS = 4,
    ECL_FUNC_END_TWIN_EFFECTS = 5,
    ECL_FUNC_START_TWIN_EFFECTS_B = 6,
    ECL_FUNC_BOUNCE_BULLETS_3 = 7,
    ECL_FUNC_KEEP_FORMATION = 8,
    ECL_FUNC_BEAM_160 = 9,
    ECL_FUNC_FLASH_AND_SHAKE = 10,
    ECL_FUNC_BEAM_240 = 11,
    ECL_FUNC_TOGGLE_MARKED_BULLETS = 12,
    ECL_FUNC_TINT_STAGE_RED = 13,
    ECL_FUNC_CYCLE_MARKED_BULLETS = 14,
    ECL_FUNC_SHAKE = 15,
    ECL_FUNC_MARK_FOLLOWERS_NEAR_BULLETS = 16,
    ECL_FUNC_FLASH_LONG = 17,
    ECL_FUNC_SET_GAME_SPEED = 18, // to 1 / word 1
    ECL_FUNC_GET_PRACTICE_CARD = 19, // into ints 0
    ECL_FUNC_START_TWIN_EFFECTS_C = 20,
    ECL_FUNC_BOUNCE_BULLETS_2 = 21,
    ECL_FUNC_START_RESURRECTION = 22,
    ECL_FUNC_END_SPELL_CARD_NAME = 23,
    ECL_FUNC_GET_CAPTURES = 24, // into ints 0
    ECL_FUNC_BEAM_288 = 25,
    ECL_FUNC_SET_FROZEN = 26,
    ECL_FUNC_BULLETS_TO_ENEMIES = 27,
    ECL_FUNC_SLOW_DOWN = 28, // to 1 / word 1
    ECL_FUNC_END_SLOW_DOWN = 29,
    ECL_FUNC_SET_EFFECT_HOLD = 30,
    ECL_FUNC_DROP_BOMB_OR_LIFE = 31,
    ECL_FUNC_COUNT = 32,
} ECL_FUNC;
