#pragma once

#include "th10/anm.h"
#include "th10/frame_timer.h"

#include "core/base/result.h"

#include <stdint.h>

// Runs the side panel (score, high score, lives, power and faith with its
// gauge) and the frame around the play area, from g_Session.

#define GUI_SLOT 6 // front.anm
#define GUI_LOGO_SLOT 0x1c // the stage's logo ANM

typedef struct {
    // Follows g_Session->score.value: climbs by at least a 32nd of the
    // difference a frame, at most 580958, in units of ten points.
    int32_t displayed_score;
    int32_t score_velocity;
    // The high score of the last frame, tracked from frame 20 on.
    int32_t previous_high_score;
    FRAME_TIMER timer; // counts the frames since the stage loaded
    ANM_ID banner; // the extend or full power banner, 0 for none
} GUI;

extern const GUI *const g_Gui;

// Adds the update element (priority 24), which runs Gui_Update. Adding
// loads front.anm and the stage's logo ANM, sets up the panel from
// g_Session, and spawns the frame around the play area, the stage logo (a
// practice run spawns a caption instead), the first stage's caption before
// any extend or continue, and the difficulty caption on layer 15. A missing
// file fails the add.
RESULT Gui_Register(void);

// Steps the panel a frame: shows the lives, power and faith, and lets the
// score shown climb to the score, which raises the high score once past
// it and gives the extends that it reaches outside practice.
void Gui_Update(void);

// Removes the update element.
void Gui_Remove(void);

// Shows the full power banner in place of the last banner.
void Gui_ShowFullPowerBanner(void);
