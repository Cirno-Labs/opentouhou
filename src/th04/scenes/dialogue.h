#pragma once

#include "th04/assets/loaders/dialogue.h"
#include "th04/assets/loaders/fonts.h"
#include "th04/input.h"
#include "th04/scene.h"
#include "th04/session.h"
#include "th04/wait.h"

#include "core/vfs.h"

// Starts fresh MAIN dialogue state. Borrows assets, the resident clock and
// shared input latch until End. Requires active Gameplay and text services.
// Performs no input polling or asset I/O.
void Dialogue_Begin(
    const DIALOGUE_ASSETS *assets, WAIT_CLOCK *clock, INPUT_FRAME *input);

// Starts one dialogue call on the displayed page. Resumes the current script
// cursor when reused; replacing it discards that cursor. Retains text cursor,
// speaker, numeric default and Extra's byte exit counter across calls.
void Dialogue_Start(const DIALOGUE_SCRIPT *script);

// Drains ready work through the next original wait or completion. Uses the
// shared live numeric default and exact reset/sense pairs. Retains completion
// until Start or End. Failure retains preceding effects and permits only End.
// Resolves absolute CDG aliases within loaded portrait bindings. Reports
// aliases to unrelated Gameplay CDGs as unsupported.
RESULT Dialogue_Update(const INPUT_SAMPLE *sample, bool *complete);

// Drops borrows before Gameplay_End, then assets/font/arena release. Does
// not erase text or change session, audio processes, clock or shared input.
void Dialogue_End(void);

// Runs the session's stage dialogue, or its bad-ending dialogue when it is
// the top scene, then closes and resumes gameplay.
extern const SCENE_STRATEGY g_SceneDialogue;
