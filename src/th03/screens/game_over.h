#pragma once

// Clears both scores, offers remaining credits and shows Game Over on exit.
// A nonzero-credit choice restores lives and steps back the advanced stage.

#include "th03/assets/fonts.h"
#include "th03/assets/sprites.h"
#include "th03/input.h"
#include "th03/session.h"
#include "th03/wait.h"

#include "core/vfs.h"
#include "pc98/zun/pi.h"

typedef struct {
    PI_IMAGE continuing;
    PI_IMAGE over;
    SPRITE_BANK choices;
    TEXT_GLYPH digits[4];
} GAME_OVER_ASSETS;

typedef enum {
    GAME_OVER_WAIT,
    GAME_OVER_RESUME,
    GAME_OVER_EXIT,
} GAME_OVER_RESULT;

typedef struct {
    bool sensed;
    GAME_OVER_RESULT result;
} GAME_OVER_EVENTS;

// Loads continue choices, full-screen backgrounds and readable credit digits.
RESULT GameOver_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    GAME_OVER_ASSETS *out);

void GameOver_Begin(
    const GAME_OVER_ASSETS *assets, SESSION *session, WAIT_CLOCK *clock);
GAME_OVER_EVENTS GameOver_Update(const INPUT_FRAME *input);
