#include "th02/ending/text.h"

#include "core/base/assert.h"

#include <string.h>

static ENDING_TEXT_EVENT M_Input(ENDING_TEXT *const text)
{
    text->phase =
        text->cursor < text->length ? ENDING_TEXT_REVEAL : ENDING_TEXT_HOLD;
    return (ENDING_TEXT_EVENT) { ENDING_TEXT_INPUT, 0 };
}

static ENDING_TEXT_EVENT M_Finish(ENDING_TEXT *const text)
{
    if (text->fast_forward) {
        EndingText_Clear();
    }
    text->phase = ENDING_TEXT_FINISHED;
    return (ENDING_TEXT_EVENT) { ENDING_TEXT_DONE, 0 };
}

void EndingText_Clear(void)
{
    Draw_ChargerSetColor(0);
    uint8_t *const page = g_Video.pages[g_Video.drawing_page];
    for (size_t y = 332; y < 348; y++) {
        memset(page + y * VIDEO_WIDTH + 144, 0, 352);
    }
    Draw_ChargerOff();
}

void EndingText_Put(
    const DRAW_TEXT *const line, const uint16_t bytes, const int16_t left,
    const int16_t top, const uint16_t style)
{
    int32_t count = 0;
    while (count < line->count
           && line->cells.characters[count].source_end <= bytes) {
        count++;
    }
    if (count < line->count) {
        const uint16_t previous =
            count == 0 ? 0 : line->cells.characters[count - 1].source_end;
        ASSERT(bytes == previous);
    }
    Draw_Text(line->glyphs, count, left, top, style);
}

void EndingText_Begin(
    ENDING_TEXT *const text, const DRAW_TEXT *const line, const int16_t left,
    const int16_t top, const uint16_t length, const uint16_t frames_per_pair,
    const uint16_t style, const bool fast_forward)
{
    ASSERT(length <= 78 && length % 2 == 0);
    memset(text, 0, sizeof(*text));
    text->line = line;
    text->left = left;
    text->top = top;
    text->length = length;
    text->frames_per_pair = frames_per_pair;
    text->style = style;
    text->fast_forward = fast_forward;
    text->holds = 20;
}

ENDING_TEXT_EVENT EndingText_Step(
    ENDING_TEXT *const text, const TH02_INPUT *const sample)
{
    if (text->phase == ENDING_TEXT_FINISHED) {
        return (ENDING_TEXT_EVENT) { ENDING_TEXT_DONE, 0 };
    }
    if (text->phase == ENDING_TEXT_BEGIN
        || text->phase == ENDING_TEXT_REVEAL_WAIT) {
        return M_Input(text);
    }
    if (text->phase == ENDING_TEXT_HOLD_WAIT) {
        return text->holds == 0 ? M_Finish(text) : M_Input(text);
    }
    ASSERT(sample != nullptr);
    text->keys = GameInput_Sense(sample);
    const bool fast = text->fast_forward && text->keys != 0;
    if (text->phase == ENDING_TEXT_REVEAL) {
        const uint16_t cursor = text->cursor;
        text->cursor += 2;
        EndingText_Put(
            text->line, text->cursor, text->left, text->top, text->style);
        if (fast && (cursor & 3) == 0) {
            return M_Input(text);
        }
        text->phase = ENDING_TEXT_REVEAL_WAIT;
        return (ENDING_TEXT_EVENT) { ENDING_TEXT_DELAY,
                                     fast ? text->frames_per_pair / 3
                                          : text->frames_per_pair };
    }
    ASSERT(text->phase == ENDING_TEXT_HOLD && text->holds != 0);
    text->holds--;
    text->phase = ENDING_TEXT_HOLD_WAIT;
    return (ENDING_TEXT_EVENT) { ENDING_TEXT_DELAY, fast ? 0 : 2 };
}
