#pragma once

// The menu state that OP keeps from its start and shares with the options
// pushed over its main menu. Both scenes read the view and change it only
// through the verbs below.

#include "th01/input.h"

#include "core/base/types.h"

typedef struct {
    MENU_INPUT input;
    uint32_t random;
    uint32_t frame_rand;
    uint32_t track_starts;
    int32_t count1;
    int32_t track;
    int32_t selection;
    // The previous options page's item count, which entering a page senses.
    int32_t option_item_count;
    int32_t music_mode;
    bool entering;
    // The main menu takes input, under any options pushed over it.
    bool in_main;
    // Per page: the options, then the music test.
    bool left_locked[2];
    bool right_locked[2];
    bool confirm_locked;
} MENU;

extern const MENU *const g_Menu;

// Zeroes the menu as OP starts, with the given music mode.
void Menu_Reset(int32_t music_mode);

// Counts a VSync, or clears the count.
void Menu_CountVsync(void);
void Menu_ClearVsync(void);

// Advances the title random and returns the next value.
uint16_t Menu_NextRandom(void);

// Advances the random that seeds a run.
void Menu_AdvanceFrame(void);

// Opens the main menu: reseeds the title random from the frame random.
void Menu_EnterMain(void);

// Leaves the main menu for a run.
void Menu_LeaveMain(void);

// Enters a page with the given selection; its first sense redraws it.
void Menu_EnterPage(int32_t selection);

// Returns whether a page was just entered, and clears it.
bool Menu_TakeEntering(void);

// Settles a fresh options page of count items on its first choice; a
// music test page also drops the confirm keys that entered it.
void Menu_SettlePage(int32_t count, bool drop_confirm);

// Senses the menu keys and moves the selection from current over count
// items.
void Menu_Sense(
    const INPUT_SAMPLE *raw, MENU_INPUT_KIND kind, int32_t count,
    int32_t current);

// Return whether left or right was pressed since the last call for page,
// and lock the key while it is held.
bool Menu_PressLeft(int32_t page);
bool Menu_PressRight(int32_t page);

// Locks the music test's confirm to confirm and returns whether it was
// held before.
bool Menu_LatchConfirm(bool confirm);

void Menu_SetTrack(int32_t track);

// Counts a music test track start.
void Menu_CountTrackStart(void);

void Menu_SetMusicMode(int32_t music_mode);
