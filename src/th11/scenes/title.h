#pragma once

#include "th11/scene.h"

// Runs the title menu and its idle demos, owning the title ANM resources.
// Persistent entry and demo choices survive a soft game reset.

#define TITLE_EVENT_START "title/start"
#define TITLE_DEMO_COUNT 4

extern const SCENE_STRATEGY g_SceneTitle;

// Resets cold-start preferences and persistent title entry state.
void Title_Reset(void);

// Activates Title before its first calc after 180 loading draws.
void Title_Poll(void);

// Advances shared idle and music timers before the active menu page.
void Title_UpdateTimers(void);

// Returns nullptr for an index outside the compiled demo table.
const char *Title_GetDemoPath(int32_t index);

// Opens the replay browser on the next Title entry.
void Title_SetReplayReturn(void);
