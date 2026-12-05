// Implements th07/item.h: records the spawns and the calls in fake_Item and
// keeps no items.
#include "th07/item.h"

#include "tests/th07/fakes/fake.h"

#include "core/base/utils.h"

FAKE_ITEM fake_Item;

static ITEM m_Items[ITEM_COUNT];

const ITEM *Item_GetSlots(void)
{
    return m_Items;
}

void Item_Reset(void)
{
    if (fake_Item.on_reset != nullptr) {
        fake_Item.on_reset();
    }
}

ITEM_RESULT Item_Update(void)
{
    if (fake_Item.on_update != nullptr) {
        fake_Item.on_update();
    }
    const bool clear = fake_Item.clears_to_ask > 0;
    if (clear) {
        fake_Item.clears_to_ask--;
    }
    return (ITEM_RESULT) { .clear_bullets = clear };
}

void Item_Spawn(const VEC3 pos, const ITEM_TYPE type, const ITEM_STATE state)
{
    const int32_t index = MIN(fake_Item.spawn_count, FAKE_MAX_CALLS - 1);
    fake_Item.spawns[index] = (FAKE_ITEM_SPAWN) { pos, type, state };
    fake_Item.spawn_count++;
}

void Item_SpawnDrops(const ITEM_DROP *const drops, const int32_t count)
{
    if (fake_Item.on_spawn_drops != nullptr) {
        fake_Item.on_spawn_drops();
    }
    for (int32_t i = 0; i < count; i++) {
        Item_Spawn(drops[i].pos, drops[i].type, ITEM_HOMING);
    }
}

void Item_CollectAll(void)
{
    fake_Item.collect_all_count++;
}

void Item_DropPulled(void)
{
    fake_Item.drop_pulled_count++;
}

void Item_Draw(void)
{
    if (fake_Item.on_draw != nullptr) {
        fake_Item.on_draw();
    }
}

void Item_DropDeathItems(const VEC3 pos, const bool last_life)
{
    fake_Item.death_drop_count++;
    fake_Item.death_drop_pos = pos;
    fake_Item.death_drop_last_life = last_life;
}
