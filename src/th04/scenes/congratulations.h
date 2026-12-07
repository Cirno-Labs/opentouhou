#pragma once

#include "th04/assets/loaders/congratulations.h"
#include "th04/input.h"
#include "th04/session.h"
#include "th04/wait.h"

#include "core/vfs.h"

// Borrows assets, MAINE Session, clock and input until End. Preserves
// inherited text RAM and font state. The parent owns Extra's entry tone.
void Congratulations_Begin(
    const CONGRATULATIONS_ASSETS *assets, const SESSION *session,
    WAIT_CLOCK *clock, INPUT_FRAME *input);

// Drains the picture, fade and paired release/press wait. Returns sticky
// completion after the final blackout. Services no device clock.
bool Congratulations_Update(const INPUT_SAMPLE *sample);
void Congratulations_End(void);
