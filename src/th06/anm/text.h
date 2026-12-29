#pragma once

#include "th06/anm/vm.h"

#include "core/base/memory.h"
#include "core/base/result.h"
#include "core/base/string.h"

// Draws text into ANM texture rows with the games' text font, as the
// original draws its GDI text.

// Says where text sits in its sprite. Right and centered CP932 text align
// on the original grid of h + 1 pixels per byte for font height h.
typedef enum {
    ANM_TEXT_LEFT,
    ANM_TEXT_RIGHT,
    ANM_TEXT_CENTER,
} ANM_TEXT_ALIGN;

// Opens the text font outside game ticks. Without a font, logs a warning
// and draws no text; fails only when font rasterization does not
// initialize.
RESULT Anm_InitText(const char *family);
void Anm_ShutdownText(void);

// Replaces a 16-pixel texture row with text in layout markup, as
// Text_RenderMarkup draws it, in COLORREF colors (red in the low byte).
// Disables the shadow for 0xffffffff. A font_height that is not positive
// means 15.
RESULT Anm_RenderTextToTextureIndex(
    int32_t texture, int32_t x, int32_t y, int32_t width, int32_t font_height,
    uint32_t color, uint32_t shadow, const char *text);

// Measures original CP932 text on the original byte grid, and translated
// text and markup by their drawn width. Gives 0 while text is uninitialized.
RESULT Anm_MeasureText(const char *text, int32_t font_height, float *width);

// Draws text into the row of the VM's sprite as written, as wide as the
// sprite, and sets shown; a nullptr text draws empty text.
RESULT Anm_RenderText(
    ANM_VM *vm, ANM_TEXT_ALIGN align, uint32_t color, uint32_t shadow,
    const char *text);

// Formats text with Str_Format, for text that the original passes as a
// format, and draws it as Anm_RenderText does. A macro, so that arguments
// after the format reach Str_Format.
#define Anm_RenderTextFmt(vm, align, color, shadow, format, ...)               \
    __extension__({                                                            \
        char *const text_ = Str_Format(format __VA_OPT__(, ) __VA_ARGS__);     \
        const RESULT result_ =                                                 \
            Anm_RenderText(vm, align, color, shadow, text_);                   \
        Mem_Free(text_);                                                       \
        result_;                                                               \
    })
