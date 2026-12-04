#pragma once

#include "th06/anm.h"
#include "th06/scene.h"

#include <stdint.h>

// Names the replay that the demo plays from th06/replay's store.
#define TITLE_DEMO_PATH "data/demo/demo00.rpy"

// Names the tune of the title and its options.
#define TITLE_MUSIC "bgm/th06_01.mid"

// Names where the title goes as the scene pushed over it pops: to the title
// menu, to the title screen after a 36-frame fade, or out of the title.
typedef enum {
    TITLE_RETURN_MENU,
    TITLE_RETURN_CLOSE,
    TITLE_RETURN_LEAVE,
} TITLE_RETURN;

// Runs the title, its menus and the demo at calc priority 2 and draw
// priority 0. The options and the select, pushed over it, run their calc
// at priority 1, before the title steps the sprites that they share.
extern const SCENE_STRATEGY g_SceneTitle;

// Begins the title at its replay menu, as after a replay.
extern const SCENE_STRATEGY g_SceneTitleReplays;

// Returns whether the title waits for its key or for a choice at its title
// menu or replay list.
bool Title_IsIdle(void);

// Returns the title's sprite at index.
ANM_VM *Title_GetSprite(int32_t index);

// Returns the cursor of the title, where a pushed scene starts its own.
int32_t Title_GetCursor(void);

// Sends interrupt to every title sprite.
void Title_Interrupt(int16_t interrupt);

// Moves cursor through count entries by the repeated up and down,
// wrapping, and returns -1 when it moved up, 1 when down, else 0.
int32_t Title_MoveCursor(int32_t *cursor, int32_t count);

// Highlights vm, entry index, when it is at cursor, by sprite_offset and
// the alpha of selected_color, and else by the alpha of color.
void Title_HighlightEntry(
    ANM_VM *vm, int32_t index, int32_t cursor, uint32_t selected_color,
    uint32_t color, int32_t sprite_offset);

// Starts count scripts from first_script on the sprites from first_vm,
// hidden, and with colored in white at their origin.
void Title_StartScripts(
    int32_t first_vm, int32_t first_script, int32_t count, bool colored);

// Sets where the title goes as the scene pushed over it pops: the title
// runs to from its next calc with its cursor on cursor, or for
// TITLE_RETURN_LEAVE leaves in this one.
void Title_Return(TITLE_RETURN to, int32_t cursor);
