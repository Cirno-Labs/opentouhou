#include "th03/program.h"

#include "tests/th03/fakes/fake.h"
#include "th03/assets/state.h"

#include "shell/game/requests.h"

PROGRAM_SHARED g_Program;
PROGRAM_ASSETS fake_Assets;

const PROGRAM_ASSETS *const g_Assets = &fake_Assets;

void Program_Enter(const SCENE from)
{
    Fake_Called("Program_Enter");
}

void Shell_RequestSaveSettings(void)
{
    Fake_Called("Shell_RequestSaveSettings");
}
