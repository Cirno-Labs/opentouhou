// Implements th10/item_pool.h: records the spawns in fake_Item and keeps no
// items.
#include "th10/item_pool.h"

#include "tests/th10/fakes/fake.h"

FAKE_ITEM fake_Item;

static ITEM_POOL m_Items;
const ITEM_POOL *const g_ItemPool = &m_Items;

void ItemPool_Reset(void)
{
}

RESULT ItemPool_Register(void)
{
    return OK;
}

void ItemPool_Remove(void)
{
}

void ItemPool_Spawn(
    const VEC3 pos, const ITEM_TYPE type, const uint32_t color,
    const float angle, const float speed)
{
    fake_Item.spawn_count++;
    fake_Item.last_pos = pos;
    fake_Item.last_type = type;
}

void ItemPool_DropDeathItems(const VEC3 pos)
{
}

void ItemPool_Update(void)
{
}

void ItemPool_Draw(void)
{
}
