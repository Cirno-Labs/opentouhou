#pragma once

#include "th04/assets/loaders/staff_roll.h"
#include "th04/scene.h"
#include "th04/wait.h"

#include "core/vfs.h"

// Borrows assets and the MAINE clock until End. Requires active audio
// and initialized graphics and palette. Polls no input.
void StaffRoll_Begin(const STAFF_ROLL_ASSETS *assets, WAIT_CLOCK *clock);

// Drains ready work through the next source wait or completion. Preserves
// inherited dissolve counters and freed-slot dimensions. Skips only source
// reads outside each 32000-byte snapshot plane, preserving destination bits.
// Services no device clock. Failure retains preceding effects; End is required.
RESULT StaffRoll_Update(bool *complete);
void StaffRoll_End(void);

// Runs the staff roll, then opens the verdict.
extern const SCENE_STRATEGY g_SceneStaffRoll;
