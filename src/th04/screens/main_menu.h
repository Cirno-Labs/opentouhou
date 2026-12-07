#pragma once

#include "th04/assets/loaders/fonts.h"
#include "th04/assets/loaders/sprites.h"
#include "th04/session.h"

#include "core/vfs.h"
#include "pc98/zun/pi.h"

typedef struct {
    SPRITE_BANK numerals;
    SPRITE_BANK labels;
    SPRITE_BANK cursors;
    SPRITE_BANK picture;
    FONTS_TEXT descriptions[26];
} MAIN_MENU_ASSETS;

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

// Loads the OP menu banks and compiled descriptions into the caller's OP
// arena. Includes SL for the music room. Leaves out empty on failure;
// the parent releases partial allocations.
RESULT MainMenu_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    MAIN_MENU_ASSETS *out);

// Borrows assets, the OP1 background and session until End.
// Keeps the active raw palette and DAC. Starts separate main/options gates.
void MainMenu_Begin(
    const MAIN_MENU_ASSETS *assets, const PI_IMAGE *background,
    SESSION *session, bool extra_unlocked);

// Processes one merged action mask in original order. Reports the page
// chosen before processing in main_iteration, even when changing pages.
// Requires Return before another Update after a foreign action, and End
// after failure. The parent synchronizes native settings from the session.
RESULT MainMenu_Update(uint16_t keys, MAIN_MENU_EVENTS *out);

// Resumes the suspended foreign call with its last action latch.
// Scores continues Cancel/release handling; other screens return early.
void MainMenu_Return(uint16_t returned_keys);
void MainMenu_End(void);
