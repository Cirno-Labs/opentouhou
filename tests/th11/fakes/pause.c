// Fakes th11/scenes/pause.h, logging its calls.
#include "th11/scenes/pause.h"

#include "tests/th11/fakes/fake.h"

RESULT Pause_Register(const PAUSE_GAME *const game)
{
    Fake_Log("pause");
    g_FakeLog.pause_game = game;
    return OK;
}

void Pause_Remove(void)
{
    Fake_Log("~pause");
}

RESULT Pause_Open(const PAUSE_ENTRY entry)
{
    Fake_Log("pause.open");
    return OK;
}
