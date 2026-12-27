#pragma once

#include "th095/scene.h"

#include "core/base/result.h"
#include "core/io/reader.h"

#include <stdint.h>

// Runs the music room, pushed over the title: the tunes of musiccmt.txt,
// the comment of the tune that was chosen and the tune that plays.

#define MUSIC_ROOM_TUNE_COUNT 32
#define MUSIC_ROOM_COMMENT_ROWS 8
#define MUSIC_ROOM_PATH_SIZE 0x40
#define MUSIC_ROOM_ROW_BYTES 0x40

typedef struct {
    // As the data names it, such as "bgm/th095_01.wav".
    char path[MUSIC_ROOM_PATH_SIZE];
    char title[MUSIC_ROOM_ROW_BYTES * 3]; // UTF-8
    char comment[MUSIC_ROOM_COMMENT_ROWS][MUSIC_ROOM_ROW_BYTES * 3]; // UTF-8
} MUSIC_ROOM_TUNE;

// Runs the music room at calc priority 4: confirm plays the selected tune
// and shows its comment, cancel returns to the title menu, whose tune plays
// again. Without musiccmt.txt the room returns at once.
extern const SCENE_STRATEGY g_SceneMusicRoom;

// Parses the tunes of reader into tunes and sets *count to their number,
// at most MUSIC_ROOM_TUNE_COUNT. Cuts a field at its buffer. Reports
// failure only when the reader fails.
RESULT MusicRoom_ReadComments(
    READER *reader, MUSIC_ROOM_TUNE tunes[MUSIC_ROOM_TUNE_COUNT],
    int32_t *count);
