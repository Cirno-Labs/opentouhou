#pragma once

#include "th04/gameplay.h"

typedef enum {
    GAMEPLAY_RUNNING,
    GAMEPLAY_PAUSE,
    GAMEPLAY_OUT_OF_LIVES,
    GAMEPLAY_DIALOGUE_BEFORE_BOSS,
    GAMEPLAY_DIALOGUE_AFTER_BOSS,
    GAMEPLAY_BAD_ENDING,
    GAMEPLAY_GAME_CLEAR,
    GAMEPLAY_ABORT_GAME,
    GAMEPLAY_DEMO_END,
} GAMEPLAY_EVENT;

typedef struct {
    GAMEPLAY_EVENT event;
    STAGE stage;
    RUN_STATISTICS statistics;
} GAMEPLAY_EVENTS;

void FakeGameplay_Reset(void);
void FakeGameplay_Request(GAMEPLAY_EVENT event);
void FakeGameplay_PrepareEnding(END_SEQUENCE sequence, int32_t rank);
void FakeGameplay_FailLoad(bool fail);
bool FakeGameplay_IsActive(void);
SESSION FakeGameplay_GetSession(void);
VSYNC_COUNTERS FakeGameplay_GetClock(void);
unsigned FakeGameplay_GetPauseResumes(void);
void FakeGameplay_CompletePause(bool quit);
unsigned FakeGameplay_GetDialogueResumes(void);
INPUT_FRAME FakeGameplay_GetDialogueInput(void);
unsigned FakeGameplay_GetGameOverResumes(void);
INPUT_FRAME FakeGameplay_GetGameOverInput(void);

extern GAMEPLAY fake_Gameplay;
