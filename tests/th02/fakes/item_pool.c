#include "tests/th02/fakes/item_pool.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

ITEM_POOL fake_Items;
const ITEM_POOL *const g_ItemPool = &fake_Items;

void ItemPool_Init(void)
{
    Fake_Called("ItemPool_Init");
}

void ItemPool_BeginStage(uint8_t difficulty)
{
    Fake_Called("ItemPool_BeginStage");
}

void ItemPool_Add(int16_t left, int16_t top, int16_t kind)
{
    Fake_Called("ItemPool_Add");
}

void ItemPool_AddRandom(int16_t left, int16_t top)
{
    Fake_Called("ItemPool_AddRandom");
}

void ItemPool_BeginSession(uint8_t stage)
{
    Fake_Called("ItemPool_BeginSession");
}

void ItemPool_ResetOverflow(void)
{
    Fake_Called("ItemPool_ResetOverflow");
}

void ItemPool_Drop(int16_t left, int16_t top, bool last_life)
{
    Fake_Called("ItemPool_Drop");
}

void ItemPool_Invalidate(void)
{
    Fake_Called("ItemPool_Invalidate");
}

void ItemPool_Update(
    uint8_t difficulty, const PATTERN_BANK *patterns,
    const POINT_NUMBER_FONT *font)
{
    Fake_Called("ItemPool_Update");
}
