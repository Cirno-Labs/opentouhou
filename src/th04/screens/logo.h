#pragma once

#include "th04/input.h"
#include "th04/wait.h"

#include "core/vfs.h"
#include "pc98/zun/bfnt.h"
#include "pc98/zun/pi.h"

typedef struct {
    PI_IMAGE picture;
    BFNT fireworks[4];
} LOGO_ASSETS;

// Loads ZUN00 and the four ordered firework banks into the caller's OP arena.
// Leaves out empty on failure; the parent releases partial arena allocations.
RESULT Logo_Load(VFS *files, const ALLOCATOR *allocator, LOGO_ASSETS *out);

// Borrows assets, the shared wait clock and input latch until End.
// Starts LOGO and waits for measure two, or clears Count1 with music off.
// Requires End after failure. The parent records completion in the session.
RESULT Logo_Begin(
    const LOGO_ASSETS *assets, WAIT_CLOCK *clock, INPUT_FRAME *input);

// Resumes original sampling points and inherited two-count waits.
// Uses the process RNG for fireworks. Returns true after completion.
bool Logo_Update(const INPUT_SAMPLE *sample);
void Logo_End(void);
