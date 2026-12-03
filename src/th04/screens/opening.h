#pragma once

#include "th04/screens/logo.h"
#include "th04/screens/main_menu.h"
#include "th04/screens/setup.h"
#include "th04/screens/title.h"

typedef struct {
    SETUP_ASSETS setup;
    LOGO_ASSETS logo;
    TITLE_ASSETS title;
    MAIN_MENU_ASSETS menu;
    const TEXT_FONT *font;
    TEXT_GLYPH gaiji[256];
    BFNT score_numerals;
    BFNT score_labels;
} OPENING_ASSETS;

typedef enum {
    OPENING_NONE,
    OPENING_GAME,
    OPENING_EXTRA,
    OPENING_SCORES,
    OPENING_MUSIC,
    OPENING_DEMO,
} OPENING_ACTION;

typedef struct {
    OPENING_ACTION action;
    bool quit;
} OPENING_EVENTS;

// Loads OP assets into the caller's arena. Loads setup and logo only when
// the session requires them; keep these conditions fixed until Begin.
// Borrows font until End. Leaves out empty on failure; release the arena
// to discard partial allocations.
RESULT Opening_Load(
    VFS *files, const TEXT_FONT *font, const SESSION *session,
    const ALLOCATOR *allocator, OPENING_ASSETS *out);

// Starts OP's score process and text binding. Starts sound after setup.
// Borrows assets, session, clock and the shared input latch until End.
// Requires initialized application audio, scores, video and text RAM.
RESULT Opening_Begin(
    const OPENING_ASSETS *assets, SESSION *session, WAIT_CLOCK *clock,
    INPUT_FRAME *input);

// Drains ready work at the last serviced sound/VSync time. Samples only at
// original input requests. Suspends foreign calls before the menu suffix.
// Emits demo once without a suffix or Return; emits quit after its last wait.
// Requires End after failure. Loads no assets; score recreation may write
// the user score file through Saves.
RESULT Opening_Update(const INPUT_SAMPLE *sample, OPENING_EVENTS *out);

// Resumes GAME, EXTRA, SCORES or MUSIC on the next Update at the same time.
// Uses the shared latch left by that screen, without another reset/sample.
void Opening_Return(void);

// Ends owned processes and text bindings before the parent releases assets.
// Leaves session program changes to the parent.
void Opening_End(void);
