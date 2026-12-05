#include "th02/program.h"

#include "tests/th02/fakes/fake.h"
#include "tests/th02/fakes/program.h"

#include "shell/game/files.h"
#include "shell/game/requests.h"

#include <string.h>

PROGRAM_SHARED g_Program;

VFS *fake_ProgramFiles;
VFS *fake_ProgramUserFiles;
PROGRAM_ASSETS fake_Assets;
ARENA fake_ProgramArena;
TEXT_FONT fake_ProgramFont;
const PROGRAM_ASSETS *const g_Assets = &fake_Assets;

VFS *Shell_GetFiles(void)
{
    return fake_ProgramFiles;
}

VFS *Shell_GetUserFiles(void)
{
    return fake_ProgramUserFiles;
}

void Shell_RequestSaveSettings(void)
{
    Fake_Called("Shell_RequestSaveSettings");
}

static RESULT M_Init(void)
{
    Fake_Called("Program_Init");
    return OK;
}

static bool M_Tick(const void *const input)
{
    Fake_Called("Program_Tick");
    return false;
}

static void M_Shutdown(void)
{
    Fake_Called("Program_Shutdown");
}

const GAME_DESC g_GameDesc = {
    .id = "th02",
    .init = M_Init,
    .tick = M_Tick,
    .shutdown = M_Shutdown,
};

void Program_EnableLiveClock(void)
{
    Fake_Called("Program_EnableLiveClock");
}

bool Program_Failed(void)
{
    Fake_Called("Program_Failed");
    return false;
}

void Program_GetView(PROGRAM_VIEW *const out)
{
    Fake_Called("Program_GetView");
    memset(out, 0, sizeof(*out));
}
