#pragma once

#include "th04/session.h"

typedef enum {
    FAKE_ENDING_NONE,
    FAKE_ENDING_CUTSCENE,
    FAKE_ENDING_STAFF,
    FAKE_ENDING_VERDICT,
    FAKE_ENDING_CONGRATULATIONS,
} FAKE_ENDING_SCREEN;

void FakeEnding_Reset(void);
FAKE_ENDING_SCREEN FakeEnding_GetScreen(void);
void FakeEnding_Complete(void);
void FakeEnding_FailLoad(FAKE_ENDING_SCREEN screen);
void FakeEnding_FailUpdate(bool fail);
SESSION FakeEnding_GetSession(void);
