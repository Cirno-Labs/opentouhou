#include "th04/transition.h"

#include "th04/display/text.h"

#include "core/base/assert.h"
#include "pc98/zun/math16.h"

#include <string.h>

static TRANSITION m_Transition;
static const TEXT_GLYPH m_Space = { .selector = ' ', .advance = 8 };
static const uint8_t m_DemoPlay[9] = {
    0xad, 0xae, 0xb6, 0xb8, 2, 0xb9, 0xb5, 0xaa, 0xc2,
};

const TRANSITION *const g_Transition = &m_Transition;

static void M_Fill(const uint16_t attribute)
{
    for (int16_t row = 1; row < 24; row++) {
        for (int16_t column = 4; column < 52; column++) {
            Text_PutGlyph(column, row, &m_Space, attribute);
        }
    }
}

static void M_Fade(void)
{
    const uint8_t time = m_Transition.overlay_time;
    if (time == 0 || time % 8 != 0) {
        return;
    }
    const uint8_t glyph = (uint8_t)(64 - time / 8);
    for (int16_t row = 1; row < 24; row++) {
        for (int16_t column = 4; column < 52; column += 2) {
            Text_PutGaiji(column, row, glyph, TEXT_BLACK);
        }
    }
}

void Transition_Begin(void)
{
    memset(&m_Transition, 0, sizeof(m_Transition));
    m_Transition.overlay = OVERLAY_ENTER;
}

void Transition_End(void)
{
    memset(&m_Transition, 0, sizeof(m_Transition));
}

void Transition_SetOverlay(const OVERLAY_KIND kind)
{
    m_Transition.overlay = kind;
}

void Transition_StartLeave(void)
{
    m_Transition.overlay = OVERLAY_LEAVE;
}

OVERLAY_EVENT Transition_UpdateOverlay(const bool demo)
{
    if (m_Transition.overlay == OVERLAY_ENTER) {
        if (m_Transition.overlay_time >= 72) {
            M_Fill(TEXT_WHITE);
            m_Transition.overlay = demo ? OVERLAY_NONE : OVERLAY_TITLES;
            if (demo) {
                Text_PutGaijiText(
                    18, 12, m_DemoPlay, ARRAY_SIZE(m_DemoPlay),
                    TEXT_YELLOW | TEXT_BLINK);
            }
            return demo ? OVERLAY_START_DEMO : OVERLAY_START_TITLES;
        }
        M_Fade();
        m_Transition.overlay_time++;
    } else if (m_Transition.overlay == OVERLAY_LEAVE) {
        if (m_Transition.overlay_time == 0) {
            M_Fill(TEXT_BLACK | TEXT_REVERSE);
            m_Transition.overlay = OVERLAY_NONE;
        } else {
            m_Transition.overlay_time--;
            M_Fade();
        }
    }
    return OVERLAY_NO_EVENT;
}

void Transition_BeginDeparture(const DEPARTURE_ROUTE route)
{
    ASSERT(route >= DEPARTURE_ORDINARY && route <= DEPARTURE_EXTRA_FINAL);
    m_Transition.route = route;
    m_Transition.departure_frame = 0;
    m_Transition.departure = DEPARTURE_RUNNING;
}

TRANSITION_STEP Transition_UpdateDeparture(void)
{
    TRANSITION_STEP step = {};
    if (m_Transition.departure == DEPARTURE_IDLE
        || m_Transition.departure == DEPARTURE_ENDED
        || m_Transition.departure == DEPARTURE_DIALOGUE
        || m_Transition.departure == DEPARTURE_DELAY) {
        return step;
    }
    if (m_Transition.departure == DEPARTURE_RESUMING_DELAY) {
        m_Transition.departure = DEPARTURE_RUNNING;
        m_Transition.departure_frame =
            Math16_Wrap(m_Transition.departure_frame + 1);
        step.reset_homing = true;
        return step;
    }
    if (m_Transition.departure == DEPARTURE_RESUMING_DIALOGUE) {
        m_Transition.departure = DEPARTURE_RUNNING;
        step.event = m_Transition.route == DEPARTURE_EXTRA_FINAL
            ? TRANSITION_ALL_CLEAR
            : TRANSITION_BONUS;
        step.reset_homing = m_Transition.route != DEPARTURE_EXTRA_FINAL;
        m_Transition.departure_frame =
            Math16_Wrap(m_Transition.departure_frame + 1);
        return step;
    }
    step.set_tone = true;
    step.tone = 60;
    if (m_Transition.departure_frame == 0) {
        step.add_graze = true;
        if (m_Transition.route != DEPARTURE_FINAL) {
            step.event = TRANSITION_DIALOGUE;
            m_Transition.departure = DEPARTURE_DIALOGUE;
            return step;
        }
        step.event = TRANSITION_ALL_CLEAR;
    } else if (m_Transition.departure_frame == 416) {
        if (m_Transition.route != DEPARTURE_ORDINARY) {
            step.event = m_Transition.route == DEPARTURE_FINAL
                ? TRANSITION_END_GAME
                : TRANSITION_END_EXTRA;
            m_Transition.departure = DEPARTURE_ENDED;
            return step;
        }
        Transition_StartLeave();
        step.event = TRANSITION_FADE;
    } else if (m_Transition.departure_frame == 488) {
        step.event = TRANSITION_NEXT_STAGE;
        m_Transition.departure = DEPARTURE_DELAY;
        return step;
    }
    m_Transition.departure_frame =
        Math16_Wrap(m_Transition.departure_frame + 1);
    step.reset_homing = true;
    return step;
}

void Transition_ResumeDeparture(void)
{
    ASSERT(
        m_Transition.departure == DEPARTURE_DIALOGUE
        || m_Transition.departure == DEPARTURE_DELAY);
    m_Transition.departure = m_Transition.departure == DEPARTURE_DELAY
        ? DEPARTURE_RESUMING_DELAY
        : DEPARTURE_RESUMING_DIALOGUE;
}
