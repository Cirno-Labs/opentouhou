#pragma once

#include "th07/anm/vm.h"

#include "core/base/result.h"

// Draws text into ANM texture rows with the game's text font, as the
// original draws its GDI text.

// Opens the text font outside game ticks. Without a font, logs a warning
// and draws no text; fails only when font rasterization does not
// initialize.
RESULT Anm_InitText(const char *family);
void Anm_ShutdownText(void);

// Formats text into the rows of the VM's sprite and sets shown. Right and
// centered text use the CP932 byte count and font width for original
// text.
PRINTF_FORMAT(4, 5)
RESULT Anm_RenderText(
    ANM_VM *vm, uint32_t color, uint32_t shadow, const char *format, ...);
PRINTF_FORMAT(4, 5)
RESULT Anm_RenderTextRightAligned(
    ANM_VM *vm, uint32_t color, uint32_t shadow, const char *format, ...);
PRINTF_FORMAT(4, 5)
RESULT Anm_RenderTextCentered(
    ANM_VM *vm, uint32_t color, uint32_t shadow, const char *format, ...);
