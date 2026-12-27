#pragma once

#include "th095/frame_timer.h"
#include "th095/scene.h"

// Runs a scene of the photo game: counts its calcs on a float timer from
// the calc that the select gives way in, and stops them, holding the scene,
// once Aya's hit has failed it.

// Holds the enmNN.anm of the session's scene, whose sprites its enemies
// show.
#define GAMEPLAY_ENEMY_ANM_SLOT 8

// Holds what the gameplay scene keeps while it runs.
typedef struct {
    // Counts the scene's calcs, from 1 in the calc that it begins.
    FRAME_TIMER timer;
} GAMEPLAY;

extern const GAMEPLAY *const g_Gameplay;

// Runs the scene at calc priority 6 and counts down its time; its end
// removes the stage and Aya and frees the enemies' ANM file.
extern const SCENE_STRATEGY g_SceneGameplay;

// Loads the session's scene, its stage background, Aya's files and its
// enemies' ANM file, and adds the element that ends the load: one calc
// for each texture of the stage's and the enemies' ANM files and one more.
// After the load it adds the elements of the stage background and of Aya,
// which then run while the select fades out.
RESULT Gameplay_Load(void);
