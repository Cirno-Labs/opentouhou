#pragma once

#include "th01/high_scores.h"
#include "th01/scene.h"
#include "th01/session.h"

typedef struct {
    uint32_t score;
    uint32_t highest_score;
    uint32_t random;
    uint32_t continues[4];
    uint32_t total;
    int32_t skill;
    int32_t group;
    int32_t level;
    int8_t extra_lives;
    uint8_t difficulty;
    SESSION_END route;
} END_RESULT;

extern const END_RESULT *const g_EndResult;

// Runs the story and its results screen until score registration.
extern const SCENE_STRATEGY g_SceneEnding;

// Clears ending history and stage after registration, retaining settings,
// live resources, route, random checkpoints and cached high score list leader.
void Ending_Clear(void);

// Starts the program switch after registration, fading the palette to black
// over sixteen VSyncs with the counters stopped.
void Ending_BeginSwitch(void);

// Advances the switch by one host tick. Returns true after the last step,
// when the switch to OP follows at once.
bool Ending_SwitchTick(void);

// Clears the state that the scene's init set up.
void Ending_Shutdown(void);
