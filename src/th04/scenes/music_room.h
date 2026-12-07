#pragma once

#include "th04/assets/loaders/fonts.h"
#include "th04/assets/loaders/music_room.h"
#include "th04/input.h"
#include "th04/scene.h"
#include "th04/wait.h"

#include "core/vfs.h"
#include "pc98/zun/pi.h"

// Resets retained track and polygon motion for a fresh OP process.
void MusicRoom_BeginProcess(void);
void MusicRoom_EndProcess(void);

// Borrows assets, clock and input until End. Preserves process-local track
// and polygon motion across visits. Requires an active music-room process
// and initialized sound, video, text RAM and palette.
void MusicRoom_Begin(
    const MUSIC_ROOM_ASSETS *assets, WAIT_CLOCK *clock, INPUT_FRAME *input);

// Drains ready work through the next original wait or completion. Preserves
// the control sample through comment animation and services no device clock.
// Loads no assets. Requires End on failure. Leaves the final blackout for
// the parent to restore OP1 and the main menu.
RESULT MusicRoom_Update(const INPUT_SAMPLE *sample, bool *complete);
void MusicRoom_End(void);

// Runs the music room on the shared input latch, then closes.
extern const SCENE_STRATEGY g_SceneMusicRoom;
