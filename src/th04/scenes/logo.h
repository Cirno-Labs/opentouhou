#pragma once

#include "th04/input.h"
#include "th04/wait.h"

#include "pc98/zun/logo2.h"

// Borrows assets until End.
// Starts LOGO and waits for measure two, or clears Count1 with music off.
// Requires End after failure. The parent records completion in the session.
RESULT Logo_Begin(const ZUN_LOGO2_ASSETS *assets);

// Resumes original sampling points and inherited two-count waits.
// Uses the process RNG for fireworks. Returns true after completion.
bool Logo_Update(const INPUT_SAMPLE *sample);
void Logo_End(void);
