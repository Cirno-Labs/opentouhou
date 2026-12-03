// Implements th07/ascii.h: shows fake_Ascii.state as g_AsciiText, records
// the popups and the summary interrupt in fake_Ascii and draws no text.
#include "th07/ascii.h"

#include "tests/th07/fakes/fake.h"

#include "core/base/utils.h"

FAKE_ASCII fake_Ascii;
const ASCII_TEXT *const g_AsciiText = &fake_Ascii.state;

RESULT Ascii_Register(void)
{
    return OK;
}

void Ascii_Remove(void)
{
}

void Ascii_Reset(void)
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

void Ascii_SetScale(const float x, const float y)
{
    fake_Ascii.state.scale_x = x;
    fake_Ascii.state.scale_y = y;
}

void Ascii_SetGlyphWidth(const int32_t width)
{
    fake_Ascii.state.glyph_width = width;
}

void Ascii_SetInArena(const bool in_arena)
{
    fake_Ascii.state.in_arena = in_arena;
}

void Ascii_HideFrameRate(const bool hide)
{
    fake_Ascii.state.hide_frame_rate = hide;
}

void Ascii_MoveBossMarker(const int32_t index, const VEC3 pos)
{
    fake_Ascii.state.boss_markers[index].pos = pos;
}

void Ascii_ColorBossMarker(const int32_t index, const bool blue)
{
    fake_Ascii.state.boss_marker_blue[index] = blue;
}

void Ascii_InterruptBossMarker(const int32_t index, const int16_t interrupt)
{
    fake_Ascii.state.boss_markers[index].pending_interrupt = interrupt;
}
