#pragma once

#include "th04/input.h"
#include "th04/scenes/dialogue.h"
#include "th04/session.h"

void FakeDialogue_Reset(void);
void FakeDialogue_FailLoad(bool fail);
void FakeDialogue_FailUpdate(bool fail);
void FakeDialogue_Complete(INPUT_FRAME input);
bool FakeDialogue_IsActive(void);
bool FakeDialogue_IsShowing(void);
unsigned FakeDialogue_GetStarts(void);
STAGE FakeDialogue_GetStage(void);
CHARACTER FakeDialogue_GetCharacter(void);
