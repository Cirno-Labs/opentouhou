// Implements th07/ascii.h: records the popups and the summary interrupt in
// fake_Ascii and draws no text.
#include "th07/ascii.h"

#include "tests/th07/fakes/fake.h"

#include "core/base/utils.h"

ASCII_TEXT g_AsciiText;
FAKE_ASCII fake_Ascii;

RESULT Ascii_Register(void)
{
    return OK;
}

void Ascii_Remove(void)
{
}

void Ascii_Initialize(void)
{
    if (fake_Ascii.on_initialize != nullptr) {
        fake_Ascii.on_initialize();
    }
}

void Ascii_SetFrameRate(const float rate)
{
}

void Ascii_SetColor(const uint32_t color)
{
}

void Ascii_SetHighlight(const bool highlight)
{
}

void Ascii_AddString(const VEC3 pos, const char *const text)
{
}

void Ascii_AddFormat(const VEC3 pos, const char *const format, ...)
{
}

static void M_AddPopup(
    const VEC3 pos, const int32_t value, const uint32_t color,
    const bool second)
{
    const int32_t index = MIN(fake_Ascii.popup_count, FAKE_MAX_CALLS - 1);
    fake_Ascii.popups[index] = (FAKE_ASCII_POPUP) { pos, value, color, second };
    fake_Ascii.popup_count++;
}

void Ascii_AddPopup(const VEC3 pos, const int32_t value, const uint32_t color)
{
    M_AddPopup(pos, value, color, false);
}

void Ascii_AddPopup2(const VEC3 pos, const int32_t value, const uint32_t color)
{
    M_AddPopup(pos, value, color, true);
}

void Ascii_SetSummaryInterrupt(const int16_t interrupt)
{
    fake_Ascii.summary_interrupt = interrupt;
}
