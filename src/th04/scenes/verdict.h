#pragma once

#include "th04/assets/loaders/fonts.h"
#include "th04/assets/loaders/verdict.h"
#include "th04/input.h"
#include "th04/session.h"
#include "th04/wait.h"

#include "core/vfs.h"

// Borrows assets, MAINE Session, gaiji, clock and input until End. Publishes
// completion frames and reseeds the bonus at their original drawing phases.
void Verdict_Begin(
    const VERDICT_ASSETS *assets, SESSION *session, const TEXT_GLYPH gaiji[256],
    WAIT_CLOCK *clock, INPUT_FRAME *input);

// Drains ready work through the next original wait. Retains raw score bytes,
// WORD/DWORD arithmetic and gaiji string termination. Returns completion,
// which remains set until End. Services no device clock.
bool Verdict_Update(const INPUT_SAMPLE *sample);
void Verdict_End(void);
