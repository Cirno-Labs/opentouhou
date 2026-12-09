#pragma once

#include "th04/scenes/select.h"
#include "th04/session.h"

void FakeSelect_Reset(void);
void FakeSelect_FailLoad(bool fail);
void FakeSelect_Complete(bool cancelled);
bool FakeSelect_IsActive(void);
SESSION FakeSelect_GetSession(void);
