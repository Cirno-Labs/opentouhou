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

// Loads MUSIC and resolves its titles and comments in the OP arena.
// Requires at least 22 complete 800-byte tracks. Leaves out empty on
// failure; release the arena to discard partial allocations.
RESULT MusicRoomAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    MUSIC_ROOM_ASSETS *out);
