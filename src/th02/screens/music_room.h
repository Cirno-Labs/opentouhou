#pragma once

// The Music Room: the track list, its comments and the drifting polygons.

#include "th02/assets/fonts.h"
#include "th02/display/draw.h"
#include "th02/screens/title.h"

#define MUSIC_ROOM_TRACK_COUNT 15
#define MUSIC_ROOM_QUIT 16
#define MUSIC_ROOM_COMMENT_LINES 20
#define MUSIC_ROOM_BLUE_SIZE 32000
#define MUSIC_ROOM_COMMENT_BACKGROUND_SIZE 12800

typedef struct {
    TITLE_IMAGE background;
    FONTS_TEXT choices[MUSIC_ROOM_QUIT + 1];
    FONTS_TEXT comments[MUSIC_ROOM_TRACK_COUNT][MUSIC_ROOM_COMMENT_LINES];
} MUSIC_ROOM_ASSETS;

typedef struct {
    bool wait_frame;
    bool done;
} MUSIC_ROOM_EVENTS;

// Loads op3.pi, the track choices and the comments from music.txt.
RESULT MusicRoom_Load(
    VFS *files, const FONTS_GLYPH_LOADER *font, const ALLOCATOR *allocator,
    MUSIC_ROOM_ASSETS *assets);

// Resets the track, renderer and animation, once at startup.
void MusicRoom_Init(void);

// Resets the room's input state between visits, keeping the playing
// track.
void MusicRoom_Reset(void);

// Enters the room, clearing the input state and keeping the playing
// track and the renderer's animation.
void MusicRoom_Begin(const MUSIC_ROOM_ASSETS *assets, const TITLE_ASSETS *menu);

// Runs one frame for keys, which hold through the comments and the exit
// release, as in retail.
MUSIC_ROOM_EVENTS MusicRoom_Update(uint16_t keys);
