#pragma once

#include "th095/frame_timer.h"
#include "th095/scene.h"

// Runs a scene of the photo game: counts its calcs on a float timer from
// the calc that the select gives way in, and stops them while a menu is
// open over it, once Aya's hit has failed it or after its last photo.

// Holds what the gameplay scene keeps while it runs.
typedef struct {
    // Counts the scene's calcs, from 1 in the calc that it begins.
    FRAME_TIMER timer;
    // Set 30 frames after the scene's last photo; the next calc stops.
    bool photos_done;
} GAMEPLAY;

extern const GAMEPLAY *const g_Gameplay;

// Runs the scene at calc priority 6 and counts down its time. Before each
// calc after the load it pushes the pause menu on the menu button, the
// failed menu once Aya's hit has failed the scene, or the result screen
// once its photos are done. A retry loads the scene again; the end
// removes the stage, Aya, the enemies and pause.anm, and stops the music
// unless a menu's retry restarts the run.
extern const SCENE_STRATEGY g_SceneGameplay;

// Starts a run of the session's scene and its replay, recording or
// playing the picked one, then loads the scene, its stage background,
// Aya's files, its enemies' ANM and ECL files and the menus' pause.anm,
// and adds the element that ends the load: one calc for each texture of
// the stage's and the enemies' ANM files and one more. After the load it
// adds the replay's inputs and the elements of the stage background, of
// Aya, of the enemies and of their bullets, lasers and items, which then
// run while the select fades out, and plays the scene's music unless a
// menu's retry restarted the run, which keeps the music that plays.
RESULT Gameplay_Load(void);
