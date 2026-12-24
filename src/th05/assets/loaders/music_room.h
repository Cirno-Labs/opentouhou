#pragma once

#include "th05/assets/loaders/font_assets.h"

#include "core/vfs.h"
#include "pc98/zun/pi.h"

// The music room's tracks of all five games, from TH01's arrangements to
// th05's own, with their titles and comments.

#define MUSIC_ROOM_GAMES 5

#define MUSIC_ROOM_TRACKS_MAX 28

// A title line, then nine comment lines.
#define MUSIC_ROOM_COMMENT_LINES 10

typedef struct {
    PI_IMAGE background;
    uint8_t track_counts[MUSIC_ROOM_GAMES];
    // The game's name above its list.
    FONTS_TEXT games[MUSIC_ROOM_GAMES];
    // The arrows above and below the list.
    FONTS_TEXT up;
    FONTS_TEXT down;
    // A game's tracks, then the row that leaves the room.
    FONTS_TEXT choices[MUSIC_ROOM_GAMES][MUSIC_ROOM_TRACKS_MAX + 1];
    // Comment lines that start with a semicolon stay empty.
    FONTS_TEXT comments[MUSIC_ROOM_GAMES][MUSIC_ROOM_TRACKS_MAX]
                       [MUSIC_ROOM_COMMENT_LINES];
} MUSIC_ROOM_ASSETS;

// Loads MUSIC and resolves the compiled titles and the comments of
// music/_MUSIC0.TXT to _MUSIC4.TXT in the OP arena. Truncates each 40-byte
// comment line at byte 38 before CP932 conversion. Requires a complete 400-byte
// entry for every track. A line of the overlay of each file
// (core/text/text_overlay), keyed "<track>.<line>" from 0, replaces that
// comment line, even an empty or skipped one. A character that the font lacks
// shows as a blank fullwidth cell, with a warning (pc98/zun/glyphs). Leaves out
// empty on failure; release the arena to discard partial allocations.
RESULT MusicRoomAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    MUSIC_ROOM_ASSETS *out);
