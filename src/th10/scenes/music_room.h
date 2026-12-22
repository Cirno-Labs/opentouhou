#pragma once

#include "th10/scene.h"

#include "core/base/result.h"
#include "core/io/reader.h"

#include <stdint.h>

// Runs the music room, pushed over the title: the tunes of musiccmt.txt,
// ten rows at a time, the comment of the tune that was chosen last and the
// tune that plays.

#define MUSIC_ROOM_TUNE_COUNT 20
#define MUSIC_ROOM_COMMENT_ROWS 8
#define MUSIC_ROOM_PATH_SIZE 0x40
#define MUSIC_ROOM_ROW_BYTES 0x42

typedef struct {
    char path[MUSIC_ROOM_PATH_SIZE]; // as the data names it, such as
                                     // "bgm/th10_01.wav"
    char title[MUSIC_ROOM_ROW_BYTES * 3]; // UTF-8
    char comment[MUSIC_ROOM_COMMENT_ROWS][MUSIC_ROOM_ROW_BYTES * 3]; // UTF-8
} MUSIC_ROOM_TUNE;

// Runs the music room at calc priority 6. A tune that no game has played
// yet shows its number and question marks for its title. Its comment shows
// when it is chosen, after a spoiler warning that a second confirm passes.
//
// Up and down move the cursor. Confirm stops the music and shows the
// warning for a tune not heard yet, and otherwise plays the tune at the
// cursor and shows its comment a row every other frame. Cancel returns to
// the title menu and plays the title music again. Without musiccmt.txt the
// room returns at once.
extern const SCENE_STRATEGY g_SceneMusicRoom;

// Parses the tunes of reader into tunes and sets *count to their number.
// Each tune is a line "@path", then a title line and eight comment lines;
// blank lines between them do not count, and every other line is skipped.
// A tune that the data ends in keeps its fields from the last full line.
// Reports failure only when the reader fails.
//
// The original stores at most 32 titles and writes longer fields past
// their buffers. The port stops at MUSIC_ROOM_TUNE_COUNT tunes, as many as
// the room has rows for, and cuts a field at its buffer: 63 bytes of a
// path and 65 of a title or a comment row.
RESULT MusicRoom_ReadComments(
    READER *reader, MUSIC_ROOM_TUNE tunes[MUSIC_ROOM_TUNE_COUNT],
    int32_t *count);
