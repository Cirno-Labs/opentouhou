#pragma once

#include "th08/anm/vm.h"

#include "core/base/memory.h"
#include "core/base/result.h"
#include "core/base/string.h"

// Draws text into ANM texture rows with the game's text font, as the
// original draws its GDI text.

// Says where text sits in its sprite. Right and centered text use the CP932
// byte count and font width for original text.
typedef enum {
    ANM_TEXT_LEFT,
    ANM_TEXT_RIGHT,
    ANM_TEXT_CENTER,
} ANM_TEXT_ALIGN;

// Opens the text font outside game ticks, as TextFont_Open
// (stg/text_font.h) opens it for family. Without a font, logs a warning
// and draws no text, and still updates shown, so headless play needs no
// font setup; reports failure only when font rasterization does not
// initialize.
RESULT Anm_InitText(const char *family);
void Anm_ShutdownText(void);

// Draws text into the rows of the VM's sprite as written and sets shown; a
// nullptr text draws empty text.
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
