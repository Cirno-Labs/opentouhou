// Fakes th11/stage.h, logging its calls.
#include "th11/stage.h"

#include "tests/th11/fakes/fake.h"

RESULT Stage_Load(const int32_t stage)
{
    Fake_Log("stage.load");
    g_FakeLog.stage = stage;
    return OK;
}

RESULT Stage_Register(void)
{
    Fake_Log("stage");
    return OK;
}

void Stage_SetEnabled([[maybe_unused]] const bool enabled)
{
}

void Stage_BeginFade(void)
{
    Fake_Log("stage.fade");
}

void Stage_FreeFaded(void)
{
}

void Stage_Step(void)
{
    Fake_Log("stage.step");
}

void Stage_Remove(void)
{
    Fake_Log("~stage");
}
