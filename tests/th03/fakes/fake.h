#pragma once

// A shared call log and return-value table for the th03 fakes
// (fakes/<module>.c), and what the fake cutscene returns. A fake logs
// each call with Fake_Called; a test reads the log back with
// Fake_CallCount/Fake_CallAt and sets fake_Screens before an update. The
// fake cutscene scripts carry their place as their count: 100 + character
// * 2 + part for dialogue, 30 + character for endings and 40 for the bonus.
// Cutscene_Begin puts the count it gets in script.

#include "th03/cutscene.h"

#include <stdint.h>

#define FAKE_MAX_CALLS 256

typedef struct {
    CUTSCENE_EVENTS cutscene;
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
