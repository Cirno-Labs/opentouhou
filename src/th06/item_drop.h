#pragma once

#include "core/math/vec.h"

// Holds the item types and the drops that cleared bullets leave, so that
// the bullets (bullet.h) and the items (item.h) share them without
// including each other.

#define ITEM_COUNT 0x200

// Selects the sprite of an item and what collecting it does. Enemy
// scripts select a type by number, so the numbers are fixed.
typedef enum {
    ITEM_POWER = 0,
    ITEM_POINT = 1, // scores more the higher it is collected
    ITEM_BIG_POWER = 2, // 8 power
    ITEM_BOMB = 3,
    ITEM_FULL_POWER = 4,
    ITEM_LIFE = 5,
    ITEM_STAR = 6, // from a cleared bullet; scores by the graze, 100 in a bomb
} ITEM_TYPE;

// Holds an item that a cleared bullet leaves at pos, for Item_SpawnDrops.
typedef struct {
    VEC3 pos;
    ITEM_TYPE type;
} ITEM_DROP;
