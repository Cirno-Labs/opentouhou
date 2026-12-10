#pragma once

#include "th05/assets/loaders/font_assets.h"
#include "th05/assets/loaders/main_menu.h"
#include "th05/session.h"

#include "core/vfs.h"
#include "pc98/zun/menu.h"
#include "pc98/zun/pi.h"

typedef enum {
    MAIN_MENU_NONE,
    MAIN_MENU_GAME,
    MAIN_MENU_EXTRA,
    MAIN_MENU_SCORES,
    MAIN_MENU_MUSIC,
} MAIN_MENU_ACTION;

typedef struct {
    MAIN_MENU_ACTION action;
    bool quit;
    bool main_iteration;
} MAIN_MENU_EVENTS;

// The keys of the main and option pages, for Menu_SetStrategy.
extern const MENU_STRATEGY g_MainMenu;

// Borrows assets, the OP1 background and session until End.
// Keeps the active raw palette and DAC. Starts separate main/options gates.
// Unlike th04's, it draws from Y 250 in its own colors, offers three bombs,
// applies a sound effect mode at once and returns from the music room to
// its row.
void MainMenu_Begin(
    const MAIN_MENU_ASSETS *assets, const PI_IMAGE *background,
    bool extra_unlocked);

// Processes one merged action mask in original order. Reports the page
// chosen before processing in main_iteration, even when changing pages.
// Requires Return before another Update after a foreign action, and End
// after failure. The parent synchronizes native settings from the session.
RESULT MainMenu_Update(uint16_t keys, MAIN_MENU_EVENTS *out);

// Resumes the suspended foreign call with its last action latch.
// Scores continues Cancel/release handling; other screens return early.
void MainMenu_Return(uint16_t returned_keys);
void MainMenu_End(void);
