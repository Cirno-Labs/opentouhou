#pragma once

#include "th11/anm.h"
#include "th11/frame_timer.h"

#include <stdint.h>

// Owns shared menu state and tracked title animations.
// Keeps persistent choices across Menu_Init and Menu_Shutdown.

// The ANM slots of title.anm and title_v.anm.
#define MENU_ANM_SLOT 24
#define MENU_V_ANM_SLOT 25

// Bounds the cursor's way back and its disabled entries.
#define MENU_CURSOR_DEPTH 16

typedef enum : int32_t {
    MENU_SCREEN_ENTER = 0,
    MENU_SCREEN_MAIN = 1,
    MENU_SCREEN_LEAVE = 2,
    MENU_SCREEN_OPTIONS = 3,
    MENU_SCREEN_KEY_CONFIG = 4,
    MENU_SCREEN_DIFFICULTY = 5,
    MENU_SCREEN_CHARACTER = 6,
    MENU_SCREEN_PARTNER = 7,
    MENU_SCREEN_PRACTICE_STAGE = 8,
    MENU_SCREEN_LAUNCH_STAGE = 9,
    MENU_SCREEN_SCORES = 10,
    MENU_SCREEN_REPLAYS = 11,
    MENU_SCREEN_LAUNCH_REPLAY = 12,
    MENU_SCREEN_MUSIC_ROOM = 13,
    MENU_SCREEN_NAME_ENTRY = 14,
    MENU_SCREEN_REPLAY_SAVE = 15,
} MENU_SCREEN;

typedef enum {
    MENU_CURSOR_PRIMARY,
    MENU_CURSOR_SECONDARY,
    MENU_CURSOR_TERTIARY,
    MENU_CURSOR_REPLAY,
    MENU_CURSOR_COUNT,
} MENU_CURSOR_KIND;

// Holds a cursor over count entries, the entries it skips and the
// selections and counts of the menus it came from.
typedef struct {
    int32_t selection;
    int32_t count;
    int32_t way_back_selection[MENU_CURSOR_DEPTH];
    int32_t way_back_count[MENU_CURSOR_DEPTH];
    int32_t depth;
    int32_t disabled[MENU_CURSOR_DEPTH];
    int32_t disabled_count;
    // Stops at the ends instead of wrapping to the other end.
    bool clamp;
} MENU_CURSOR;

typedef struct {
    MENU_SCREEN screen;
    int32_t phase;
    FRAME_TIMER timer; // counts the calcs of the phase
    MENU_CURSOR cursors[MENU_CURSOR_COUNT];
    // A screen ran in this calc, so the title's own update skips it.
    bool ran;
} MENU;

// Keeps title selections across transient menu resource lifetimes.
typedef struct {
    int32_t character;
    int32_t partner;
    int32_t difficulty;
    int32_t preferred_difficulty;
    int32_t saved_character;
    int32_t saved_partner;
    int32_t practice_stage;
    int32_t saved_difficulty;
    bool practice;
    int32_t practice_shortcut;
} MENU_CHOICES;

#define MENU_NAME_LENGTH 8
#define MENU_NAME_CELL_COUNT 91
#define MENU_NAME_SPACE 88
#define MENU_NAME_BACK 89
#define MENU_NAME_END 90

typedef struct {
    uint8_t name[MENU_NAME_LENGTH + 1];
    int32_t cursor;
} MENU_NAME;

extern const MENU_CHOICES *const g_MenuChoices;

// Clears cold-start choices, with current and preferred difficulty Normal.
void Menu_ResetChoices(void);

// Replaces all persistent choices with the supplied values.
void Menu_SetChoices(const MENU_CHOICES *choices);

extern const MENU *const g_Menu;

// Requires title.anm in MENU_ANM_SLOT; sizes the handle map from its scripts.
RESULT Menu_Init(void);

// Removes tracked sprites and releases the handle map; keeps both ANM files.
void Menu_Shutdown(void);

// Allows the next screen to run, at the start of a calc.
void Menu_BeginCalc(void);

// Shows screen from its first phase, with the timer at -1.
void Menu_SetScreen(MENU_SCREEN screen);

// Goes to phase of the screen, with the timer at -1.
void Menu_SetPhase(int32_t phase);

// Sets the current phase timer to a source milestone.
void Menu_SetTimer(int32_t frame);

// Steps the timer at the game speed and marks that a screen ran, at the
// end of each screen's calc.
void Menu_EndScreen(void);

// Starts title.anm's script on a new sprite in the title's layer and keeps
// it under that script.
void Menu_Spawn(int32_t script);

// Returns whether the sprite of script still runs.
bool Menu_IsShown(int32_t script);

// Sends interrupt to the sprite of script and its children.
void Menu_Interrupt(int32_t script, int16_t interrupt);

// Like Menu_Interrupt, and steps each at once.
void Menu_InterruptNow(int32_t script, int16_t interrupt);

// Ends the sprite of script with interrupt 1 and forgets it.
void Menu_Release(int32_t script);

// Returns the VM that runs title.anm's script child among the sprite of
// script and its children, or nullptr.
ANM_VM *Menu_FindChild(int32_t script, int32_t child);

// Sets the count of entries.
void Menu_SetCount(MENU_CURSOR_KIND cursor, int32_t count);

// Puts the cursor on entry, or on the last one past the count.
void Menu_Select(MENU_CURSOR_KIND cursor, int32_t entry);

// Makes the cursor skip entry until the next push or pop.
void Menu_Disable(MENU_CURSOR_KIND cursor, int32_t entry);

void Menu_SetClamp(MENU_CURSOR_KIND cursor, bool clamp);

// Moves the cursor by delta entries, past the disabled ones, wrapping or
// stopping at the ends.
void Menu_MoveCursorBy(MENU_CURSOR_KIND cursor, int32_t delta);

// Keeps the selection and count on the way back, and allows every entry.
void Menu_Push(MENU_CURSOR_KIND cursor);

// Takes the selection and count back from the way back, and allows every
// entry.
void Menu_Pop(MENU_CURSOR_KIND cursor);

// Changes an independently owned cursor with the same rules as Menu_*.
void MenuCursor_Select(MENU_CURSOR *cursor, int32_t entry);
void MenuCursor_Disable(MENU_CURSOR *cursor, int32_t entry);
void MenuCursor_MoveBy(MENU_CURSOR *cursor, int32_t delta);
void MenuCursor_Push(MENU_CURSOR *cursor);
void MenuCursor_Pop(MENU_CURSOR *cursor);

// Copies eight padded CP932 bytes and sets the keyboard to END when nonempty.
void MenuName_Set(MENU_NAME *name, MENU_CURSOR *keyboard, const uint8_t *value);

// Reads physical directional repeats without playing sounds.
bool MenuName_Move(MENU_CURSOR *keyboard);

// Types the selected character, or a space, and selects END at eight bytes.
void MenuName_Type(MENU_NAME *name, MENU_CURSOR *keyboard);

// Requires a nonempty name and replaces its last byte with a space.
void MenuName_Erase(MENU_NAME *name);

// Draws byte glyphs and the keyboard, preserving the caller's font and shadow.
void MenuName_Draw(
    const MENU_NAME *name, const MENU_CURSOR *keyboard, VEC3 name_pos,
    VEC3 grid_pos);
