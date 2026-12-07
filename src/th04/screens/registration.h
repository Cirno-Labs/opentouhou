#pragma once

#include "th04/assets/loaders/fonts.h"
#include "th04/input.h"
#include "th04/session.h"
#include "th04/wait.h"

#include "core/vfs.h"
#include "pc98/zun/pi.h"

typedef struct {
    PI_IMAGE background;
    BFNT numerals;
    FONTS_TEXT slow_notice;
} REGISTRATION_ASSETS;

// Loads immutable MAINE registration resources without changing palette,
// RNG or saves. Leaves out empty and releases partial allocations on failure.
RESULT Registration_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    REGISTRATION_ASSETS *out);
void Registration_Free(REGISTRATION_ASSETS *assets, const ALLOCATOR *allocator);

// Borrows assets, MAINE Session, gaiji, clock and input until End. Requires
// active MAINE Audio/Saves owners. The parent owns the entry delay.
void Registration_Begin(
    const REGISTRATION_ASSETS *assets, const SESSION *session,
    const TEXT_GLYPH gaiji[256], WAIT_CLOCK *clock, INPUT_FRAME *input);

// Drains ready work through the next original wait or completion. Saves the
// partial name on Cancel and saves unranked entries before acknowledgement.
// Skips individual unowned numeral lookups after WORD scaling; preserves
// owned aliases and stored bytes. Retains preceding effects on failure and
// permits only End. The parent services resident audio time.
RESULT Registration_Update(const INPUT_SAMPLE *sample, bool *complete);
void Registration_End(void);
