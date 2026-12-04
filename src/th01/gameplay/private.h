#pragma once

#include "th01/boss/strategy.h"
#include "th01/game_manager.h"
#include "th01/invincibility.h"
#include "th01/palette.h"
#include "th01/player.h"
#include "th01/scene.h"
#include "th01/text.h"
#include "th01/vsync_irq.h"

// Shares the state of th01/game_manager between the files of its sequences.

// Runs one step of a sequence and returns whether the tick goes on.
typedef bool GAME_MANAGER_STEP(const INPUT_SAMPLE *raw, uint64_t host_tick);

typedef struct {
    // The sequence that runs; nullptr while a pushed scene holds gameplay
    // or once it switched away.
    GAME_MANAGER_STEP *step;
    // Held as the last tick ended, so the scene popped since took the edge.
    bool covered;
    VSYNC_WAIT wait;
    bool wait_for_shot;
    bool boss_stage;
    bool waiting;
    bool bgm_started;
    uint8_t animation_frame;
    PALETTE_FADE switch_fade;
    PLAYER_BOMB_CONTINUATION player_bomb;
    INVINCIBILITY invincibility;
} GAME_MANAGER;

extern GAME_MANAGER g_GameManager;
extern const GAMEPLAY_ASSETS *g_GameplayAssets;

// Returns the strategy of the boss of the stage, or nullptr without a boss.
const BOSS_STRATEGY *GameManager_Boss(void);

// Returns the loaded assets of the boss of the stage.
const void *GameManager_BossAssets(void);

// Fills route with the route selection assets and returns the boss context.
BOSS_CONTEXT GameManager_BossContext(
    ROUTE_SELECT_ASSETS *route, const INPUT_SAMPLE *raw, uint64_t host_tick);

// Calls call with the boss assets and a fresh context and returns its result.
bool GameManager_BossCall(
    bool (*call)(const void *assets, const BOSS_CONTEXT *ctx),
    const INPUT_SAMPLE *raw, uint64_t host_tick);

// Copies video page from to video page to.
void GameManager_CopyPage(int32_t from, int32_t to);

// Holds gameplay under scene, pushed at once.
void GameManager_Push(SCENE scene);

// Enters the stage start at its first step.
void GameplayStage_Begin(void);

// Runs one step of the stage start and returns whether the tick goes on.
bool GameplayStage_Step(const INPUT_SAMPLE *raw, uint64_t host_tick);

// Enters the life at its first step.
void GameplayLife_Begin(void);

// Runs one step of the life and returns whether the tick goes on.
bool GameplayLife_Step(const INPUT_SAMPLE *raw, uint64_t host_tick);

// Enters the life exit, which waits one VSync first.
void GameplayExit_Begin(void);

// Runs one step of the life exit and returns whether the tick goes on.
bool GameplayExit_Step(const INPUT_SAMPLE *raw, uint64_t host_tick);

// Records the ending and the high score and enters the wait before it.
void GameplayEnd_BeginVictory(void);

// Returns whether the palette blacks out for a program switch.
bool GameplayEnd_Switching(void);

// Runs one step of the end of the run or of the switch out, and returns
// whether the tick goes on.
bool GameplayEnd_Step(const INPUT_SAMPLE *raw, uint64_t host_tick);
