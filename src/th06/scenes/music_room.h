#pragma once

#include "th06/scene.h"

#include "core/base/result.h"
#include "core/io/reader.h"

#include <stdint.h>

// Runs the music room: the list of tunes, ten at a time, with the comment
// of the tune that plays. Cancel returns to the title and leaves the tune
// playing; with the music setting off, nothing plays.

#define MUSIC_ROOM_TUNE_COUNT 0x20
#define MUSIC_ROOM_COMMENT_ROWS 8
#define MUSIC_ROOM_HALF_BYTES 0x20
#define MUSIC_ROOM_PATH_SIZE 0x40
#define MUSIC_ROOM_TITLE_BYTES 0x22

typedef struct {
    char path[MUSIC_ROOM_PATH_SIZE]; // as the data names it, such as
                                     // "bgm/th06_01.mid"
    char title[MUSIC_ROOM_TITLE_BYTES * 3]; // UTF-8
    // Holds the two halves of each comment row in UTF-8, 32 CP932 bytes
    // each. A half that does not convert is empty.
    char comment[MUSIC_ROOM_COMMENT_ROWS][2][MUSIC_ROOM_HALF_BYTES * 3 + 1];
} MUSIC_ROOM_TUNE;

// Runs the music room at calc priority 2 and draw priority 0, after
// loading its images and data/musiccmt.txt. Reports failure when a file
// fails to load.
extern const SCENE_STRATEGY g_SceneMusicRoom;

// Parses the tunes of reader into tunes and sets *count to their number.
// Reports failure only when the reader fails.
RESULT MusicRoom_ReadComments(
    READER *reader, MUSIC_ROOM_TUNE tunes[MUSIC_ROOM_TUNE_COUNT],
    int32_t *count);
