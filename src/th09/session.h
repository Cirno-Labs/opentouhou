#pragma once

#include "th09/side.h"

#include <stdint.h>

// Holds the match that the menus chose, which the session will play: the
// mode, the kind of match, the difficulty and each side's character and
// lives.

// Names the mode, as the original's g_GameManager.mode.
typedef enum : int32_t {
    SESSION_MODE_STORY,
    SESSION_MODE_EXTRA,
    SESSION_MODE_MATCH,
} SESSION_MODE;

// Names who plays each side of a match, as the match menu lists them.
typedef enum : int32_t {
    SESSION_MATCH_HUMAN_VS_HUMAN,
    SESSION_MATCH_HUMAN_VS_COM,
    SESSION_MATCH_COM_VS_HUMAN,
    SESSION_MATCH_COM_VS_COM,
    SESSION_MATCH_NETPLAY,
    SESSION_MATCH_COUNT,
} SESSION_MATCH;

typedef struct {
    struct {
        SESSION_MODE mode;
        SESSION_MATCH match;
        int32_t difficulty;
        // By side, P1 and P2: the character and the lives it starts with.
        int32_t characters[2];
        int32_t lives[2];
        // A confirmed start waits for the session to play it.
        bool started;
    } run;
} SESSION;

extern const SESSION *const g_Session;

// Empties the session: the story on Easy, Reimu against Marisa.
void Session_Reset(void);

void Session_SetMode(SESSION_MODE mode);
void Session_SetMatch(SESSION_MATCH match);
void Session_SetDifficulty(int32_t difficulty);
void Session_SetCharacter(SIDE_ID side, int32_t character);
void Session_SetLives(SIDE_ID side, int32_t lives);

// Marks the run chosen as started, or clears the mark.
void Session_SetStarted(bool started);
