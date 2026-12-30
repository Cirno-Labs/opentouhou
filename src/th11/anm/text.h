#pragma once

#include "th11/anm/vm.h"

#include "core/base/memory.h"
#include "core/base/result.h"
#include "core/base/string.h"

// Draws dynamic text into ANM sprite textures. Owns the text fonts and
// the layout tab stops used by translated text.

typedef enum {
    ANM_TEXT_LEFT,
    ANM_TEXT_RIGHT,
    ANM_TEXT_CENTER,
    ANM_TEXT_RIGHT_BY_WIDTH,
} ANM_TEXT_ALIGN;

typedef enum {
    ANM_TEXT_GOTHIC,
    ANM_TEXT_MINCHO,
    ANM_TEXT_SMALL_GOTHIC,
    ANM_TEXT_SMALL_MINCHO,
} ANM_TEXT_FONT;

// Opens the fixed text fonts outside ticks. family overrides Gothic.
// Without a font, logs a warning and leaves its text undrawn.
RESULT Anm_InitText(const char *family);
void Anm_ShutdownText(void);

// Clears layout tabs and consumes the workspace's 256 gameplay RNG words.
void Anm_ResetText(void);

// Draws text and sets visible. Left alignment uses x; right and center
// use the CP932 byte count. RIGHT_BY_WIDTH uses the measured glyph width.
// Colors are COLORREF values, with red in the low byte. Spaced outlined
// text advances spacing pixels per two CP932 bytes; plain text ignores it.
// A nullptr text draws empty text. Reports invalid VMs and rectangles.
RESULT Anm_RenderText(
    ANM_VM *vm, ANM_TEXT_ALIGN align, int32_t x, uint32_t color,
    uint32_t outline, ANM_TEXT_FONT font, int32_t spacing, const char *text);

// Formats with Str_Format, draws with Anm_RenderText, and frees the text.
#define Anm_RenderTextFmt(                                                     \
    vm, align, x, color, outline, font, spacing, format, ...)                  \
    __extension__({                                                            \
        char *const text_ = Str_Format(format __VA_OPT__(, ) __VA_ARGS__);     \
        const RESULT result_ = Anm_RenderText(                                 \
            vm, align, x, color, outline, font, spacing, text_);               \
        Mem_Free(text_);                                                       \
        result_;                                                               \
    })
