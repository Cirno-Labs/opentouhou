#pragma once

// A shared call log and return-value table for the th03 screen fakes
// (fakes/<screen>.c), and the events each fake screen's update returns.
// A fake logs each call with Fake_Called; a test reads the log back with
// Fake_CallCount/Fake_CallAt and sets fake_Screens before a tick. The
// fake cutscene scripts carry their place as their count: 100 + character
// * 2 + part for dialogue, 30 + character for endings and 40 for the bonus.
// Cutscene_Begin and Ending_Begin put the count they get in script.

#include "th03/gameplay.h"
#include "th03/screens/cutscene.h"
#include "th03/screens/ending.h"
#include "th03/screens/game_over.h"
#include "th03/screens/music_room.h"
#include "th03/screens/opening.h"
#include "th03/screens/scores.h"
#include "th03/screens/selection.h"
#include "th03/screens/stage_intro.h"
#include "th03/screens/winner.h"

#include <stdint.h>

#define FAKE_MAX_CALLS 256

typedef struct {
    OPENING_EVENTS opening;
    SELECTION_EVENTS selection;
    SELECTION_KIND selection_kind;
    STAGE_INTRO_EVENTS stage_intro;
    GAMEPLAY_EVENTS gameplay;
    WINNER_EVENTS winner;
    SCORES_EVENTS scores;
    GAME_OVER_EVENTS game_over;
    CUTSCENE_EVENTS cutscene;
    ENDING_EVENTS ending;
    MUSIC_ROOM_EVENTS music_room;
    int32_t script;
} FAKE_SCREENS;

extern FAKE_SCREENS fake_Screens;

// Clears the call log, every return override and fake_Screens.
void Fake_Reset(void);

// Appends name to the call log.
void Fake_Called(const char *name);

// Returns how many times name was logged since the last reset.
int Fake_CallCount(const char *name);

// Returns the name logged at index i, in call order, or nullptr past the
// end.
const char *Fake_CallAt(int i);

// Returns how many calls are logged since the last reset.
int Fake_CallTotal(void);

void Fake_SetReturn(const char *name, int64_t value);
int64_t Fake_GetReturn(const char *name, int64_t default_value);

// Fake_Return(Gameplay_Begin, 1) sets the override that the fake
// Gameplay_Begin reads back with Fake_GetReturn("Gameplay_Begin", ...).
#define Fake_Return(func_, value_) Fake_SetReturn(#func_, (int64_t)(value_))
