#include "th04/display/fade.h"

#include "core/base/assert.h"

#include <string.h>

static const int16_t m_Starts[] = { 0, 100, 200, 100 };
static const int16_t m_Targets[] = { 100, 0, 100, 200 };

void Fade_Begin(
    FADE *const fade, const PALETTE_FADE_KIND kind, const int16_t speed)
{
    ASSERT(kind >= PALETTE_FADE_FROM_BLACK && kind <= PALETTE_FADE_TO_WHITE);
    memset(fade, 0, sizeof(*fade));
    fade->tone = m_Starts[kind];
    Palette_SetToneQuiet(fade->tone);
    fade->speed = speed;
    fade->target = m_Targets[kind];
    fade->delta = fade->target > fade->tone ? 6 : -6;
    fade->active = true;
    Wait_Edge(&fade->wait);
}

bool Fade_Update(FADE *const fade)
{
    if (!fade->active) {
        return true;
    }
    if (!Wait_Ready(&fade->wait)) {
        return false;
    }
    if (!fade->shown) {
        Palette_Show();
        fade->shown = true;
        fade->remaining = fade->speed > 0 ? fade->speed : 0;
    } else {
        fade->remaining--;
    }
    while (fade->remaining == 0) {
        const int32_t tone = fade->tone + fade->delta;
        const bool done =
            fade->delta > 0 ? tone >= fade->target : tone <= fade->target;
        fade->tone = done ? fade->target : (int16_t)tone;
        Palette_SetTone(fade->tone);
        if (done) {
            fade->active = false;
            return true;
        }
        fade->remaining = fade->speed > 0 ? fade->speed : 0;
    }
    Wait_Edge(&fade->wait);
    return false;
}
