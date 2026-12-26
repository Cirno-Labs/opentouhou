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

// Runs the music room, which loads title/music00.png and sprt/musiccmt.txt.
// A file that fails to load quits.
extern const SCENE_STRATEGY g_SceneMusicRoom;

// Parses the tunes of reader into tunes and sets *count to their number,
// at most 32. Reports failure only when the reader fails.
RESULT MusicRoom_ReadComments(
    READER *reader, MUSIC_ROOM_TUNE tunes[MUSIC_ROOM_TUNE_COUNT],
    int32_t *count);
