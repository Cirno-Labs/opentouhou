#pragma once

#include "th08/scene.h"

#include "core/base/result.h"
#include "core/io/reader.h"

#include <stdint.h>

// Runs the music room: the tunes of sprt/musiccmt.txt, ten at a time, the
// comment of the tune at the cursor and the tune that plays.

#define MUSIC_ROOM_TUNE_COUNT 0x1f
#define MUSIC_ROOM_COMMENT_ROWS 7
#define MUSIC_ROOM_PATH_SIZE 0x40
#define MUSIC_ROOM_ROW_BYTES 0x42

typedef struct {
    char path[MUSIC_ROOM_PATH_SIZE]; // as the data names it, such as
                                     // "bgm/th08_01.mid"
    char title[MUSIC_ROOM_ROW_BYTES * 3]; // UTF-8
    char comment[MUSIC_ROOM_COMMENT_ROWS][MUSIC_ROOM_ROW_BYTES * 3]; // UTF-8
} MUSIC_ROOM_TUNE;

// Runs the music room at calc priority 4 and draw priority 3, and loads
// its images and sprt/musiccmt.txt. Reports failure when a file fails to
// load. A tune that no game has played yet shows a row of question marks
// for its title and a warning for its comment, unless it plays.
//
// Up and down move the cursor and show the comment of the tune there a
// row a frame. Confirm plays the tune at the cursor through th08/sound,
// which plays nothing while the music setting is off, skip fades the
// music out, and retry plays the tune again. Cancel returns to the title
// and leaves the tune playing.
extern const SCENE_STRATEGY g_SceneMusicRoom;

// Parses the tunes of reader into tunes and sets *count to their number.
// Each tune starts with a line "@path", then a title line and up to seven
// comment lines; blank lines between them do not count. Text that follows
// them belongs to no tune. Reports failure only when the reader fails.
//
// The original stores at most 31 titles and writes longer fields past
// their buffers. The port stops at 31 tunes and cuts a field at its
// buffer: 63 bytes of a path and 65 of a title or a comment row.
RESULT MusicRoom_ReadComments(
    READER *reader, MUSIC_ROOM_TUNE tunes[MUSIC_ROOM_TUNE_COUNT],
    int32_t *count);
