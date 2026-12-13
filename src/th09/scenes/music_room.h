#pragma once

#include "th09/scene.h"

#include "core/base/result.h"
#include "core/io/reader.h"

#include <stdint.h>

// Runs the music room, pushed over the title: the tunes of
// sprt/musiccmt.txt, ten at a time, and the comment of the tune that plays.

#define MUSIC_ROOM_TUNE_COUNT 0x20
#define MUSIC_ROOM_COMMENT_ROWS 7
#define MUSIC_ROOM_PATH_SIZE 0x40
#define MUSIC_ROOM_ROW_BYTES 0x42
// The bytes of a title that the list shows of a tune not heard yet.
#define MUSIC_ROOM_PREFIX_BYTES 5

typedef struct {
    char path[MUSIC_ROOM_PATH_SIZE]; // as the data names it, such as
                                     // "bgm/th09_01.mid"
    char title[MUSIC_ROOM_ROW_BYTES * 3]; // UTF-8
    char prefix[MUSIC_ROOM_PREFIX_BYTES * 3 + 1]; // UTF-8
    char comment[MUSIC_ROOM_COMMENT_ROWS][MUSIC_ROOM_ROW_BYTES * 3]; // UTF-8
} MUSIC_ROOM_TUNE;

// Runs the original main menu's state 12, and loads title/music00.png and
// sprt/musiccmt.txt. A file that fails to load quits, as the original's
// failure leaves the game in no scene.
//
// Up and down move the cursor through the titles, which the title's ANM
// shows; a tune that no game has played yet shows the first five bytes of
// its title and question marks. Confirm plays the tune at the cursor and
// shows its comment a row every two calcs, or a warning for one not heard.
// Focus fades the music out, quit pauses or resumes it and retry plays the
// tune again. Cancel returns to the title's Music Room entry.
extern const SCENE_STRATEGY g_SceneMusicRoom;

// Parses the tunes of reader into tunes and sets *count to their number.
// Each tune starts with a line "@path", then a title line and up to seven
// comment lines; blank lines between them do not count. Text that follows
// them belongs to no tune. Reports failure only when the reader fails.
//
// The original stores at most 32 tunes and writes longer fields past
// their buffers. The port stops at 32 tunes and cuts a field at its
// buffer: 63 bytes of a path and 65 of a title or a comment row.
RESULT MusicRoom_ReadComments(
    READER *reader, MUSIC_ROOM_TUNE tunes[MUSIC_ROOM_TUNE_COUNT],
    int32_t *count);
