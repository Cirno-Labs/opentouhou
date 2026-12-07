#pragma once

#include "th04/assets/loaders/fonts.h"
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
// 22 complete 800-byte tracks. Leaves out empty on failure; release the arena
// to discard partial allocations.
RESULT MusicRoom_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    MUSIC_ROOM_ASSETS *out);

// Resets retained track and polygon motion for a fresh OP process.
void MusicRoom_BeginProcess(void);
void MusicRoom_EndProcess(void);

// Borrows assets, clock and input until End. Preserves process-local track
// and polygon motion across visits. Requires an active music-room process
// and initialized sound, video, text RAM and palette.
void MusicRoom_Begin(
    const MUSIC_ROOM_ASSETS *assets, WAIT_CLOCK *clock, INPUT_FRAME *input);

// Drains ready work through the next original wait or completion. Preserves
// the control sample through comment animation and services no device clock.
// Loads no assets. Requires End on failure. Leaves the final blackout for
// the parent to restore OP1 and the main menu.
RESULT MusicRoom_Update(const INPUT_SAMPLE *sample, bool *complete);
void MusicRoom_End(void);
