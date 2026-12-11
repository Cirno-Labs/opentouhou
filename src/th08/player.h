#pragma once

#include "core/math/vec.h"

// Holds the player: its position, its state and which character of the
// team is in front.

typedef enum {
    PLAYER_ALIVE = 0,
    PLAYER_RESPAWNING = 1,
    PLAYER_DYING = 2,
    PLAYER_INVULNERABLE = 3,
} PLAYER_STATE;

typedef struct PLAYER {
    VEC3 pos;
    struct {
        PLAYER_STATE value;
    } state;
    // Set while the youkai of the team is in front, clear while the human
    // is.
    bool youkai;
} PLAYER;

extern const PLAYER *const g_Player;

// Returns whether the youkai of the team is in front.
bool Player_IsYoukai(void);
