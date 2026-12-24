#pragma once

// Loads what the Music Room draws: its background, track names and comments.

#include "th03/assets/loaders/font_assets.h"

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

// Loads Music Room pictures and resolves track names and comments at startup. A
// line of the overlay of MUSIC.TXT (core/text/text_overlay), keyed
// "<track>.<line>" from 0, replaces that comment line, even an empty one. A
// character that the font lacks shows as a blank fullwidth cell, with a warning
// (pc98/zun/glyphs).
RESULT MusicRoomAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    MUSIC_ROOM_ASSETS *out);
