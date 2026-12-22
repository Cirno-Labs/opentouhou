#pragma once

#include <stdint.h>

// Holds the choices of the run to be played, which the title's menus make,
// read through g_Session and changed only through the verbs below.

// Names the playable characters.
typedef enum : int32_t {
    CHARACTER_REIMU = 0,
    CHARACTER_MARISA = 1,
    CHARACTER_COUNT = 2,
} CHARACTER;

// Counts each character's shot types, A to C.
#define SHOT_TYPE_COUNT 3

// Names the difficulties, as run.difficulty holds them.
typedef enum : int32_t {
    DIFFICULTY_EASY = 0,
    DIFFICULTY_NORMAL = 1,
    DIFFICULTY_HARD = 2,
    DIFFICULTY_LUNATIC = 3,
    DIFFICULTY_EXTRA = 4,
    DIFFICULTY_COUNT = 5,
} DIFFICULTY;

typedef struct {
    struct {
        int32_t character; // a CHARACTER
        int32_t shot_type; // from 0 below SHOT_TYPE_COUNT
        int32_t difficulty; // a DIFFICULTY
        bool practice; // a stage practice
    } run;
} SESSION;

extern const SESSION *const g_Session;

// Clears the choices: Reimu A, Normal, no practice.
void Session_Reset(void);

void Session_SetCharacter(int32_t character);
void Session_SetShotType(int32_t shot_type);
void Session_SetDifficulty(int32_t difficulty);
void Session_SetPractice(bool practice);
