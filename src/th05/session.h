#pragma once

// Preserves the resident handoffs between OP, MAIN and MAINE: the
// options, the character and the stage.

#include "th05/settings.h"

// Raised once startup completes, before the first scene; data is the
// SESSION, which a subscriber may change.
#define PROGRAM_EVENT_START "program/start"

typedef enum {
    CHARACTER_REIMU,
    CHARACTER_MARISA,
    CHARACTER_MIMA,
    CHARACTER_YUUKA,
    CHARACTER_COUNT,
} CHARACTER;

typedef enum {
    STAGE_ONE,
    STAGE_TWO,
    STAGE_THREE,
    STAGE_FOUR,
    STAGE_FIVE,
    STAGE_SIX,
    STAGE_EXTRA,
} STAGE;

typedef struct {
    SETTINGS options;
    CHARACTER character;
    STAGE stage;
} SESSION;

// The session, which only the Session_* verbs change.
extern const SESSION *const g_Session;

// Starts an empty session with the current settings.
void Session_Init(void);

// Raises PROGRAM_EVENT_START with the session.
void Session_Announce(void);
