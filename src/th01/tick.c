#include "th01/tick.h"

#include <string.h>

static TICK m_Tick;
const TICK *const g_Tick = &m_Tick;

void Tick_Reset(void)
{
    memset(&m_Tick, 0, sizeof(m_Tick));
}

void Tick_Begin(
    const INPUT_SAMPLE *const raw, const INPUT_BINDING *const key_press,
    const bool reference_edge)
{
    m_Tick.raw = raw;
    Input_LatchIntro(&m_Tick.intro_pressed, raw, key_press);
    m_Tick.host_tick++;
    m_Tick.reference_edge = reference_edge;
}

void Tick_ClearIntro(void)
{
    m_Tick.intro_pressed = false;
}
