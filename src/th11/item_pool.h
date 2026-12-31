#pragma once

#include "th11/anm.h"
#include "th11/player/movement.h"

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdint.h>

// Owns falling and attracted items, their pickup rewards and embedded VMs.
// Borrows the player's movement, collection view and loaded bullet animations.

#define ITEM_COUNT 150
#define ITEM_CANCEL_COUNT 2048

typedef enum {
    ITEM_POWER = 1,
    ITEM_POINT = 2,
    ITEM_POINT_VALUE = 3,
    ITEM_BIG_POWER = 4,
    ITEM_LIFE_FRAGMENT = 5,
    ITEM_FULL_POWER = 6,
    ITEM_LIFE = 7,
    ITEM_CANCEL = 8,
    ITEM_SMALL_POINT_VALUE = 9,
    ITEM_BOSS_POWER = 10,
    ITEM_BOSS_BIG_POWER = 11,
} ITEM_TYPE;

typedef enum {
    ITEM_FREE,
    ITEM_FALLING,
    ITEM_LAUNCHED,
    ITEM_SEEKING,
    ITEM_ATTRACTED,
    ITEM_WAITING,
} ITEM_STATE;

typedef struct {
    ANM_VM vm;
    VEC3 pos;
    VEC3 velocity;
    FRAME_TIMER timer;
    ITEM_STATE state;
    ITEM_TYPE type;
    ITEM_TYPE sprite_type;
    float speed;
    int32_t delay;
} ITEM;

typedef struct {
    ITEM items[ITEM_COUNT];
    ITEM cancel_items[ITEM_CANCEL_COUNT];
    int32_t next_cancel;
    int32_t cancel_count;
    int32_t active_count;
} ITEM_POOL;

// References the controller's current bounds in centered play coordinates.
// The controller keeps this view current when its state or bounds change.
typedef struct {
    const VEC3 *collect_min;
    const VEC3 *collect_max;
    const VEC3 *attract_min;
    const VEC3 *attract_max;
    const VEC3 *focused_min;
    const VEC3 *focused_max;
    float attraction_speed;
    bool can_collect;
    bool dying; // drops seeking and attracted items back to falling
} ITEM_PLAYER;

extern const ITEM_POOL *const g_ItemPool;

// Clears the pool and registers calc21 and draw25, initially disabled.
// Borrows movement, player and bullet.anm until removal. Missing owners,
// bounds or item animations fail cleanly. Replaces a prior registration.
RESULT ItemPool_Register(PLAYER_MOVEMENT *movement, const ITEM_PLAYER *player);

// Removes both callbacks and item VMs, keeping borrowed resources.
// Accepts an unregistered pool and repeated calls.
void ItemPool_Remove(void);

// Enables or pauses both item callbacks.
void ItemPool_SetEnabled(bool enabled);

// Publishes the game's update restriction and item visibility.
// Hidden items do not update either.
void ItemPool_SetGameState(bool blocks_updates, bool hides_items);

// Drops type at pos, moving along angle at speed and colored 0xAARRGGBB.
// Ordinary items clamp X to the play area; cancel items use a delayed ring.
// Requires registration. A full slot or occupied ring entry drops the request.
void ItemPool_Spawn(
    VEC3 pos, ITEM_TYPE type, uint32_t color, float angle, float speed);

// Pulls every falling item toward the player's current position.
void ItemPool_Attract(void);

// Drops the seven-item death fan from previous_power and current lives.
// Requires the controller to have already subtracted power from Session.
void ItemPool_DropDeathItems(VEC3 pos, int32_t previous_power);
