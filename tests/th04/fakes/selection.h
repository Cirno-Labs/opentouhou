#pragma once

#include "th04/scenes/selection.h"
#include "th04/session.h"

void FakeSelection_Reset(void);
void FakeSelection_FailLoad(bool fail);
void FakeSelection_Complete(bool cancelled);
bool FakeSelection_IsActive(void);
SESSION FakeSelection_GetSession(void);
