#pragma once

#include "th11/enemy/pool.h"

// Names the update hooks that ECL picks by index.
typedef enum {
    ENEMY_UPDATE_NONE = 0,
    ENEMY_UPDATE_AIM_WAITING_LASERS = 1,
    ENEMY_UPDATE_DAMAGE_MARKED = 2,
    ENEMY_UPDATE_ACTIVATE_MARKED = 3,
    ENEMY_UPDATE_RELEASE_MARKED = 4,
    ENEMY_UPDATE_REVERSE_BULLETS = 5,
    ENEMY_UPDATE_SPAWN_FROM_BULLETS = 6,
    ENEMY_UPDATE_BEAM_FIELD = 7,
    ENEMY_UPDATE_RELAY_FIELD = 8,
    ENEMY_UPDATE_QUEUE_FIELD_EVENT = 9,
    ENEMY_UPDATE_RADIAL_CONVERSION = 10,
    ENEMY_UPDATE_RUN_FIELD_EVENT = 11,
    ENEMY_UPDATE_ANGULAR_CONVERSION = 12,
    ENEMY_UPDATE_HOOK_COUNT = 13,
} ENEMY_UPDATE_HOOK_ID;

// Names the damage hooks that ECL picks by index.
typedef enum {
    ENEMY_DAMAGE_NONE = 0,
    ENEMY_DAMAGE_ARC = 1,
    ENEMY_DAMAGE_HOOK_COUNT = 2,
} ENEMY_DAMAGE_HOOK_ID;

// Names the contact hooks that ECL picks by index.
typedef enum {
    ENEMY_CONTACT_NONE = 0,
    ENEMY_CONTACT_ARC = 1,
    ENEMY_CONTACT_HOOK_COUNT = 2,
} ENEMY_CONTACT_HOOK_ID;

// Returns the update hook at index, or nullptr for ENEMY_UPDATE_NONE.
// Indices out of range are fatal, and so are the bullet field hooks from
// ENEMY_UPDATE_SPAWN_FROM_BULLETS on, which are not ported yet.
ENEMY_UPDATE_HOOK EnemyCallbacks_GetUpdate(int32_t index);

// Returns the damage hook at index, or nullptr for ENEMY_DAMAGE_NONE.
// Indices out of range are fatal.
ENEMY_DAMAGE_HOOK EnemyCallbacks_GetDamage(int32_t index);

// Returns the contact hook at index, or nullptr for ENEMY_CONTACT_NONE.
// Indices out of range are fatal.
ENEMY_CONTACT_HOOK EnemyCallbacks_GetContact(int32_t index);
