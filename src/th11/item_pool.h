#pragma once

#include "th11/anm.h"
#include "th11/player/movement.h"

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdint.h>

// Runs the items that enemies, cancelled bullets and the player's death
// drop: they fall, fly to the player and give power, score and lives.
// They draw from bullet.anm, which must be loaded before registration.

// Counts the slots of the items that drop one at a time.
#define ITEM_COUNT 150
// Counts the slots of the items of cancelled bullets, which take them in
// turn.
#define ITEM_CANCEL_COUNT 2048

// Selects what collecting an item does.
typedef enum {
    ITEM_POWER = 1,
    // Scores by the gauge, the grazes and the point value.
    ITEM_POINT = 2,
    // Raises the point value.
    ITEM_POINT_VALUE = 3,
    // Gives one power unit.
    ITEM_BIG_POWER = 4,
    ITEM_LIFE_FRAGMENT = 5,
    ITEM_FULL_POWER = 6,
    ITEM_LIFE = 7,
    // Drops from a cancelled bullet and gives a little score.
    ITEM_CANCEL = 8,
    // Replaces power items at full power; raises the point value a little.
    ITEM_SMALL_POINT_VALUE = 9,
    // Drop from bosses, as power items.
    ITEM_BOSS_POWER = 10,
    ITEM_BOSS_BIG_POWER = 11,
} ITEM_TYPE;

typedef enum {
    ITEM_FREE = 0,
    // Falls at up to 2 a frame, faster than it rises.
    ITEM_FALLING = 1,
    // Rises, and flies to the player once it stops rising.
    ITEM_LAUNCHED = 2,
    // Flies to the player, collected.
    ITEM_SEEKING = 3,
    // Flies to the player from its attract box.
    ITEM_ATTRACTED = 4,
    // Waits delay calcs, then launches: the cancel items of a big cancel
    // launch in waves.
    ITEM_WAITING = 5,
} ITEM_STATE;

typedef struct {
    ANM_VM vm;
    VEC3 pos;
    VEC3 velocity;
    // Counts the frames since it dropped.
    FRAME_TIMER timer;
    ITEM_STATE state;
    ITEM_TYPE type;
    // Holds the type whose sprite it shows.
    ITEM_TYPE sprite_type;
    // Holds the speed of the flight to the player.
    float speed;
    // Holds the calcs that an ITEM_WAITING item still waits.
    int32_t delay;
} ITEM;

typedef struct {
    ITEM items[ITEM_COUNT];
    ITEM cancel_items[ITEM_CANCEL_COUNT];
    // Holds the cancel slot that the next cancel item takes.
    int32_t next_cancel;
    // Counts the cancel items since the last update, which sets the delay
    // of the next one.
    int32_t cancel_count;
    // Counts the items that the last update ran.
    int32_t active_count;
} ITEM_POOL;

// Holds what the items read of the player. It must stay valid until
// ItemPool_Remove. The boxes are in play area coordinates, centered on x.
typedef struct {
    // Points at the corners of the box that collects items.
    const VEC3 *collect_min;
    const VEC3 *collect_max;
    // Points at the corners of the box that attracts items, unfocused.
    const VEC3 *attract_min;
    const VEC3 *attract_max;
    // Points at the corners of the box that attracts items, focused.
    const VEC3 *focused_min;
    const VEC3 *focused_max;
    // Holds the speed of the flight to the player.
    float attraction_speed;
    // Points at the PLAYER_MODE. A dying player collects nothing, and a hit
    // one drops the flying items back to falling.
    const int32_t *mode;
} ITEM_PLAYER;

extern const ITEM_POOL *const g_ItemPool;

// Clears the pool and adds the update (priority 21) and draw (25)
// elements, disabled. Reads movement and player until ItemPool_Remove.
// Fails, adding nothing, when movement, a box or the mode is missing or
// bullet.anm lacks an item script.
RESULT ItemPool_Register(PLAYER_MOVEMENT *movement, const ITEM_PLAYER *player);

// Removes both elements and the items. Does nothing when not registered.
void ItemPool_Remove(void);

// Frees every item, cancel items included.
void ItemPool_Reset(void);

// Enables or disables the update and draw elements together.
void ItemPool_SetEnabled(bool enabled);

// Skips the update while blocks_updates is set, and both the update and
// the draw while hides_items is set.
void ItemPool_SetGameState(bool blocks_updates, bool hides_items);

// Drops an item of type at pos, x kept within the play area, moving at
// speed along angle, its VM colored color. An ITEM_CANCEL takes the next
// cancel slot and waits before it launches; it is lost when that slot is
// taken. Any other item is lost when the pool is full.
void ItemPool_Spawn(
    VEC3 pos, ITEM_TYPE type, uint32_t color, float angle, float speed);

// Sends every falling item flying to the player.
void ItemPool_Attract(void);

// Drops the items of a death at pos: seven power items fan out towards the
// top of the play area. previous_power, the power before the death, and
// the lives left choose which are big. Expects Session to hold the power
// after the death.
void ItemPool_DropDeathItems(VEC3 pos, int32_t previous_power);
