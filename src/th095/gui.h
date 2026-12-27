#pragma once

#include "core/base/result.h"

#include <stdint.h>

// Runs the interface around the play area: the frame and its side panels,
// the title of the scene's music, the scene's timer and the rows of text
// at the top: the high score, the score, the photos and the scene.

// Loads front.anm.
RESULT Gui_Load(void);

// Spawns the frame around the play area and the title of the scene's
// music, or the frame's restart in a restarted run (g_Session), starts the
// timer's sprites, and adds the update element (calc priority 17), which steps
// the timer from g_Session, the timer's draw element (draw priority 20) and the
// text rows' draw element (draw priority 2).
RESULT Gui_Register(void);

// Removes the elements and every sprite of front.anm.
void Gui_Remove(void);
