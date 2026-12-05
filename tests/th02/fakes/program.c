#include "th02/program.h"

#include "tests/th02/fakes/fake.h"
#include "tests/th02/fakes/program.h"
#include "th02/wait.h"

#include "shell/game/files.h"
#include "shell/game/requests.h"

#include <string.h>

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

// Clears the VSync counters unless from is one of OP's own scenes, as the
// real one does when the title, the score browse or the ending begins.
void Program_Enter(const SCENE from)
{
    Fake_Called("Program_Enter");
    if (from != SCENE_OPENING && from != SCENE_TITLE && from != SCENE_MUSIC_ROOM
        && from != SCENE_SCORE_BROWSE && from != SCENE_OPTIONS
        && from != SCENE_SELECT) {
        Wait_BeginProgram();
    }
}

void Program_GetView(PROGRAM_VIEW *const out)
{
    Fake_Called("Program_GetView");
    memset(out, 0, sizeof(*out));
}
