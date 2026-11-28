#include "th02/program.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

TH02_HOOKS g_Th02Hooks;

static PROGRAM m_Program;
PROGRAM *const p_Program = &m_Program;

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
    (void)input;
    Fake_Called("Program_Tick");
    return false;
}

void Program_Shutdown(void)
{
    Fake_Called("Program_Shutdown");
}

void Th02_EnableLiveClock(void)
{
    Fake_Called("Th02_EnableLiveClock");
}

bool Th02_Failed(void)
{
    Fake_Called("Th02_Failed");
    return false;
}

void Th02_View(TH02_VIEW *const out)
{
    Fake_Called("Th02_View");
    memset(out, 0, sizeof(*out));
}
