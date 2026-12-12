// Implements th08/item_pool.h: records the spawns and the calls in fake_Item
// and keeps no items.
#include "th08/item_pool.h"

#include "tests/th08/fakes/fake.h"

#include "core/base/utils.h"

FAKE_ITEM fake_Item;

static ITEM_POOL m_Items;
const ITEM_POOL *const g_ItemPool = &m_Items;

void ItemPool_Reset(void)
{
    fake_Item.reset_count++;
}

ITEM_RESULT ItemPool_Update(void)
{
    const bool clear = fake_Item.clears_to_ask > 0;
    if (clear) {
        fake_Item.clears_to_ask--;
    }
    return (ITEM_RESULT) { .clear_bullets = clear };
}

void ItemPool_Spawn(
    const VEC3 pos, const ITEM_TYPE type, const ITEM_STATE state)
{
    const int32_t index = MIN(fake_Item.spawn_count, FAKE_MAX_CALLS - 1);
    fake_Item.spawns[index] = (FAKE_ITEM_SPAWN) { pos, type, state };
    fake_Item.spawn_count++;
}

void ItemPool_HoldGauge(const int32_t frames)
{
    fake_Item.gauge_hold = frames;
}

void ItemPool_CollectAll(void)
{
    fake_Item.collect_all_count++;
}

void ItemPool_RecycleCollected(void)
{
    fake_Item.recycle_count++;
}

void ItemPool_Draw(void)
{
}
