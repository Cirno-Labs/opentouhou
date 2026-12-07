#include "th02/program.h"

#include "tests/host_fake.h"
#include "tests/th02/fakes/fake.h"
#include "tests/th02/fakes/program.h"

#include "core/host/sdl.h"

static PROGRAM_KIND m_Kind;

VFS *fake_ProgramFiles;
VFS *fake_ProgramUserFiles;
PROGRAM_ASSETS fake_Assets;
ARENA fake_ProgramArena;
TEXT_FONT fake_ProgramFont;
const PROGRAM_ASSETS *const g_Assets = &fake_Assets;
const PROGRAM_KIND *const g_ProgramKind = &m_Kind;

static VFS *M_GetFiles(void)
{
    return fake_ProgramFiles;
}

static VFS *M_GetUserFiles(void)
{
    return fake_ProgramUserFiles;
}

static void M_RequestSaveSettings(void)
{
    Fake_Called("Host_RequestSaveSettings");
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

// Puts the entries below in the host before the cases run.
__attribute__((constructor)) static void M_UseHost(void)
{
    HOST *const host = FakeHost_Edit();
    host->get_files = M_GetFiles;
    host->get_user_files = M_GetUserFiles;
    host->request_save_settings = M_RequestSaveSettings;
}
