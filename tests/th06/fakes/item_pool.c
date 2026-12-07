// Implements th06/item_pool.h: records the spawns and collects in fake_Item and
// moves no items.
#include "th06/item_pool.h"

#include "tests/th06/fakes/fake.h"

static ITEM m_Slots[ITEM_COUNT];

FAKE_ITEM fake_Item;

const ITEM *ItemPool_GetSlots(void)
{
    return m_Slots;
}

void ItemPool_Reset(void)
{
}

ITEM_RESULT ItemPool_Update(void)
{
    return (ITEM_RESULT) {};
}

void ItemPool_Spawn(
    const VEC3 pos, const ITEM_TYPE type, const ITEM_STATE state)
{
    if (fake_Item.spawn_count < FAKE_MAX_CALLS) {
        fake_Item.spawns[fake_Item.spawn_count] =
            (FAKE_ITEM_SPAWN) { pos, type, state };
    }
    fake_Item.spawn_count++;
}

void ItemPool_SpawnDrops(const ITEM_DROP *const drops, const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        ItemPool_Spawn(drops[i].pos, drops[i].type, ITEM_HOMING);
    }
}

void ItemPool_CollectAll(void)
{
    fake_Item.collect_all_count++;
}

void ItemPool_Draw(void)
{
}

void ItemPool_DropDeathItems(const VEC3 pos, const bool last_life)
{
    fake_Item.death_drop_count++;
    fake_Item.death_drop_pos = pos;
    fake_Item.death_drop_last_life = last_life;
}
