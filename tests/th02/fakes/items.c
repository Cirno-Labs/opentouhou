#include "tests/th02/fakes/items.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

ITEMS fake_Items;
const ITEMS *const g_Items = &fake_Items;

void Items_Init(void)
{
    Fake_Called("Items_Init");
}

void Items_BeginStage(uint8_t difficulty)
{
    Fake_Called("Items_BeginStage");
}

void Items_Add(int16_t left, int16_t top, int16_t kind)
{
    Fake_Called("Items_Add");
}

void Items_AddRandom(int16_t left, int16_t top)
{
    Fake_Called("Items_AddRandom");
}

void Items_BeginSession(uint8_t stage)
{
    Fake_Called("Items_BeginSession");
}

void Items_ResetOverflow(void)
{
    Fake_Called("Items_ResetOverflow");
}

void Items_Drop(int16_t left, int16_t top, bool last_life)
{
    Fake_Called("Items_Drop");
}

void Items_Invalidate(void)
{
    Fake_Called("Items_Invalidate");
}

void Items_Update(
    uint8_t difficulty, const PATTERN_BANK *patterns,
    const POINT_NUMBER_FONT *font)
{
    Fake_Called("Items_Update");
}
