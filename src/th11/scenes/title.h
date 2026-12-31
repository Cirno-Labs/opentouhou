#pragma once

#include "th11/scene.h"

// Runs the title: the title menu and the demo that starts after 1800
// calcs without input.

// Raised once the title first runs; data is nullptr.
#define TITLE_EVENT_START "title/start"

// Counts the demo replays, which the title plays in turn.
#define TITLE_DEMO_COUNT 4

// Runs the title menu. The entry it opens on and the next demo stay across
// a soft reset.
extern const SCENE_STRATEGY g_SceneTitle;

// Forgets the entry that the title opens on, the next demo and the menu
// choices.
void Title_Reset(void);

// Starts the first title once the loading screen has drawn 180 frames:
// frees the loading ANM file and raises TITLE_EVENT_START. Does nothing
// before the title begins or after it starts.
void Title_Poll(void);

// Counts the calcs without input and starts the title music. Runs before
// the menu page in each calc.
void Title_UpdateTimers(void);

// Returns the path of demo replay index, or nullptr outside 0 to
// TITLE_DEMO_COUNT - 1.
const char *Title_GetDemoPath(int32_t index);

// Makes the next title open on the replay menu.
void Title_SetReplayReturn(void);
