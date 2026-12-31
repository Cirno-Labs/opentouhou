#pragma once

#include "th11/scene_strategy.h"

#include "core/scene.h"

// Owns the scene routes and runs their driver on the calculation chain.
// Title menus are pushed; a launched run replaces the complete stack.

enum SCENE : int32_t {
    SCENE_TITLE = 1,
    SCENE_SELECT,
    SCENE_OPTIONS,
    SCENE_MUSIC_ROOM,
    SCENE_REPLAYS,
    SCENE_SCORES,
    SCENE_GAMEPLAY,
    SCENE_SCORE_ENTRY,
    SCENE_REPLAY_SAVE,
    SCENE_ENDING,
    SCENE_PAUSE,
    SCENE_GAME_OVER,
    SCENE_COUNT,
};

enum SCENE_EVENT : int32_t {
    SCENE_EVENT_OPEN_SELECT,
    SCENE_EVENT_OPEN_OPTIONS,
    SCENE_EVENT_OPEN_MUSIC_ROOM,
    SCENE_EVENT_OPEN_REPLAYS,
    SCENE_EVENT_OPEN_SCORES,
    SCENE_EVENT_DONE,
    SCENE_EVENT_START,
    SCENE_EVENT_SHUTDOWN,
    SCENE_EVENT_RESET,
    SCENE_EVENT_ENTER_NAME,
    SCENE_EVENT_OPEN_REPLAY_SAVE,
    SCENE_EVENT_OPEN_ENDING,
    SCENE_EVENT_OPEN_PAUSE,
    SCENE_EVENT_OPEN_GAME_OVER,
    SCENE_EVENT_RESUME_GAME,
};

typedef enum : int32_t {
    SCENE_EVENT_START_GAME,
    SCENE_EVENT_START_REPLAY,
    SCENE_EVENT_START_DEMO,
} SCENE_EVENT_START_KIND;

typedef struct {
    SCENE_EVENT_START_KIND kind;
    // Holds stage 1..6 or 7 for Extra; replays retain their codec slot.
    int32_t stage;
    int32_t character;
    int32_t partner;
    int32_t difficulty;
    bool practice;
    int32_t practice_shortcut;
    char replay_path[0x200];
} SCENE_EVENT_START_ARGS;

extern const SCENE_FLOW g_SceneFlow;

// Registers the scene driver; Loading_Register must complete before ticking.
RESULT Scene_Register(void);
