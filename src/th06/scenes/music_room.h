#pragma once

#include "th06/scene.h"

#include "core/base/result.h"
#include "core/io/reader.h"

#include <stdint.h>

// Runs the music room: the list of tunes, ten at a time, with the comment
// of the tune that plays. Confirm plays the tune at the cursor through
// th06/sound, which plays nothing while the music setting is off. Cancel
// returns to the title and leaves the tune playing.
//
// The tunes come from data/musiccmt.txt. Each tune starts
// with a line "@path", then a title line and comment lines. The original
// takes the line break after the title as the first comment row, so the
// first row is always empty and the next seven lines fill the others.
// Text that follows them belongs to no tune.
//
// The music room shows each comment row in two halves of 32 CP932 bytes,
// the second only when the row is longer than 32 bytes. The halves are
// split by bytes, before the conversion to UTF-8, as the original splits
// them. A half that does not convert, such as one that splits a
// two-byte code, is empty. A half that is valid UTF-8, as a file from a patch
// can hold, loads as UTF-8.
//
// The original stores at most 32 tunes and writes longer fields past their
// buffers. The port stops at 32 tunes and cuts a field at its buffer: 63
// bytes of a path, 33 of a title and 65 of a comment row.

#define MUSIC_ROOM_TUNE_COUNT 0x20
#define MUSIC_ROOM_COMMENT_ROWS 8
#define MUSIC_ROOM_HALF_BYTES 0x20
#define MUSIC_ROOM_PATH_SIZE 0x40
#define MUSIC_ROOM_TITLE_BYTES 0x22

typedef struct {
    char path[MUSIC_ROOM_PATH_SIZE]; // as the data names it, such as
                                     // "bgm/th06_01.mid"
    char title[MUSIC_ROOM_TITLE_BYTES * 3]; // UTF-8
    // Holds the two halves of each comment row in UTF-8.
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
