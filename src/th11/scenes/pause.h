#pragma once

#include "th11/scene.h"

// Runs the pause menu and the game over menu over gameplay, with the
// continue and the retry. Reads and changes gameplay through a PAUSE_GAME.

// Names why the menu over gameplay opens.
typedef enum {
    PAUSE_ENTRY_NORMAL,
    PAUSE_ENTRY_REPLAY_END,
    PAUSE_ENTRY_GAME_OVER,
    PAUSE_ENTRY_STAGE_CLEAR,
} PAUSE_ENTRY;

// Names how the player leaves the menu, as PAUSE_GAME's exit takes it.
typedef enum : int32_t {
    PAUSE_RESULT_DEMO_RETURN = 2,
    PAUSE_RESULT_TITLE = 4,
    PAUSE_RESULT_RETRY = 10,
    PAUSE_RESULT_REPLAY_RETRY = 11,
    PAUSE_RESULT_CONTINUE = 14,
} PAUSE_RESULT;

// Holds what the pause reads from gameplay and the calls that change it.
typedef struct {
    // Points to gameplay's runtime flags.
    const uint32_t *runtime_flags;
    // Points to gameplay's stage flags.
    const uint32_t *stage_flags;
    // Points to gameplay's state flags, or is nullptr while no state runs.
    const uint32_t *state_flags;
    // Points to 0 in live play and 1 in replay playback.
    const int32_t *mode;
    // Points to gameplay's calc count.
    const int32_t *frames;
    // Points to gameplay's audio state, which the menu sets and restores.
    const int32_t *audio_state;
    // Pauses or resumes gameplay.
    void (*set_paused)(bool paused);
    // Sets gameplay's audio state.
    void (*set_audio_state)(int32_t state);
    // Leaves the menu with result. Gameplay counts the continues and the
    // retries.
    void (*exit)(PAUSE_RESULT result);
} PAUSE_GAME;

// Marks the pause menu over gameplay on the scene stack.
extern const SCENE_STRATEGY g_ScenePause;

// Marks the game over menu over gameplay on the scene stack.
extern const SCENE_STRATEGY g_SceneGameOver;

// Binds the pause to game, which must outlive it, and adds its calc
// (priority 9) and draw (priority 58) elements. Replaces an earlier
// binding. Reports failure when a member of game is nullptr, except
// state_flags.
RESULT Pause_Register(const PAUSE_GAME *game);

// Closes an open menu, and removes the elements and the bound game. Calls
// none of the game's functions.
void Pause_Remove(void);

// Opens the menu for entry over gameplay: the pause menu for NORMAL and
// REPLAY_END, else the game over menu. Reports failure unless gameplay is
// the top scene.
RESULT Pause_Open(PAUSE_ENTRY entry);

// Reads the date from the host clock, outside game ticks, for the score
// rows that the menu shows.
void Pause_UpdateDates(void);
