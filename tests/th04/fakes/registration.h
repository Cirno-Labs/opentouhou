#pragma once

#include "th04/scenes/registration.h"

void FakeRegistration_Reset(void);
void FakeRegistration_FailLoad(bool fail);
void FakeRegistration_FailUpdate(bool fail);
void FakeRegistration_Complete(void);
bool FakeRegistration_IsActive(void);
SESSION FakeRegistration_GetSession(void);
VSYNC_COUNTERS FakeRegistration_GetClock(void);
