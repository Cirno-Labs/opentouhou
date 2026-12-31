// Fakes th11/popup_pool.h, logging its calls.
#include "th11/popup_pool.h"

#include "tests/th11/fakes/fake.h"

RESULT PopupPool_Register(const VEC3 *const player_pos)
{
    Fake_Log("popups");
    return OK;
}

void PopupPool_Remove(void)
{
    Fake_Log("~popups");
}
