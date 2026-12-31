#pragma once

#include "th11/scene.h"

// Owns the native pause, continue and game-over session and its two clocks.
// Borrows a real gameplay view until removal; scene strategies mark its
// overlay.

typedef enum {
    PAUSE_ENTRY_NORMAL,
    PAUSE_ENTRY_REPLAY_END,
    PAUSE_ENTRY_GAME_OVER,
    PAUSE_ENTRY_STAGE_CLEAR,
} PAUSE_ENTRY;

typedef enum : int32_t {
    PAUSE_RESULT_DEMO_RETURN = 2,
    PAUSE_RESULT_TITLE = 4,
    PAUSE_RESULT_RETRY = 10,
    PAUSE_RESULT_REPLAY_RETRY = 11,
    PAUSE_RESULT_CONTINUE = 14,
} PAUSE_RESULT;

typedef struct {
    // Uses 0x10 for auto-pause and 0x2000 for the demo return result.
    const uint32_t *runtime_flags;
    // Uses 0x10 for practice and 0x20 to block idle pause entry.
    const uint32_t *stage_flags;
    // Requires bit 2 for idle entry; may be nullptr when no state is active.
    const uint32_t *state_flags;
    // Holds 0 for live play or 1 for playback; other modes use replay menus.
    const int32_t *mode;
    // Counts Game calcs for the startup and stage-six music gates.
    const int32_t *frames;
    const int32_t *audio_state;
    // Mutate the owning Game; exit leaves continue and retry counters to Game.
    void (*set_paused)(bool paused);
    void (*set_audio_state)(int32_t state);
    void (*exit)(PAUSE_RESULT result);
} PAUSE_GAME;

extern const SCENE_STRATEGY g_ScenePause;
extern const SCENE_STRATEGY g_SceneGameOver;

// Validates the complete borrowed view before replacing an owner and its
// chains.
RESULT Pause_Register(const PAUSE_GAME *game);

// Removes owned resources, chains and hooks, without calling borrowed methods.
void Pause_Remove(void);

// Pushes a marker over gameplay, or dispatches the native replay shortcut.
RESULT Pause_Open(PAUSE_ENTRY entry);

// Samples the host date and selected score-row calendars outside ticks.
void Pause_UpdateDates(void);
