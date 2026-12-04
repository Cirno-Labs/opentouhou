#pragma once

// The Music Room: the track list, its comments and the drifting polygons.

#include "th02/assets/fonts.h"
#include "th02/assets/pictures.h"
#include "th02/scene.h"

#define MUSIC_ROOM_TRACK_COUNT 15
#define MUSIC_ROOM_QUIT 16
#define MUSIC_ROOM_COMMENT_LINES 20

typedef struct {
    PICTURE background;
    FONTS_TEXT choices[MUSIC_ROOM_QUIT + 1];
    FONTS_TEXT comments[MUSIC_ROOM_TRACK_COUNT][MUSIC_ROOM_COMMENT_LINES];
} MUSIC_ROOM_ASSETS;

// Loads op3.pi, the track choices and the comments from music.txt.
RESULT MusicRoom_Load(
    VFS *files, const FONTS_GLYPH_LOADER *font, const ALLOCATOR *allocator,
    MUSIC_ROOM_ASSETS *assets);

// Resets the playing track and the polygons, which outlive each visit.
void MusicRoom_Init(void);

// Runs the room over the title's menu, then begins the title again.
extern const SCENE_STRATEGY g_SceneMusicRoom;
