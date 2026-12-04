#pragma once

#include "th04/gameplay.h"

void FakeGameplay_Reset(void);
void FakeGameplay_Request(GAMEPLAY_EVENT event);
void FakeGameplay_PrepareEnding(END_SEQUENCE sequence, int32_t rank);
void FakeGameplay_FailLoad(bool fail);
bool FakeGameplay_IsActive(void);
SESSION FakeGameplay_GetSession(void);
WAIT_CLOCK FakeGameplay_GetClock(void);
unsigned FakeGameplay_GetPauseResumes(void);
void FakeGameplay_CompletePause(bool quit);
unsigned FakeGameplay_GetDialogueResumes(void);
INPUT_FRAME FakeGameplay_GetDialogueInput(void);
unsigned FakeGameplay_GetGameOverResumes(void);
INPUT_FRAME FakeGameplay_GetGameOverInput(void);
