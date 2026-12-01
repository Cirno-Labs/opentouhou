#pragma once

// Owns Music Room input, comments, page flips and polygon motion.

#include "th03/assets/fonts.h"
#include "th03/input.h"
#include "th03/wait.h"

#include "core/vfs.h"
#include "pc98/zun/pi.h"

#define MUSIC_ROOM_TRACK_COUNT 19
#define MUSIC_ROOM_QUIT 20
#define MUSIC_ROOM_COMMENT_LINES 20

typedef struct {
    PI_IMAGE background;
    FONTS_TEXT choices[MUSIC_ROOM_QUIT + 1];
    FONTS_TEXT comments[MUSIC_ROOM_TRACK_COUNT][MUSIC_ROOM_COMMENT_LINES];
} MUSIC_ROOM_ASSETS;

typedef struct {
    bool sensed;
    bool complete;
} MUSIC_ROOM_EVENTS;

// Loads Music Room pictures and resolves track names and comments at startup.
RESULT MusicRoom_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    MUSIC_ROOM_ASSETS *out);

// Resets the retained track and animation at an opening-process boundary.
void MusicRoom_Init(void);

// Enters the room while retaining the last track and polygon motion.
void MusicRoom_Begin(const MUSIC_ROOM_ASSETS *assets, WAIT_CLOCK *clock);
MUSIC_ROOM_EVENTS MusicRoom_Update(const INPUT_FRAME *input);
