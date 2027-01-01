// Fakes th11/item_pool.h, logging its calls.
#include "th11/item_pool.h"

#include "tests/th11/fakes/fake.h"

RESULT ItemPool_Register(
    PLAYER_MOVEMENT *const movement, const ITEM_PLAYER *const player)
{
    Fake_Log("items");
    return OK;
}

void ItemPool_Remove(void)
{
    Fake_Log("~items");
}

void ItemPool_Reset(void)
{
    Fake_Log("items.clear");
}

void ItemPool_SetEnabled(const bool enabled)
{
}
