#pragma once

// A shared call log and return-value table for the th01 fakes
// (fakes/<module>.c). A fake logs each call with Fake_Called and a test
// reads the count or order back with Fake_CallCount/Fake_CallAt. A fake
// whose return value a test wants to control checks Fake_GetReturn; the
// test sets it with Fake_Return before the call.

#include <stdint.h>

#define FAKE_MAX_CALLS 256

// Clears the call log and every return override. Every test that links a
// fake calls this at the start of its case.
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

// Fake_Return(HighScores_Tick, 1) sets the override a fake's HighScores_Tick
// reads back with Fake_GetReturn("HighScores_Tick", ...).
#define Fake_Return(func_, value_) Fake_SetReturn(#func_, (int64_t)(value_))
