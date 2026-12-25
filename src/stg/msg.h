#pragma once

#include "core/base/result.h"
#include "core/io/reader.h"
#include "core/io/writer.h"

#include <stdint.h>

// Reads and writes MSG dialogue scripts (data/msg*.dat). A file holds the
// offset of each script, then the instructions of each script.

#define MSG_SIDE_COUNT 2 // the player and the boss
#define MSG_LINE_COUNT 2
#define MSG_PORTRAIT_COUNT 4 // the most portraits that opcode 15 sets

typedef enum {
    MSG_OP_END = 0,
    MSG_OP_PORTRAIT_SCRIPT = 1,
    MSG_OP_PORTRAIT_SPRITE = 2,
    MSG_OP_LINE = 3,
    MSG_OP_WAIT = 4,
    MSG_OP_INTERRUPT = 5,
    MSG_OP_RELEASE_TIMELINE = 6,
    MSG_OP_SONG = 7,
    MSG_OP_NAMEPLATE = 8,
    MSG_OP_STAGE_CLEAR = 9,
    MSG_OP_HALT = 10,
    MSG_OP_NEXT_SCENE = 11,
    MSG_OP_FADE_OUT_MUSIC = 12,
    MSG_OP_SKIPPABLE = 13,
    MSG_OP_FADE_OUT_SCREEN = 14,
    MSG_OP_SPEAKER = 15, // a portrait speaks; sets the sprite of each
    MSG_OP_TEXT = 16, // the speaker's next line
    MSG_OP_SPEAKER_SPRITE = 17, // a portrait speaks; sets its sprite
    MSG_OP_TEXT_BOX = 18,
    MSG_OP_FIRST_CHOICE = 19,
    MSG_OP_SECOND_CHOICE = 20,
    MSG_OP_CHOOSE = 21, // waits for the player to pick a choice line
    MSG_OP_START_CHOICE = 22, // starts the script of the picked choice
} MSG_OP;

// Holds one dialogue instruction.
typedef struct {
    int32_t time;
    uint8_t opcode;

    // Holds the side for opcodes 1, 2, 3, 5 and 8: 0 is the player and 1
    // the boss. Opcode 5 also takes 2 and 3 for the lines. Opcodes 15 and
    // 17 put the speaker here.
    int16_t who;

    // Holds the script or sprite of opcodes 1 and 2, the line of opcodes 3
    // and 8, or the interrupt of opcode 5.
    int16_t index;

    // The argument of opcodes 4, 7, 13, 18 and 21.
    int32_t value;

    // The sprites of opcode 15, or only sprites[0] for opcode 17.
    int32_t sprites[MSG_PORTRAIT_COUNT];

    // The text of a line or nameplate instruction, in UTF-8.
    char *text;

    // Set when the text started with MSG_REMOVES_NOTE, which hides a shown
    // translator note.
    bool removes_note;
} MSG_INSTR;

// Starts a text that hides the shown translator note.
#define MSG_REMOVES_NOTE '\x15'

typedef struct {
    MSG_INSTR *instrs;
    int32_t count;
} MSG_SCRIPT;

typedef struct {
    MSG_SCRIPT *scripts;
    int32_t count;
} MSG_FILE;

// What a game's scripts may use and how its texts are stored.
typedef struct {
    uint8_t last_op;
    int32_t song_count;

    // Whether a song of -1 stops the music.
    bool song_stops;

    int32_t side_count;

    // The portraits, then the lines.
    int32_t interrupt_count;

    // Each byte of a text is stored xored with this.
    uint8_t text_key;
} MSG_LIMITS;

// Reads a dialogue file into out. Each script runs to its first opcode 0,
// 10 or 11. A malformed file or a value out of range fails the read and
// leaves out empty. A text that fills 255 argument bytes without a NUL runs
// on to its NUL.
RESULT Msg_Load(READER *reader, const MSG_LIMITS *limits, MSG_FILE *out);

// Writes file in the format that Msg_Load reads with limits, of which only
// text_key counts. The bytes that Msg_Load skips are dropped; the retail
// files hold 0 there.
void Msg_Write(const MSG_FILE *file, const MSG_LIMITS *limits, WRITER *writer);

void Msg_Free(MSG_FILE *file);

// Returns whether opcode stops a script: 0, 10 or 11.
bool Msg_IsFinalOp(uint8_t opcode);
