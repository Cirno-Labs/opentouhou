#include "tests/th05/fakes/program.h"

#include "th05/program.h"

PROGRAM_ASSETS fake_Assets;

const PROGRAM_ASSETS *const g_Assets = &fake_Assets;

PROGRAM_KIND fake_ProgramKind;
const PROGRAM_KIND *const g_ProgramKind = &fake_ProgramKind;

static bool M_Tick(const void *const input)
{
    return true;
}

const GAME_DESC g_GameDesc = { .tick = M_Tick };
