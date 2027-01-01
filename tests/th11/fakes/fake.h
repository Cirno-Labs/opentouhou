#pragma once

// The state of the th11 module fakes (fakes/<module>.c). Each fake
// records its calls here and reads its answers from here. The stage
// scene's fakes also append a short name for each call to one log
// (fakes/log.c). A test clears the state of the fakes it links before use.

#include "th11/bomb.h"
#include "th11/player/character.h"
#include "th11/replay.h"
#include "th11/scenes/pause.h"

#include "core/math/vec.h"

#include <stdint.h>

typedef struct {
    // Holds what Bomb_CalcDamage returns.
    int32_t damage;
    int32_t damage_calls;
    // Holds the box size of the last Bomb_CalcDamage.
    VEC3 last_damage_size;
} FAKE_BOMB;

// Shows as g_Bomb; a test sets running to stand for a special.
extern BOMB fake_BombState;
extern FAKE_BOMB fake_Bomb;

typedef struct {
    // Holds what Player_CheckCircle returns.
    int32_t contact;
    int32_t circle_tests;
    // Holds the radius of the last Player_CheckCircle.
    float last_radius;
    // Counts the calls of Player_TakeHit.
    int32_t hits;
    // Holds the session's power at the last Player_StartGame.
    int32_t game_power;
} FAKE_PLAYER;

// Shows as g_Player; a test creates its movement and shots and sets its
// mode, flags and timers.
extern PLAYER fake_PlayerState;
extern FAKE_PLAYER fake_Player;

// Holds what Gui_IsMsgRunning returns.
extern bool fake_GuiMsgRunning;

// Holds what Gui_IsStageClearHeld returns, until Gui_EndStageClear.
extern bool fake_GuiStageClearHeld;

// Counts the calls of Gui_TickStageClear.
extern int32_t fake_GuiStageClearTicks;

// Counts the calls of Gui_UpdateLoading.
extern int32_t fake_GuiLoadingUpdates;

// Counts the calls of Gui_UpdateScore.
extern int32_t fake_GuiScoreUpdates;

// Counts the calls of BulletPool_Reset.
extern int32_t fake_BulletPoolResets;

// Counts the calls of Player_Update.
extern int32_t fake_PlayerUpdates;

// Holds the new_run of the last Gui_StartStage.
extern bool fake_GuiNewRun;

// Holds the practice of the last Gui_SetReplayPractice.
extern bool fake_GuiReplayPractice;

typedef struct {
    // Holds what Replay_GetRecordingStage returns.
    uint8_t *recording_stage;
    // Holds what Replay_GetReplayedStage returns.
    const uint8_t *replayed_stage;
} FAKE_REPLAY;

// Shows as g_Replay, which stays inactive.
extern REPLAY fake_ReplayState;
extern FAKE_REPLAY fake_Replay;

// Holds the sub that EnemyEcl_FindSub finds by any name.
#define FAKE_SUB 7

// Offsets the ANM slot that EnemyEcl_GetAnmSlot gives for each file.
#define FAKE_ANM_SLOT 20

// Bounds the call log's text, nul included.
#define FAKE_LOG_SIZE 2048

typedef struct {
    // Records the names of the calls, each followed by a space.
    char text[FAKE_LOG_SIZE];
    // Counts the chars of text before its nul.
    int32_t length;
    // Records the stage argument of the last Stage_Load.
    int32_t stage;
    // Keeps the view of the last Pause_Register.
    const PAUSE_GAME *pause_game;
    // Records the name of the last EnemyEcl_FindSub.
    const char *sub_name;
    // Records the sub of the last EnemyPool_Spawn.
    int32_t spawned_sub;
    // Records the slot of the last Gui_SetEnemyAnmSlot.
    int32_t enemy_anm_slot;
} FAKE_LOG;

extern FAKE_LOG g_FakeLog;

// Empties the call log and forgets its recorded arguments.
void Fake_Clear(void);

// Appends name and a space to the call log. A log too full for them fails
// the test.
void Fake_Log(const char *name);
