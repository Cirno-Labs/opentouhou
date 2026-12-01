#pragma once

// Owns all nine Bomb controllers and their shared animation state, which
// survives round retries until the active controller expires.

#include "th03/assets/sprites.h"
#include "th03/random.h"

#include "core/gfx/types.h"
#include "pc98/zun/pi.h"

typedef struct {
    const PI_IMAGE *normal;
    const PI_IMAGE *extra;
    const SPRITE_BANK *portrait;
} BOMB_IMAGES;

// Resets all bomb state for a new battle; character IDs are zero-based.
void Bomb_Init(const uint8_t characters[2]);

bool Bomb_IsActive(uint8_t player);

// Requests initialization on the next Update, retaining the previous frame
// for any intervening draw. Player owns stock, protection and Hyper rules.
void Bomb_Activate(uint8_t player);

// Advances one player's controller. The loaded enemy palette supplies the
// original field color restored at frame 180.
void Bomb_Update(uint8_t player, RANDOM *random, const GFX_COLOR palette[16]);

// Runs draw-owned palette, shake, sound and RNG changes before drawing.
// Kotohime uses a deterministic fade instead of an uninitialized color.
void Bomb_Draw(
    uint8_t player, const BOMB_IMAGES *images, RANDOM *random,
    int16_t foreground_shift[2]);
