#pragma once

#include "th08/anm/vm.h"

#include "core/base/result.h"

// Draws text into ANM texture rows with the game's text font, as the
// original draws its GDI text.

// Opens the text font outside game ticks, as TextFont_Open
// (stg/text_font.h) opens it for family. Without a font, logs a warning
// and draws no text, and still updates shown, so headless play needs no
// font setup; reports failure only when font rasterization does not
// initialize.
RESULT Anm_InitText(const char *family);
void Anm_ShutdownText(void);

// Formats text into the rows of the VM's sprite and sets shown. Right and
// centered text use the CP932 byte count and font width for original text.
// Translated text uses half the measured width, rounded down, and the
// padding that translations were laid out for.
PRINTF_FORMAT(4, 5)
RESULT Anm_RenderText(
    ANM_VM *vm, uint32_t color, uint32_t shadow, const char *format, ...);
PRINTF_FORMAT(4, 5)
RESULT Anm_RenderTextRightAligned(
    ANM_VM *vm, uint32_t color, uint32_t shadow, const char *format, ...);
PRINTF_FORMAT(4, 5)
RESULT Anm_RenderTextCentered(
    ANM_VM *vm, uint32_t color, uint32_t shadow, const char *format, ...);
