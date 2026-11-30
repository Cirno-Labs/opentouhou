#pragma once

// Owns Music Room input, comments, page flips and polygon motion.

#include "th03/assets/music_room.h"
#include "th03/input.h"
#include "th03/wait.h"

typedef struct {
    bool sensed;
    bool complete;
} MUSIC_ROOM_EVENTS;

// Resets the retained track and animation at an opening-process boundary.
void MusicRoom_Init(void);

// Enters the room while retaining the last track and polygon motion.
void MusicRoom_Begin(const MUSIC_ROOM_ASSETS *assets, WAIT_CLOCK *clock);
MUSIC_ROOM_EVENTS MusicRoom_Update(const INPUT_FRAME *input);
