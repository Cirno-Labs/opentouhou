#pragma once

#include "th07/scene.h"

#include <stdint.h>

// Runs the title and its menus: the title menu, the difficulty, character,
// shot and practice stage selects, the replay menu, the options and the
// pad button configuration, and the demo that starts after 900 calcs
// without input. When Phantasm opens, the title first shows its splash for
// 900 calcs, which shoot, bomb or confirm cut short from the 120th.
//
// The pad button configuration edits the gamepad and joystick bindings of
// shell/game and leaves the keyboard's. Each row shows one pad button of
// its action as a number, and a press of a pad button gives it to the row
// at the cursor; every other row that had it takes the row's old button.
// The d-pad, the sticks and the hats only move the cursor. Leaving the
// screen asks shell/game for the changed bindings. The window row of the
// options shows and changes shell/game's window mode, which changes when
// the options close. The color depth row shows no choice and ignores
// changes (see th07/settings.h).
//
// The original shows a loading screen when it comes back to the title.
// The port does not.

// Counts the demo replays, which the title plays in turn. Playback reads
// them from th07/replay's store, so the program keeps them there before
// the first tick.
#define TITLE_DEMO_COUNT 3

// Runs the title at calc priority 3 and draw priority 0. The title opens
// the replay menu after a replay, and the title menu otherwise, as in the
// original.
//
// The replay menu asks for a scan of the replay directory
// (th07/saves.h) as it opens, which runs after that tick.
// The menu shows the files of the previous scan until then.
extern const SCENE_STRATEGY g_SceneTitle;

// Begins the title after a replay.
extern const SCENE_STRATEGY g_SceneTitleReplays;

// Returns whether the title rests at the title menu, ready for input, or
// at the replay menu.
bool Title_IsIdle(void);

// Returns whether the title shows the Phantasm splash, which the original
// runs inside the calc that adds the title.
bool Title_IsSplashing(void);

// Returns the path of demo replay index, from 0 below TITLE_DEMO_COUNT.
const char *Title_GetDemoPath(int32_t index);
