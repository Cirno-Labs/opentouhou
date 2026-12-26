#pragma once

#include "th04/input.h"
#include "th04/session.h"
#include "th04/shot_pool.h"

#include "pc98/zun/bfnt.h"

typedef struct {
    MATH16_VECTOR position;
    MATH16_VECTOR options;
    uint8_t miss_time;
    uint8_t invincibility;
    bool hit;
} PLAYER;

typedef struct {
    const BFNT_PATTERN_BANK *hero;
    const BFNT_PATTERN_BANK *death;
    const BFNT_PATTERN_BANK *small_patterns;
} PLAYER_ASSETS;

typedef enum {
    PLAYER_RUNNING,
    PLAYER_GAME_OVER,
} PLAYER_RESULT;

typedef struct {
    PLAYER_RESULT result;
    bool palette_changed;
} PLAYER_UPDATE;

extern const PLAYER *const g_Player;

// Starts fresh MAIN state. Borrows Session, assets and banks until End.
// Requires raw hero 32 by 48/count 3, raw death 48 by 48/count 1 and a
// 16 by 16 bank covering global option patterns 38/39 until End.
void Player_Begin(const PLAYER_ASSETS *assets);
void Player_End(void);

// Resets the source stage position, hit/miss, respawn and invincibility fields.
// Retains velocity, options, input retry and explosion clocks.
void Player_ResetStage(void);
void Player_MarkHit(void);
void Player_SetBombDisabled(bool disabled);
void Player_SetInvincibility(uint8_t frames);

// Updates the player for one frame. Requires the Shots, Items and Bomb
// owners active, as well as Bullets and Performance. The caller commits
// the Shots tail to its owners on every return or yield. GAME_OVER yields
// after the update; a successful process replacement ends MAIN instead.
PLAYER_UPDATE Player_Update(
    INPUT_FRAME input, MATH16_VECTOR homing, SHOT_TAIL_VALUES *tail);
void Player_Invalidate(void);
void Player_Draw(uint16_t frame, bool scroll_active);
