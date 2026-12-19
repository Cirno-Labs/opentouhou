#include "tests/th04/fakes/program.h"

#include "th04/program.h"

PROGRAM_ASSETS fake_Assets;

const PROGRAM_ASSETS *const g_Assets = &fake_Assets;

PROGRAM_KIND fake_ProgramKind;
const PROGRAM_KIND *const g_ProgramKind = &fake_ProgramKind;

static bool M_Tick(const void *const input)
{
    return true;
}

const GAME_DESC g_GameDesc = { .tick = M_Tick };
