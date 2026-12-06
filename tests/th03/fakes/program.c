#include "th03/program.h"

#include "tests/th03/fakes/fake.h"
#include "th03/assets/state.h"

#include "shell/game.h"

PROGRAM_ASSETS fake_Assets;
VFS *fake_ProgramFiles;
VFS *fake_ProgramUserFiles;

const PROGRAM_ASSETS *const g_Assets = &fake_Assets;

static PROGRAM_KIND m_Kind;

const PROGRAM_KIND *const g_ProgramKind = &m_Kind;

void Program_Enter(const SCENE from)
{
    Fake_Called("Program_Enter");
}

void Program_SkipLogo(void)
{
    Fake_Called("Program_SkipLogo");
}

bool Program_SkipsLogo(void)
{
    Fake_Called("Program_SkipsLogo");
    return false;
}

void Shell_RequestSaveSettings(void)
{
    Fake_Called("Shell_RequestSaveSettings");
}

VFS *Shell_GetFiles(void)
{
    return fake_ProgramFiles;
}

VFS *Shell_GetUserFiles(void)
{
    return fake_ProgramUserFiles;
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
    .id = "th03",
    .init = M_Init,
    .tick = M_Tick,
    .shutdown = M_Shutdown,
};
