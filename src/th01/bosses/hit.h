#pragma once

#include "th01/display/palette.h"

#include <stdint.h>

typedef struct {
    int16_t frame;
    bool invincible;
} BOSS_HIT;

typedef struct {
    int16_t left;
    int16_t top;
    int16_t width_minus_shot;
    int16_t height_minus_shot;
} BOSS_SHOT_HITBOX;

// Applies debug damage and Orb or bomb hits: flashes, decrements HP, reflects
// the Orb and adds hit_score. Shots hit even during invincibility.
// Capture boss_palette before battle: flashing changes saved and the DAC.
void BossHit_UpdateAndRender(
    BOSS_HIT *hit, int16_t *hp, const PALETTE *boss_palette,
    const uint8_t *flash_colors, uint8_t flash_count, int16_t hit_score,
    bool orb_hit, BOSS_SHOT_HITBOX shot_hitbox);
