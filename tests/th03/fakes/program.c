#include "th03/program.h"

#include "tests/host_fake.h"
#include "tests/th03/fakes/fake.h"
#include "th03/assets/state.h"

#include "core/host/sdl.h"

PROGRAM_ASSETS fake_Assets;
VFS *fake_ProgramFiles;
VFS *fake_ProgramUserFiles;

const PROGRAM_ASSETS *const g_Assets = &fake_Assets;

static PROGRAM_KIND m_Kind;

const PROGRAM_KIND *const g_ProgramKind = &m_Kind;

void Program_SkipLogo(void)
{
    Fake_Called("Program_SkipLogo");
}

static void M_RequestSaveSettings(void)
{
    Fake_Called("Host_RequestSaveSettings");
}

static VFS *M_GetFiles(void)
{
    return fake_ProgramFiles;
}

static VFS *M_GetUserFiles(void)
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

// Puts the entries below in the host before the cases run.
__attribute__((constructor)) static void M_UseHost(void)
{
    HOST *const host = FakeHost_Edit();
    host->request_save_settings = M_RequestSaveSettings;
    host->get_files = M_GetFiles;
    host->get_user_files = M_GetUserFiles;
}
