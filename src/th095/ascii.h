#pragma once

#include "core/base/result.h"

#include <stdint.h>

// Owns the ascii manager's calc at priority 1, which counts the frames.

typedef struct {
    // Counts the calcs since boot; menus blink by it.
    uint32_t update_count;
} ASCII_TEXT;

extern const ASCII_TEXT *const g_AsciiText;

// Adds the calc element.
RESULT Ascii_Register(void);

// Sets update_count to 0.
void Ascii_ResetUpdateCount(void);
