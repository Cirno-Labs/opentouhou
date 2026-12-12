#pragma once

#include "th08/anm.h"

#include "core/math/vec.h"
#include "stg/timer.h"

#include <stdint.h>

// Runs the items that enemies, cleared bullets, grazes and the player
// drop, in a list of the active items in the order they dropped. The
// bullet pool runs and draws them in its chain slots.

#define ITEM_COUNT 0x830

// Selects the sprite of an item and what collecting it does. Enemy
// scripts and hit areas select a type by number, so the numbers are fixed.
typedef enum {
    ITEM_POWER = 0,
    ITEM_POINT = 1, // scores more the higher it is collected
    ITEM_BIG_POWER = 2, // 8 power
    ITEM_BOMB = 3,
    ITEM_FULL_POWER = 4,
    ITEM_LIFE = 5, // a bomb at 8 lives
    ITEM_STAR = 6, // from a cleared bullet; scores by the graze
    ITEM_TIME_ORB = 7, // always drops ITEM_RISING
    // Replaces power items at full power; scores a tenth of a point item.
    ITEM_POWER_POINT = 8,
    // Is two time orbs; only a hit area leaves it, through the bullets.
    ITEM_TWO_TIME_ORBS = 9,
    ITEM_GRAZE_TIME_ORB = 10, // drops as ITEM_TIME_ORB, ITEM_BURST
} ITEM_TYPE;

typedef enum {
    ITEM_FALLING = 0,
    ITEM_HOMING = 1, // flies to the player
    // Flies from where it dropped to a random place over 60 frames, then
    // falls. The player's death drops these.
    ITEM_THROWN = 2,
    // Rises at a random sideways drift, and flies to the player once it
    // stops rising or the shot timer is below 0. Falls instead while the
    // player is dying.
    ITEM_RISING = 3,
    // Rises as ITEM_RISING, scaled by the item speed of the shot type, and
    // is not collected until it stops rising and flies to the player.
    ITEM_BURST = 5,
} ITEM_STATE;

// Holds one item slot. An inactive slot keeps its last values.
typedef struct ITEM {
    ANM_VM vm;
    VEC3 pos;
    // Holds the speed, except that an ITEM_THROWN item keeps where it
    // dropped until it lands.
    VEC3 velocity;
    VEC3 target;
    TIMER timer;
    int8_t type;
    bool active;
    bool on_screen;
    int8_t state;
    // Set once a point item scored in full; then it always does.
    bool full_value;
    // Link the active items in the order they dropped.
    struct ITEM *next;
    struct ITEM *prev;
} ITEM;

// Holds what an item update asks of the bullets.
typedef struct {
    // Asks for every bullet to turn into a clear item before the update goes
    // on. The update stopped after the item that filled the power.
    bool clear_bullets;
} ITEM_RESULT;

// Holds the items. The view stays valid for the life of the module and
// reflects later updates.
typedef struct {
    ITEM slots[ITEM_COUNT];
    ITEM *first; // the first active item, or nullptr
    ITEM *last; // the last active item, or nullptr
    int32_t next_slot; // where a drop looks for a free slot first
    int32_t active_count; // the active items at the last update
} ITEM_POOL;

extern const ITEM_POOL *const g_ItemPool;

// Removes every item.
void ItemPool_Reset(void);

// Moves the active items and collects those that touch the collect box,
// from the first item, or from the item after the one that asked for a
// clear. An item is pulled in above the item line of the shot type at full
// power, while focused, or for Marisa alone or with Alice.
ITEM_RESULT ItemPool_Update(void);

// Drops an item of type at pos in the next free slot, and appends it to
// the active items. At full power, power and big power items drop as
// ITEM_POWER_POINT. Does nothing outside x -64 to 448, when no slot is
// free, or for a time orb whose first slot is taken. An ITEM_RISING or
// ITEM_BURST item drops falling while the player is dying.
void ItemPool_Spawn(VEC3 pos, ITEM_TYPE type, ITEM_STATE state);

// Keeps collected time orbs from moving the gauge for frames of item
// updates; 0 lets them move it again.
void ItemPool_HoldGauge(int32_t frames);

// Makes every item fly to the player, from a slow rise.
void ItemPool_CollectAll(void);

// Makes every item that flies to the player fall again, from a slow rise.
void ItemPool_RecycleCollected(void);

// Records the active items, and indicators above the play area for those
// above it.
void ItemPool_Draw(void);
