#include "th01/program.h"

#include "tests/th01/fakes/fake.h"
#include "tests/th01/fakes/program.h"

PROGRAM_ASSETS fake_Assets;
PROGRAM_TICK fake_Tick;

const PROGRAM_ASSETS *const g_Assets = &fake_Assets;
const PROGRAM_TICK *const g_Tick = &fake_Tick;
const GAME_DESC g_GameDesc = {};

void Program_ClearIntro(void)
{
    Fake_Called("Program_ClearIntro");
    fake_Tick.intro_pressed = false;
}
