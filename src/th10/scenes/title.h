#pragma once

#include "th10/scene.h"

// Runs the title: the opening, the title menu and the demo that starts
// after 900 calcs without input.

// Raised at the start of the calc in which the title first runs, before
// the calc chain; data is nullptr.
#define TITLE_EVENT_START "title/start"

// Counts the demo replays, which the title plays in turn.
#define TITLE_DEMO_COUNT 4

// Runs the title at calc priority 6. After 900 calcs without a button of
// BUTTONS_MASK_wake, it starts the next demo of ReplayFiles.
extern const SCENE_STRATEGY g_SceneTitle;

// Starts the first title, at the start of a calc, once the loading screen
// has drawn its 300 frames: removes sig.anm's sprite, frees the file and
// lets the title run. Does nothing before the title begins or after it
// starts.
void Title_Poll(void);

// Returns the path of demo replay index, from 0 below TITLE_DEMO_COUNT.
const char *Title_GetDemoPath(int32_t index);
