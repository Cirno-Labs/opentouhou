#pragma once

// Holds the state that the parts of gameplay share and the helpers that
// read it.

#include "th01/assets/loaders/gameplay.h"
#include "th01/bosses/strategy.h"
#include "th01/display/palette.h"
#include "th01/display/text.h"
#include "th01/input.h"
#include "th01/invincibility.h"
#include "th01/player.h"
#include "th01/session.h"
#include "th01/wait.h"

// The run's state, which the parts of gameplay share.
typedef struct {
    VSYNC_WAIT wait;
    bool wait_for_shot;
    bool boss_stage;
    bool waiting;
    bool bgm_started;
    PALETTE_FADE switch_fade;
    PLAYER_BOMB_CONTINUATION player_bomb;
    INVINCIBILITY invincibility;
} GAMEPLAY;

extern GAMEPLAY g_Gameplay;
extern const GAMEPLAY_ASSETS *g_GameplayAssets;

// Returns the strategy of the boss of the stage, or nullptr without a boss.
const BOSS_STRATEGY *Gameplay_Boss(void);

// Returns the loaded assets of the boss of the stage.
const void *Gameplay_BossAssets(void);

// Returns the boss context.
BOSS_CONTEXT Gameplay_BossContext(const INPUT_SAMPLE *raw, uint64_t host_tick);

// Calls call with the boss assets and a fresh context and returns its result.
bool Gameplay_BossCall(
    bool (*call)(const void *assets, const BOSS_CONTEXT *ctx),
    const INPUT_SAMPLE *raw, uint64_t host_tick);

// Copies video page from to video page to.
void Gameplay_CopyPage(int32_t from, int32_t to);

// Returns the sprites of a boss stage or of an ordinary stage.
const PTN *Gameplay_StageSprites(void);

// Copies the score, the bombs and the pellet speed into the session.
void Gameplay_SyncSession(void);

// Senses the game input and sets the player hit on the quit key.
void Gameplay_Sense(const INPUT_SAMPLE *raw);

// Draws text in the menu font at left and top.
void Gameplay_Draw(
    const char *text, int32_t left, int32_t top, uint8_t color,
    GAME_TEXT_WEIGHT weight, bool clear);
