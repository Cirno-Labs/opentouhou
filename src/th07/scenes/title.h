#pragma once

#include "th07/anm.h"
#include "th07/scene.h"
#include "th07/strings.h"

#include <stddef.h>
#include <stdint.h>

// Runs the title and its menus: the title menu, the replay menu, and the
// demo that starts after 900 calcs without input. The options and the
// selects are pushed over it. When Phantasm opens, the title
// first shows its splash for 900 calcs, which shoot, bomb or confirm cut
// short from the 120th.
//
// The original shows a loading screen when it comes back to the title.
// The port does not.

// Counts the demo replays, which the title plays in turn. Playback reads
// them from th07/replay's store, so the program keeps them there before
// the first tick.
#define TITLE_DEMO_COUNT 3

// Names where the title goes as the scene pushed over it pops: to the title
// menu, or out of the title.
typedef enum {
    TITLE_RETURN_MENU,
    TITLE_RETURN_LEAVE,
} TITLE_RETURN;

// Runs the title at calc priority 3 and draw priority 0. The title opens
// the replay menu after a replay, and the title menu otherwise, as in the
// original. The options and the select, pushed over it, run their calc at
// priority 2, before the title steps the sprites that they share.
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

// Returns the title's sprite at index.
ANM_VM *Title_GetSprite(int32_t index);

// Returns the cursor of the title menu, whose entry pushed the scene.
int32_t Title_GetCursor(void);

// Returns whether the title came back from a practice, which the select
// walks back through to its practice stage select.
bool Title_IsReturningFromPractice(void);

// Sends interrupt to every title sprite.
void Title_Interrupt(int16_t interrupt);

// Shows the sprite variant entries after vm's base sprite.
void Title_SetSprite(ANM_VM *vm, int32_t variant);

// Shows variant 1 of count title sprites from first, and variant 0 of the
// one at chosen.
void Title_Highlight(int32_t first, int32_t count, int32_t chosen);

// Moves cursor through count entries by the repeated up and down,
// wrapping, and returns -1 when it moved up, 1 when down, else 0.
int32_t Title_MoveCursor(int32_t *cursor, int32_t count);

// Renders count help texts into the help sprites.
void Title_RenderHelp(const STRING *texts, size_t count);

// Shows the help sprite at index, from its start.
void Title_ShowHelp(int32_t index);

// Hides the help sprite.
void Title_HideHelp(void);

// Steps the title's sprites, as its calc does after its state's.
void Title_Step(void);

// Sets where the title goes as the scene pushed over it pops: the title
// runs to from its next calc with its cursor on cursor, or for
// TITLE_RETURN_LEAVE leaves in this one.
void Title_Return(TITLE_RETURN to, int32_t cursor);
