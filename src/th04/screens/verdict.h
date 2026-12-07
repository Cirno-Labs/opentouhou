#pragma once

#include "th04/assets/loaders/fonts.h"
#include "th04/input.h"
#include "th04/session.h"
#include "th04/wait.h"

#include "core/vfs.h"

typedef struct VERDICT_DATA VERDICT_DATA;

typedef struct {
    const VERDICT_DATA *data;
} VERDICT_ASSETS;

// Preloads the verdict picture, compiled labels and 26 fixed commentary
// records. Terminates each record at byte 28 before CP932 conversion.
// Leaves out empty and releases partial allocations on failure.
RESULT Verdict_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    VERDICT_ASSETS *out);
void Verdict_Free(VERDICT_ASSETS *assets, const ALLOCATOR *allocator);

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
