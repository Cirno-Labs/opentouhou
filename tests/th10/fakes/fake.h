#pragma once

// The state of the th10 module fakes (fakes/<module>.c). Each fake
// implements its module's whole header, records its calls here and reads
// its answers from here; a test clears the structs of the fakes it links
// before use.

#include "th10/item_pool.h"
#include "th10/player.h"

#include "core/math/vec.h"

#include <stdint.h>

#define FAKE_PLAYER_ANGLE_TESTS 4

typedef struct {
    // What Player_CheckHit and Player_CheckLaserHit return.
    PLAYER_CONTACT contact;
    int32_t hit_tests;
    int32_t laser_tests;
    // The arguments of the last Player_CheckLaserHit.
    struct {
        VEC3 origin;
        float angle;
        float width;
        float length;
    } laser;
    VEC3 last_hit_size;
    int32_t damage; // what Player_CalcDamage returns
    float angle; // what Player_GetAngleFrom returns
    // The positions of the first Player_GetAngleFrom calls.
    int32_t angle_tests;
    VEC3 angle_from[FAKE_PLAYER_ANGLE_TESTS];
} FAKE_PLAYER;

typedef struct {
    int32_t spawn_count;
    VEC3 last_pos;
    ITEM_TYPE last_type;
} FAKE_ITEM;

extern PLAYER fake_PlayerState;
extern FAKE_PLAYER fake_Player;
extern FAKE_ITEM fake_Item;
