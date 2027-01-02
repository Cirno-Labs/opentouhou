#pragma once

#include "th11/anm/vm.h"

#include "core/base/memory.h"
#include "core/base/result.h"
#include "core/base/string.h"

// Draws text into the textures of ANM sprites, in four fonts. Keeps the
// tab stops that translated text lays out by.

// Picks how Anm_RenderText places text against x.
typedef enum {
    ANM_TEXT_LEFT,
    ANM_TEXT_RIGHT,
    ANM_TEXT_CENTER,
    ANM_TEXT_RIGHT_BY_WIDTH,
} ANM_TEXT_ALIGN;

// Picks one of the text fonts.
typedef enum {
    ANM_TEXT_GOTHIC,
    ANM_TEXT_MINCHO,
    ANM_TEXT_SMALL_GOTHIC,
    ANM_TEXT_SMALL_MINCHO,
} ANM_TEXT_FONT;

// Opens the text fonts, outside ticks. family replaces every font, and
// the engine config can resize the small ones.
// For a font that does not open, logs a warning and leaves its text
// undrawn.
RESULT Anm_InitText(const char *family);

// Closes the text fonts.
void Anm_ShutdownText(void);

// Clears the tab stops and draws 256 numbers from the game's generator,
// which keeps replays in step.
void Anm_ResetText(void);

// Draws text into vm's sprite and makes vm visible. RIGHT and CENTER
// align text by its CP932 byte count, and RIGHT_BY_WIDTH by its drawn
// width, 4 pixels short of the right edge as translated spell card
// names end. color and outline are COLORREF values, red in the low byte.
// A nonzero spacing draws outlined text that advances spacing pixels per
// two CP932 bytes, unless vm's plain_text is set. Draws nullptr text as
// empty text. Reports failure for a VM without a sprite or a bad
// rectangle.
RESULT Anm_RenderText(
    ANM_VM *vm, ANM_TEXT_ALIGN align, int32_t x, uint32_t color,
    uint32_t outline, ANM_TEXT_FONT font, int32_t spacing, const char *text);

// Draws ruby in the small Gothic font, centred over base where the
// Gothic font lays base out after before, as the English translation
// places ruby. Draws a black outline. Reports failure as
// Anm_RenderText does.
RESULT Anm_RenderRuby(
    ANM_VM *vm, uint32_t color, const char *before, const char *base,
    const char *ruby);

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
