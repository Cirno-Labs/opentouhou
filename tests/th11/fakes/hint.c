// Fakes th11/hint.h, logging its calls.
#include "th11/hint.h"

#include "tests/th11/fakes/fake.h"

RESULT Hint_Register(void)
{
    Fake_Log("hint");
    return OK;
}

void Hint_Remove(void)
{
    Fake_Log("~hint");
}

void Hint_SetEnabled(const bool enabled)
{
}
