#pragma once

// Runs the title menu that the games share: its pages, selection, idle
// frame and key gates. Scenes read g_Menu and decide what a row does.

#include "core/base/types.h"

typedef enum {
    MENU_PAGE_NONE,
    MENU_PAGE_MAIN,
    MENU_PAGE_OPTIONS,
    // A page another page opens, such as a music test.
    MENU_PAGE_SUB,
    MENU_PAGE_COUNT,
} MENU_PAGE;

typedef struct {
    // The page's first update since Menu_Begin has run.
    bool drawn;
    // Opens once all keys are released. A key that the page takes closes
    // it.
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

// Holds the result of one update. The row fields are -1 when unset.
typedef struct {
    // The selection before up or down moved it.
    int8_t moved_from;
    // With up and down pressed together, holds the row that up reached
    // before down moved back.
    int8_t turned_at;
    // The row that confirm chose, after up or down moved the selection.
    int8_t chosen;
    // 1 for right, -1 for left, 0 for neither, or MENU_ADJUST_BOTH.
    int8_t adjust;
    // Set on the first update of the page, which draws every row.
    bool redraw;
    bool cancel;
} MENU_EVENTS;

// What the menus of the games differ by.
typedef struct {
    // The game's GAME_KEY_* bits for each action.
    uint16_t up;
    uint16_t down;
    uint16_t left;
    uint16_t right;
    // Any of these chooses the selected row.
    uint16_t confirm;
    uint16_t cancel;
    // The page whose keys do not reset the idle frame, or MENU_PAGE_NONE.
    MENU_PAGE keep_idle;
    // Returns whether a confirm held into the first page after Menu_End
    // waits for its release. nullptr means never. The pages after it keep
    // the lock.
    bool (*lock_confirm)(void);
    // Takes directions as they are pressed, and confirm and cancel while
    // they are held, without suspend.
    bool edge_keys;
    MENU_PAGE edge_apart_page;
} MENU_STRATEGY;

// Sets the game's strategy, which lives until shutdown.
void Menu_SetStrategy(const MENU_STRATEGY *strategy);

// Shows page with count rows. The rows set in skip are jumped over.
// input_allowed opens the gate at once, so that a held key counts.
void Menu_Begin(
    MENU_PAGE page, int8_t count, int8_t selection, uint8_t skip,
    bool input_allowed);

// Runs the shown page for one frame of game keys. Up and down wrap around.
MENU_EVENTS Menu_Update(uint16_t keys);

// Freezes the page as it was before its keys. Updates do nothing until
// Menu_Resume.
void Menu_Suspend(void);

// Resumes the page. The next update reports only cancel, and the one after
// it redraws the page.
void Menu_Resume(void);

// Ends the shown page and clears its state.
void Menu_End(void);
