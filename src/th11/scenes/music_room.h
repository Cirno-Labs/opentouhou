#pragma once

#include "th11/scene.h"

// Runs the music room, pushed over the title: the tunes of musiccmt.txt,
// their comments and the tune that plays.

// Runs the music room at calc priority 6. Cancel returns to the title
// menu.
extern const SCENE_STRATEGY g_SceneMusicRoom;

// Loads the tunes of musiccmt.txt, outside game ticks. When the file is
// missing or malformed, the music room has no tunes.
RESULT MusicRoom_Load(void);

// Frees the tunes that MusicRoom_Load loaded.
void MusicRoom_Free(void);

// Clears the room's cursor and animations, and keeps the loaded tunes.
void MusicRoom_Reset(void);
