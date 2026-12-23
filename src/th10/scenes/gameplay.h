#pragma once

#include "th10/frame_timer.h"
#include "th10/scene.h"

// Runs a stage: loads it and its modules, counts its calcs on a float
// timer, drains faith and plays its music. So far the background, the
// player, the interface and the hints load: no enemies.

// Holds what the stage scene keeps while it runs.
typedef struct {
    // Counts the stage's calcs, as the original's game object's timer.
    FRAME_TIMER timer;
    // Holds how the run started, which a retry starts again.
    SCENE_EVENT_START_ARGS start;
    char replay_path[0x200]; // the replay being played
    // Holds that a next stage waits for the stage before it to give way, as
    // the original's game flag 0x800.
    bool switching;
    // Holds that the run started again from a retry, which shows no
    // difficulty caption, as the original's word 0x39c of its application
    // (0x004218d0).
    bool retried;
} GAMEPLAY;

extern const GAMEPLAY *const g_Gameplay;

// Runs the stage at calc priority 10. From its 30th calc on, outside demos,
// the menu button opens the pause, which freezes the stage. A player out of
// lives freezes it too, and the scene driver then opens the game over. A
// next stage starts at its
// 30th calc: until then, the stage before it fades out and its player and
// lasers play on, and the pause stays closed. Its begin loads the stage in
// sequence, as the original's loading thread does: a new game's counters,
// the replay's recording or playback, the background, the effects, the
// player, the interface and the hints, then the music. A replay's playback
// ends once the stage played all its inputs, which hands back to the title;
// the stage clear and the game over, which end it in the original, are not
// ported yet. A demo plays its replay under the title's music with
// front.anm's demo sign, which the interface shows in the original. It ends
// on a live button of BUTTONS_MASK_wake, as its inputs run out, or at calc
// 3000 after a fade out from calc 2940. A recorded run that ends in a clear
// stops its recording and keeps it for the replay save after the score
// entry.
extern const SCENE_STRATEGY g_SceneGameplay;

// Clears what the scene keeps, once as the program starts.
void Gameplay_Reset(void);
