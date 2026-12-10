#pragma once

#include "th05/input.h"
#include "th05/session.h"

#include "pc98/zun/bfnt.h"
#include "pc98/zun/math16.h"

// Runs MAIN's player: movement at the character's speed, focus, the
// options, firing through the shot pool, bombing through Bomb, the miss
// with its deathbomb window, the respawn and invincibility, and the
// player's drawing. Graze and hit tests belong to the hazards' pools,
// which report a hit through Player_MarkHit regardless of invincibility.
//
// Keeps the original's quirks: a hit while invincible is dropped, even on
// the frame invincibility runs out. Movement retries conflicting input
// once, without the keys held before. The options trail the player by its
// velocity. The respawn motion is not clamped. The miss decays the dream
// gauge on each of its last 33 frames. The explosion invalidates around a
// radius halved as unsigned while it draws around one halved as signed,
// so the deathbomb window of the first miss invalidates only the four
// inner boxes, 7 pixels from the player.

typedef struct {
    MATH16_VECTOR position;
    MATH16_VECTOR options;
    uint8_t miss_time;
    uint8_t invincibility;
    bool hit;
} PLAYER;

// The hero's three images, the explosion's one, and a 16 by 16 bank whose
// first image is global pattern 20 and which covers the option pattern 26.
typedef struct {
    const BFNT_PATTERN_BANK *hero;
    const BFNT_PATTERN_BANK *death;
    const BFNT_PATTERN_BANK *small_patterns;
} PLAYER_ASSETS;

typedef enum {
    PLAYER_RUNNING,
    PLAYER_GAME_OVER,
} PLAYER_RESULT;

// A frame's effects on its caller: the game over, and whether the miss
// flash set the tone without showing it.
typedef struct {
    PLAYER_RESULT result;
    bool palette_changed;
} PLAYER_UPDATE;

// The player's state, valid between Begin and End.
extern const PLAYER *const g_Player;

// Starts fresh MAIN state for the session's character. Borrows Session
// and the assets until End. Requires raw hero 32 by 48/count 3, raw death
// 48 by 48/count 1 and the small bank of PLAYER_ASSETS.
void Player_Begin(const PLAYER_ASSETS *assets);
void Player_End(void);

// Places the player at the stage start with 64 invincibility frames and
// clears the hit, the miss and the respawn motion. Retains velocity,
// options, the input retry and the explosion.
void Player_ResetStage(void);

// Reports a hit, which the next Update turns into a miss unless the
// player is invincible.
void Player_MarkHit(void);

// Ignores the bomb key while set, as dialogue and boss defeats do.
void Player_SetBombDisabled(bool disabled);
void Player_SetInvincibility(uint8_t frames);

// Updates the hit, motion, firing, options, bomb startup and miss in
// order. Requires active Shots, Items, Bomb, Bullets, Hud and Performance
// owners. boss_phase is the boss's phase, 0 while it fills its HP or
// without a boss; with stage_frame it paces the miss's dream decay. OR
// palette_changed into the later palette-show latch. GAME_OVER returns
// after the completed update.
PLAYER_UPDATE Player_Update(
    INPUT_FRAME input, uint16_t stage_frame, uint8_t boss_phase);

// Marks the boxes under the explosion during a miss, otherwise under the
// player's and the options' previous positions.
void Player_Invalidate(void);

// Draws the hero, flashing white on every fourth frame while invincible,
// and the options from shot level 2; during the miss, the explosion.
// Returns the GRCG color that the draw leaves: the options' last packet
// color, 15 after the white flash, or -1 when it sets none.
int16_t Player_Draw(uint16_t frame, bool scroll_active);
