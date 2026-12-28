#pragma once

#include "th095/anm/vm.h"

#include "core/base/result.h"

// Draws text into the texture rows of an ANM VM's sprite with the game's
// text font.

// Opens the text font outside game ticks, as TextFont_Open
// (stg/text_font.h) opens it for family. Without a font, logs a warning
// and draws no text, and still sets visible, so headless play needs no
// font setup; reports failure only when font rasterization does not
// initialize.
RESULT Anm_InitText(const char *family);
void Anm_ShutdownText(void);

// Formats text into the rows of the VM's sprite in one color (0xBBGGRR),
// with a black shadow, and sets visible. Text 8 pixels wide or less is not
// drawn. Right and centered text place the text by its CP932 byte count, or
// by its drawn width while the engine config's text_layout.align_by_width is
// set.
PRINTF_FORMAT(3, 4)
RESULT Anm_RenderText(ANM_VM *vm, uint32_t color, const char *format, ...);
PRINTF_FORMAT(3, 4)
RESULT Anm_RenderTextRightAligned(
    ANM_VM *vm, uint32_t color, const char *format, ...);
PRINTF_FORMAT(3, 4)
RESULT Anm_RenderTextCentered(
    ANM_VM *vm, uint32_t color, const char *format, ...);
