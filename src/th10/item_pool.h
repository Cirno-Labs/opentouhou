#pragma once

#include "th10/anm.h"
#include "th10/frame_timer.h"

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdint.h>

// Runs the items that enemies, cancelled bullets and the player's death
// drop: they fall, fly to the player and give power, score, faith and
// lives. They draw from bullet.anm, which the effect pool loads.

// Counts the slots of the items that drop one at a time.
#define ITEM_COUNT 150
// Counts the slots of the faith items of cancelled bullets, which take
// them in turn.
#define ITEM_CANCEL_COUNT 2048

// Selects what collecting an item does. Each type plays script 374 plus
// its number in bullet.anm, except the boss power items, which have
// scripts of their own. Enemy scripts drop items by number, so the numbers
// are fixed.
typedef enum {
    ITEM_POWER = 1,
    ITEM_POINT = 2, // scores more the higher it is collected
    ITEM_FAITH = 3, // more faith on Hard and above
    ITEM_BIG_POWER = 4, // 1.00 of power
    ITEM_FULL_POWER_POINT = 5, // a point item at its full value
    ITEM_LIFE = 7,
    ITEM_CANCEL = 8, // from a cancelled bullet; a little faith
    // Replaces power items at full power; a little faith.
    ITEM_SMALL_FAITH = 9,
    // Drop from bosses as power items with their own scripts.
    ITEM_BOSS_POWER = 10,
    ITEM_BOSS_BIG_POWER = 11,
} ITEM_TYPE;

typedef enum {
    ITEM_FREE = 0,
    ITEM_FALLING = 1, // falls at up to 2 a frame, faster than it rises
    // Rises, and flies to the player once it stops rising.
    ITEM_LAUNCHED = 2,
    ITEM_SEEKING = 3, // flies to the player, collected
    ITEM_ATTRACTED = 4, // flies to the player from its attract box
    // Waits delay calcs, then launches: the cancel items of a big cancel
    // launch in waves.
    ITEM_WAITING = 5,
} ITEM_STATE;

typedef struct {
    ANM_VM vm;
    VEC3 pos;
    VEC3 velocity;
    FRAME_TIMER timer; // since it dropped
    ITEM_STATE state;
    ITEM_TYPE type;
    ITEM_TYPE sprite_type; // the type whose sprite it shows
    float speed; // of the flight to the player
    int32_t delay; // of an ITEM_WAITING item
} ITEM;

// Holds the items. The view stays valid for the life of the module and
// reflects later updates.
typedef struct {
    ITEM items[ITEM_COUNT];
    ITEM cancel_items[ITEM_CANCEL_COUNT];
    int32_t next_cancel; // the cancel slot that the next one takes
    // Counts the cancel items since the last update, which sets the delay
    // of the next one.
    int32_t cancel_count;
    int32_t active_count; // the items that the last update ran
} ITEM_POOL;

extern const ITEM_POOL *const g_ItemPool;

// Removes every item. The next cancel item takes the slot after the last
// one still, as in the stage before.
void ItemPool_Reset(void);

// Clears the pool, the next cancel slot included, and adds the update element
// (calc priority 21) and the draw element (draw priority 25).
RESULT ItemPool_Register(void);

// Removes both elements.
void ItemPool_Remove(void);

// Drops an item of type at pos, x kept within the play area, moving at
// speed along angle, its VM colored color. At full power, power items drop
// as ITEM_SMALL_FAITH and boss power items as ITEM_FULL_POWER_POINT. An
// ITEM_CANCEL item takes the next cancel slot and waits there before it
// launches, longer the more cancel items dropped since the last update;
// it is lost when the slot is taken. Other types take the first free slot,
// or are lost when none is free.
void ItemPool_Spawn(
    VEC3 pos, ITEM_TYPE type, uint32_t color, float angle, float speed);

// Drops the items of a death at pos: seven power items fan out towards the
// top of the play area, the second, fourth and sixth big.
void ItemPool_DropDeathItems(VEC3 pos);

// Moves the items and collects those in the player's collect box. A
// falling item flies to the player while it is above the collect line
// (y 128) and can be hit, or while a bomb runs; one in its attract box
// flies to it at a third of the speed. Filling the power turns the power items
// into ITEM_SMALL_FAITH.
void ItemPool_Update(void);

// Records the items. One above the top of the play area shows as a marker
// at its top.
void ItemPool_Draw(void);
