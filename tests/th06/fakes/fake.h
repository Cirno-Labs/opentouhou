#pragma once

// The state of the th06 module fakes (fakes/<module>.c). Each fake
// implements its module's whole header, records its calls here and reads
// its answers from here; a test clears the structs of the fakes it links
// before use.

#include "th06/bullet.h"
#include "th06/effect.h"
#include "th06/item.h"
#include "th06/player.h"

#include "core/math/vec.h"

#include <stdint.h>

#define FAKE_MAX_CALLS 64

typedef struct {
    int32_t update_count;
    // g_Player's first bomb hit and clear area at the last Bomb_Update.
    PLAYER_BOMB_HIT seen_hit;
    PLAYER_CLEAR_AREA seen_area;
    // Bomb_Update makes the player invulnerable.
    bool invulnerable;
} FAKE_BOMB;

typedef struct {
    BULLET_SHOOTER fired[FAKE_MAX_CALLS];
    int32_t fire_count;
    BULLET_SHOOTER laser_shots[FAKE_MAX_CALLS];
    LASER lasers[FAKE_MAX_CALLS];
    int32_t laser_count;
    int32_t clear_count;
    int32_t clear_to_items_count;
    int32_t clear_with_bonus_count;
    int32_t clear_max_bonus;
    bool clear_to_items;
} FAKE_BULLET;

typedef struct {
    EFFECT_TYPE type;
    VEC3 pos;
    int32_t count;
    uint32_t color;
} FAKE_EFFECT_SPAWN;

typedef struct {
    FAKE_EFFECT_SPAWN spawns[FAKE_MAX_CALLS];
    // The effect each spawn returns.
    EFFECT effects[FAKE_MAX_CALLS];
    int32_t spawn_count;
} FAKE_EFFECT;

typedef struct {
    VEC3 pos;
    ITEM_TYPE type;
    ITEM_STATE state;
} FAKE_ITEM_SPAWN;

typedef struct {
    FAKE_ITEM_SPAWN spawns[FAKE_MAX_CALLS];
    int32_t spawn_count;
    int32_t collect_all_count;
} FAKE_ITEM;

extern FAKE_BOMB fake_Bomb;
extern FAKE_BULLET fake_Bullet;
extern FAKE_EFFECT fake_Effect;
extern FAKE_ITEM fake_Item;
