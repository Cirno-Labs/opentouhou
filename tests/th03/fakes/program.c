#include "th03/program.h"

#include "tests/th03/fakes/fake.h"

#include "shell/game/requests.h"

PROGRAM_SHARED g_Program;

void Program_Enter(const SCENE from)
{
    Fake_Called("Program_Enter");
}

void Shell_RequestSaveSettings(void)
{
    Fake_Called("Shell_RequestSaveSettings");
}
