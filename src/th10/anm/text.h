#pragma once

#include "th10/anm/vm.h"

#include "core/base/result.h"

// Draws text into the texture rectangle of an ANM VM's sprite with the
// game's text font, as the original draws its GDI text.

// Opens the text font outside game ticks, as TextFont_Open
// (stg/text_font.h) opens it for family. Without a font, logs a warning
// and draws no text, and still sets visible, so headless play needs no
// font setup; reports failure only when font rasterization does not
// initialize.
RESULT Anm_InitText(const char *family);
void Anm_ShutdownText(void);

// Formats text into the rectangle of the VM's sprite in one color, with a
// black shadow unless the VM's plain_text is set, and sets visible.
PRINTF_FORMAT(3, 4)
RESULT Anm_RenderText(ANM_VM *vm, uint32_t color, const char *format, ...);
PRINTF_FORMAT(3, 4)
RESULT Anm_RenderTextRightAligned(
    ANM_VM *vm, uint32_t color, const char *format, ...);
PRINTF_FORMAT(3, 4)
RESULT Anm_RenderTextCentered(
    ANM_VM *vm, uint32_t color, const char *format, ...);

// Right aligns text by the width it draws at instead, for text that is
// not of fixed-width CP932, such as a translated spell card name.
PRINTF_FORMAT(3, 4)
RESULT Anm_RenderTextRightAlignedByWidth(
    ANM_VM *vm, uint32_t color, const char *format, ...);
