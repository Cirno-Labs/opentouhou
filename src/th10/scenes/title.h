#pragma once

#include "th10/scene.h"

// Runs the title: the opening, the title menu and the demo that starts
// after 900 calcs without input. The menus that the title menu opens are
// pushed over it and share its state (th10/menu.h).

// Raised at the start of the calc in which the title first runs, before
// the calc chain; data is nullptr.
#define TITLE_EVENT_START "title/start"

// Counts the demo replays, which the title plays in turn.
#define TITLE_DEMO_COUNT 4

// Runs the title at calc priority 6. It loads title.anm and title_v.anm as
// it begins. The first title waits for Title_Poll; a later one runs from
// its second calc and opens the title menu, or the replay menu over it
// once a replay ended. After 900 calcs without a button of
// BUTTONS_MASK_wake at the opening or the title menu, it starts the next
// demo of ReplayFiles from its first stage, on its character, shot type
// and difficulty, and skips one that is missing or fails to load. The title
// after a demo restores the difficulty and reopens the opening or the title
// menu that it left.
extern const SCENE_STRATEGY g_SceneTitle;

// Starts the first title, at the start of a calc, once the loading screen
// has drawn its 300 frames: removes sig.anm's sprite, frees the file and
// lets the title run. Does nothing before the title begins or after it
// starts.
void Title_Poll(void);

// Returns the path of demo replay index, from 0 below TITLE_DEMO_COUNT.
const char *Title_GetDemoPath(int32_t index);
