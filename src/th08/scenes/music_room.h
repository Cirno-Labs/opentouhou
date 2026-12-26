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
// load. Cancel returns to the title and leaves the tune playing.
extern const SCENE_STRATEGY g_SceneMusicRoom;

// Parses the tunes of reader into tunes and sets *count to their number.
// Reports failure only when the reader fails.
RESULT MusicRoom_ReadComments(
    READER *reader, MUSIC_ROOM_TUNE tunes[MUSIC_ROOM_TUNE_COUNT],
    int32_t *count);
