#include "tests/th01/fakes/tick.h"

#include "tests/th01/fakes/fake.h"

#include <string.h>

TICK fake_Tick;
const TICK *const g_Tick = &fake_Tick;

void Tick_Reset(void)
{
    Fake_Called("Tick_Reset");
    memset(&fake_Tick, 0, sizeof(fake_Tick));
}

void Tick_Begin(
    const INPUT_SAMPLE *const raw, const INPUT_BINDING *const key_press,
    const bool reference_edge)
{
    Fake_Called("Tick_Begin");
}

void Tick_ClearIntro(void)
{
    Fake_Called("Tick_ClearIntro");
    fake_Tick.intro_pressed = false;
}
