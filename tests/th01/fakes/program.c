#include "th01/program.h"

#include "tests/th01/fakes/program.h"

#include "shell/game.h"

PROGRAM_ASSETS fake_Assets;
VFS *fake_ProgramFiles;
VFS *fake_ProgramUserFiles;

const PROGRAM_ASSETS *const g_Assets = &fake_Assets;
const GAME_DESC g_GameDesc = {};

VFS *Shell_GetFiles(void)
{
    return fake_ProgramFiles;
}

VFS *Shell_GetUserFiles(void)
{
    return fake_ProgramUserFiles;
}
