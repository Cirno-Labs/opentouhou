#pragma once

// The Music Room: the track list, its comments and the drifting polygons.

#include "th02/assets/loaders/fonts.h"
#include "th02/assets/loaders/pictures.h"
#include "th02/scene.h"

#define MUSIC_ROOM_TRACK_COUNT 15
#define MUSIC_ROOM_QUIT 16
#define MUSIC_ROOM_COMMENT_LINES 20

typedef struct {
    PICTURE background;
    FONTS_TEXT choices[MUSIC_ROOM_QUIT + 1];
    FONTS_TEXT comments[MUSIC_ROOM_TRACK_COUNT][MUSIC_ROOM_COMMENT_LINES];
} MUSIC_ROOM_ASSETS;

// Runs the room over the title's menu, then begins the title again.
extern const SCENE_STRATEGY g_SceneMusicRoom;
