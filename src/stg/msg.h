#pragma once

#include "core/base/result.h"
#include "core/io/reader.h"

#include <stdint.h>

// Reads MSG dialogue scripts (data/msg*.dat): a script count, the offset
// of each script, then the instructions of each script, each its frame
// (u16), its opcode (u8), its argument size (u8) and its arguments.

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

// Holds one dialogue instruction. Opcodes 1, 2, 3, 5 and 8 use who: 0 is
// the player and 1 the boss, and opcode 5 takes 2 and 3 for the lines.
// index is the script or sprite of opcodes 1 and 2, the line of opcodes 3
// and 8, and the interrupt of opcode 5. value holds the argument of
// opcodes 4, 7, 13, 18 and 21. Opcodes 15 and 17 put the speaker in who
// and the sprites in sprites, opcode 17 only sprites[0]. removes_note marks a
// line that ScriptDiff_ApplyMsg replaced, for the drawing code to hide a shown
// translator note.
typedef struct {
    int32_t time;
    uint8_t opcode;
    int16_t who;
    int16_t index;
    int32_t value;
    int32_t sprites[MSG_PORTRAIT_COUNT];
    char *text; // the text of a line or nameplate instruction, in UTF-8
    bool removes_note;
} MSG_INSTR;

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
    bool song_stops; // a song of -1 stops the music
    int32_t side_count; // the portraits
    int32_t interrupt_count; // the portraits, then the lines
    uint8_t text_key; // each byte of a text is stored xor this
} MSG_LIMITS;

// Reads a dialogue file into out. Each script runs to its first opcode 0,
// 10 or 11. A header or an instruction past the file, fewer argument bytes
// than the opcode reads, an opcode above limits->last_op, a text without
// its NUL or not in CP932, and a side, a line or a song out of range fail
// and leave out empty.
RESULT Msg_Load(READER *reader, const MSG_LIMITS *limits, MSG_FILE *out);

void Msg_Free(MSG_FILE *file);

// Returns whether opcode stops a script: 0, 10 or 11.
bool Msg_IsFinalOp(uint8_t opcode);

// Returns whether opcode writes the speaker's next line, as the thcrap
// format that numbers lines by itself lists them: 16, 19 or 20.
bool Msg_IsAutoLineOp(uint8_t opcode);

// Returns whether opcode ends a box of such lines, as the same format lists
// them: 4 or 15.
bool Msg_IsAutoEndOp(uint8_t opcode);
