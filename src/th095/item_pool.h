#pragma once

#include "th095/anm.h"
#include "th095/frame_timer.h"

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdint.h>

// Runs the charge items that a photo's cleared bullets and photographed
// enemies drop: each flies out, then homes in on Aya, and her item box
// collecting it adds to the camera's charge. Items wait while a photo is
// being taken, and fly on while it shows.

#define ITEM_COUNT 150

typedef struct {
    ANM_VM vm;
    VEC3 pos;
    VEC3 velocity;
    float homing_speed;
    FRAME_TIMER timer; // since the drop
    bool active;
} ITEM;

typedef struct {
    ITEM items[ITEM_COUNT];
} ITEM_POOL;

extern const ITEM_POOL *const g_ItemPool;

// Adds the update element (calc priority 15) and the draw element (draw
// priority 16), with no items. The items draw from bullet.anm, which the
// player loads into PLAYER_EFFECT_ANM_SLOT.
RESULT ItemPool_Register(void);

// Removes both elements and clears the items.
void ItemPool_Remove(void);

// Drops an item tinted color at pos into the first free slot, flying out
// at a random velocity, or nothing with ITEM_COUNT items in play.
void ItemPool_Spawn(VEC3 pos, uint32_t color);
