#pragma once

#include <stdint.h>

// Describes the bullet types that bullets and lasers take their sprites,
// hitboxes and cancel effects from.

#define BULLET_TYPE_COUNT 29

typedef struct {
    int32_t script; // the bullet.anm script that draws it
    // Maps the three sprites of the script to those of each color: entry
    // sprite + 3 * color. A negative first entry keeps the sprites as they
    // are.
    int32_t sprites[48];
    float hitbox_size;
    int32_t layer; // the draw pass
    // Selects the cancel script, by color for kinds 0 and 1. Kind 2 has
    // none and makes the hitbox a circle.
    int32_t cancel_kind;
} BULLET_TYPE;

// Points at the BULLET_TYPE_COUNT bullet types.
extern const BULLET_TYPE *const g_BulletTypes;
