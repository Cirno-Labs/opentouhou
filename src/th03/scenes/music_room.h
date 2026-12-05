#pragma once

// Runs Music Room input, comments, page flips and polygon motion.

#include "th03/assets/loaders/fonts.h"
#include "th03/input.h"
#include "th03/scene.h"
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

// Loads Music Room pictures and resolves track names and comments at startup.
RESULT MusicRoom_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    MUSIC_ROOM_ASSETS *out);

// Resets the selected track and animation when the opening starts again.
void MusicRoom_Init(void);

// Runs the room from the title, keeping the last track and polygon motion
// between visits, then returns to the title.
extern const SCENE_STRATEGY g_SceneMusicRoom;
