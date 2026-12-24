#pragma once

#include "th04/assets/loaders/font_assets.h"
#include "th04/input.h"
#include "th04/wait.h"

#include "core/vfs.h"
#include "pc98/zun/pi.h"

#define MUSIC_ROOM_TRACK_COUNT 22

#define MUSIC_ROOM_QUIT 23

#define MUSIC_ROOM_COMMENT_LINES 20

typedef struct {
    PI_IMAGE background;
    FONTS_TEXT choices[MUSIC_ROOM_QUIT + 1];
    FONTS_TEXT comments[MUSIC_ROOM_TRACK_COUNT][MUSIC_ROOM_COMMENT_LINES];
} MUSIC_ROOM_ASSETS;

// Loads MUSIC and resolves compiled titles and all comments in the OP arena.
// Truncates each 40-byte comment line at byte 38 before CP932 conversion.
// Skips semicolon-prefixed comment lines except the title. Requires at least
// 22 complete 800-byte tracks. A line of the overlay of op/_music.txt
// (core/text/text_overlay), keyed "<track>.<line>" from 0, replaces that
// comment line, even an empty or skipped one; a character that the font
// lacks shows as a blank fullwidth cell, with a warning
// (pc98/zun/glyphs). Leaves out empty on failure;
// release the arena to discard partial allocations.
RESULT MusicRoomAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    MUSIC_ROOM_ASSETS *out);
