#pragma once

#include "th04/assets/loaders/fonts.h"
#include "th04/input.h"
#include "th04/session.h"
#include "th04/wait.h"

#include "core/vfs.h"

typedef struct CUTSCENE_DATA CUTSCENE_DATA;

typedef struct {
    const CUTSCENE_DATA *data;
} CUTSCENE_ASSETS;

// Preloads all eight ending scripts, picture bindings and glyphs. Keeps
// two-byte CP932 interpreter units and twelve-byte resource-name limits.
// Leaves out empty and releases partial allocations on failure.
RESULT Cutscene_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    CUTSCENE_ASSETS *out);
void Cutscene_Free(CUTSCENE_ASSETS *assets, const ALLOCATOR *allocator);

// Borrows assets, MAINE Session, gaiji, clock and input until End.
// Requires active MAINE audio and initialized graphics and palette.
void Cutscene_Begin(
    const CUTSCENE_ASSETS *assets, const SESSION *session,
    const TEXT_GLYPH gaiji[256], WAIT_CLOCK *clock, INPUT_FRAME *input);

// Drains ready work through the next original wait or completion. Keeps
// picture metadata after pixel release. Reports unowned effect, CGROM,
// pixel and enabled non-fade driver aliases only at their actual use.
// Failure retains preceding effects and permits only End.
RESULT Cutscene_Update(const INPUT_SAMPLE *sample, bool *complete);
void Cutscene_End(void);
