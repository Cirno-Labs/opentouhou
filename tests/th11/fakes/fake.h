#pragma once

// The state of the th11 module fakes (fakes/<module>.c). Each fake
// implements its module's whole header, records its calls here and reads
// its answers from here; a test clears the structs of the fakes it links
// before use.

#include "th11/bomb.h"
#include "th11/player/character.h"
#include "th11/replay.h"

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
} FAKE_PLAYER;

// Shows as g_Player; a test creates its movement and shots and sets its
// mode, flags and timers.
extern PLAYER fake_PlayerState;
extern FAKE_PLAYER fake_Player;

typedef struct {
    // Holds what Replay_GetRecordingStage returns.
    uint8_t *recording_stage;
    // Holds what Replay_GetReplayedStage returns.
    const uint8_t *replayed_stage;
} FAKE_REPLAY;

// Shows as g_Replay, which stays inactive.
extern REPLAY fake_ReplayState;
extern FAKE_REPLAY fake_Replay;
