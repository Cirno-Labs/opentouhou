#pragma once

#include "th04/screens/selection.h"

void FakeSelection_Reset(void);
void FakeSelection_FailLoad(bool fail);
void FakeSelection_Complete(bool cancelled);
bool FakeSelection_IsActive(void);
SESSION FakeSelection_GetSession(void);
