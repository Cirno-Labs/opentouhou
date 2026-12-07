#pragma once

#include "th04/assets/loaders/fonts.h"
#include "th04/assets/loaders/selection.h"
#include "th04/assets/loaders/sprites.h"
#include "th04/input.h"
#include "th04/scene.h"
#include "th04/session.h"
#include "th04/wait.h"

#include "core/vfs.h"
#include "pc98/zun/pi.h"

typedef struct {
    bool complete;
    bool cancelled;
    CHARACTER character;
    SHOT_TYPE shot;
} SELECTION_EVENTS;

// Borrows assets, SL portraits, session, clock and input until End. Copies
// clear flags. Requires Session_PrepareSelection and two 256 by 244 COLORS
// portraits. Derives Extra from the prepared stage.
// Starts with a closed input gate, matching enabled original sound effects.
// With effects off, the original uses an uninitialized stack byte; this
// deterministic replacement requires release before the first action.
void Selection_Begin(
    const SELECTION_ASSETS *assets, const SPRITE_BANK *portraits,
    SESSION *session, WAIT_CLOCK *clock, INPUT_FRAME *input,
    const uint8_t cleared[2][5]);

// Drains ready work through the next original wait or completion. Samples
// only at input requests and preserves the raw mask across page swaps.
// Publishes the loadout before the final fade without replacing OP.
SELECTION_EVENTS Selection_Update(const INPUT_SAMPLE *sample);
void Selection_End(void);

// Runs the selection over OP's menu with the session's clear flags on the
// shared input latch. Closes when cancelled and starts MAIN on a choice.
extern const SCENE_STRATEGY g_SceneSelection;
