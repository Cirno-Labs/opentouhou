#include "th01/program.h"

#include "tests/host_fake.h"
#include "tests/th01/fakes/program.h"

#include "core/host/sdl.h"

PROGRAM_ASSETS fake_Assets;
VFS *fake_ProgramFiles;
VFS *fake_ProgramUserFiles;

const PROGRAM_ASSETS *const g_Assets = &fake_Assets;
const GAME_DESC g_GameDesc = {};

static VFS *M_GetFiles(void)
{
    return fake_ProgramFiles;
}

static VFS *M_GetUserFiles(void)
{
    return fake_ProgramUserFiles;
}

// Puts the entries below in the host before the cases run.
__attribute__((constructor)) static void M_UseHost(void)
{
    HOST *const host = FakeHost_Edit();
    host->get_files = M_GetFiles;
    host->get_user_files = M_GetUserFiles;
}
