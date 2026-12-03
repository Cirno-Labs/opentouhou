#pragma once

#include "th04/screens/registration.h"

void FakeRegistration_Reset(void);
void FakeRegistration_FailLoad(bool fail);
void FakeRegistration_FailUpdate(bool fail);
void FakeRegistration_Complete(void);
bool FakeRegistration_IsActive(void);
SESSION FakeRegistration_GetSession(void);
WAIT_CLOCK FakeRegistration_GetClock(void);
