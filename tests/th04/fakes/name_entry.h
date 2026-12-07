#pragma once

#include "th04/scenes/name_entry.h"
#include "th04/session.h"
#include "th04/wait.h"

void FakeNameEntry_Reset(void);
void FakeNameEntry_FailLoad(bool fail);
void FakeNameEntry_FailUpdate(bool fail);
void FakeNameEntry_Complete(void);
bool FakeNameEntry_IsActive(void);
SESSION FakeNameEntry_GetSession(void);
VSYNC_COUNTERS FakeNameEntry_GetClock(void);
