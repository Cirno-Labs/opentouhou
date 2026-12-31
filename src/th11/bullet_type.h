#pragma once

#include <stdint.h>

// Owns the compiled bullet types shared by bullet and laser animations.
// Supplies scripts, sprite remapping, hitboxes, draw layers and cancel kinds.

#define BULLET_TYPE_COUNT 29

typedef struct {
    int32_t script;
    int32_t sprites[48];
    float hitbox_size;
    int32_t layer;
    int32_t cancel_kind;
} BULLET_TYPE;

extern const BULLET_TYPE *const g_BulletTypes;
