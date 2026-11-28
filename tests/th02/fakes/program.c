#include "th02/program.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

PROGRAM_HOOKS g_ProgramHooks;

const GAME_DESC g_GameDesc = {
    .id = "th02",
    .init = Program_Init,
    .tick = Program_Tick,
    .shutdown = Program_Shutdown,
};

RESULT Program_Init(void)
{
    Fake_Called("Program_Init");
    return OK;
}

bool Program_Tick(const void *const input)
{
    Fake_Called("Program_Tick");
    return false;
}

void Program_Shutdown(void)
{
    Fake_Called("Program_Shutdown");
}

void Program_EnableLiveClock(void)
{
    Fake_Called("Program_EnableLiveClock");
}

bool Program_Failed(void)
{
    Fake_Called("Program_Failed");
    return false;
}

void Program_View(PROGRAM_VIEW *const out)
{
    Fake_Called("Program_View");
    memset(out, 0, sizeof(*out));
}
