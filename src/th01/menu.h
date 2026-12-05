#pragma once

// The title menu: the page that shows, the selection, the idle frame and
// the gate of each page. The title and the scenes pushed over it read the
// view and change the menu only through the functions below. What a row
// does is up to the scene that shows the page.

#include "core/base/types.h"

typedef enum {
    MENU_PAGE_NONE,
    MENU_PAGE_MAIN,
    MENU_PAGE_OPTIONS,
    // th01's music test.
    MENU_PAGE_MUSIC,
    // th03's choice of the versus mode.
    MENU_PAGE_VERSUS,
    MENU_PAGE_COUNT,
} MENU_PAGE;

typedef struct {
    // The page's first update since Menu_Begin has run.
    bool drawn;
    // The page takes keys. All keys released open the gate, and a key
    // that the page takes closes it.
    bool input_allowed;
} MENU_GATE;

typedef struct {
    MENU_PAGE page;
    // The page waits for Menu_Resume.
    bool suspended;
    int8_t selection;
    // Counts the updates since the last key that a page took.
    uint16_t idle_frame;
    MENU_GATE gates[MENU_PAGE_COUNT];
} MENU;

extern const MENU *const g_Menu;

// Gives adjust when left and right are pressed together. A page applies it
// as right, then left.
#define MENU_ADJUST_BOTH 2

// Reports what one update did. moved_from and chosen are -1 when the
// selection did not move or no row was chosen.
typedef struct {
    // The selection before up or down moved it.
    int8_t moved_from;
    // The row that confirm chose, after up or down moved the selection.
    int8_t chosen;
    // 1 for right, -1 for left, 0 for neither, or MENU_ADJUST_BOTH.
    int8_t adjust;
    // The page's first update: the page draws all of its rows.
    bool redraw;
    bool cancel;
} MENU_EVENTS;

// Shows page with count rows and selection on it. The cursor jumps over
// the rows whose bits skip sets. input_allowed opens the page's gate at
// once, so that a key held from before counts. th02's options keep the
// idle frame: neither their first update nor their keys clear it. th01's
// closed gate drops only the moves and the choice of the first update.
void Menu_Begin(
    MENU_PAGE page, int8_t count, int8_t selection, uint8_t skip,
    bool input_allowed);

// Runs the shown page for one frame of the game keys, GAME_KEY_* bits.
// The first update clears the idle frame and reports redraw. Up and down
// move the selection with wrap; a key that the page takes clears the idle
// frame. Each update ends by adding one to the idle frame. th01 takes up,
// down, left and right as they are pressed, and confirm and cancel while
// they are held; its gates stay open after the first update.
MENU_EVENTS Menu_Update(uint16_t keys);

// Suspends the shown page in the frame of its update, as if the update had
// stopped before it took the keys and counted the frame: the idle frame
// and the gate go back to their values from before that step. The page,
// the selection and the gates stay, and updates change nothing until
// Menu_Resume.
void Menu_Suspend(void);

// Resumes the suspended page. The next update carries on the suspended
// one: it takes the keys of the resume frame whatever the gate, reports
// cancel and counts the frame, but moves and chooses nothing. The update
// after it draws the page again with its gate closed.
void Menu_Resume(void);

// Ends the shown page and clears the selection, the idle frame and the
// gates.
void Menu_End(void);
