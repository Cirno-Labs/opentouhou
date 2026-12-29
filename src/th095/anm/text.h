#pragma once

#include "th095/anm/vm.h"

#include "core/base/memory.h"
#include "core/base/result.h"
#include "core/base/string.h"

// Draws text into the texture rows of an ANM VM's sprite with the game's
// text font.

// Says where text sits in its sprite. Right and centered text sit by their
// CP932 byte count, or by their drawn width while the engine config's
// text_layout.align_by_width is set.
typedef enum {
    ANM_TEXT_LEFT,
    ANM_TEXT_RIGHT,
    ANM_TEXT_CENTER,
} ANM_TEXT_ALIGN;

// Opens the text font outside game ticks, as TextFont_Open
// (stg/text_font.h) opens it for family. Without a font, logs a warning
// and draws no text, and still sets visible, so headless play needs no
// font setup; reports failure only when font rasterization does not
// initialize.
RESULT Anm_InitText(const char *family);
void Anm_ShutdownText(void);

// Draws text into the rows of the VM's sprite as written, in one color
// (0xBBGGRR) with a black shadow, and sets visible; a nullptr text draws
// empty text. Text 8 pixels wide or less is not drawn.
RESULT Anm_RenderText(
    ANM_VM *vm, ANM_TEXT_ALIGN align, uint32_t color, const char *text);

// Formats text with Str_Format, for text that the original passes as a
// format, and draws it as Anm_RenderText does. A macro, so that arguments
// after the format reach Str_Format.
#define Anm_RenderTextFmt(vm, align, color, format, ...)                       \
    __extension__({                                                            \
        char *const text_ = Str_Format(format __VA_OPT__(, ) __VA_ARGS__);     \
        const RESULT result_ = Anm_RenderText(vm, align, color, text_);        \
        Mem_Free(text_);                                                       \
        result_;                                                               \
    })
