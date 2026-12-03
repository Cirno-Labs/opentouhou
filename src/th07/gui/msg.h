#pragma once

#include "core/base/result.h"
#include "core/io/reader.h"
#include "stg/script_diff.h"

#include <stdint.h>

#define GUI_MSG_SIDE_COUNT 2 // the player and the boss
#define GUI_MSG_LINE_COUNT 2

typedef enum {
    GUI_MSG_OP_END = 0,
    GUI_MSG_OP_PORTRAIT_SCRIPT = 1,
    GUI_MSG_OP_PORTRAIT_SPRITE = 2,
    GUI_MSG_OP_LINE = 3,
    GUI_MSG_OP_WAIT = 4,
    GUI_MSG_OP_INTERRUPT = 5,
    GUI_MSG_OP_RELEASE_TIMELINE = 6,
    GUI_MSG_OP_SONG = 7,
    GUI_MSG_OP_NAMEPLATE = 8,
    GUI_MSG_OP_STAGE_CLEAR = 9,
    GUI_MSG_OP_HALT = 10,
    GUI_MSG_OP_NEXT_SCENE = 11,
    GUI_MSG_OP_FADE_OUT_MUSIC = 12,
    GUI_MSG_OP_SKIPPABLE = 13,
    GUI_MSG_OP_FADE_OUT_SCREEN = 14,
} GUI_MSG_OP;

// MSG_INSTR and MSG_SCRIPT (stg/script_diff.h) hold a dialogue instruction
// and script. Opcodes 1, 2, 3, 5 and 8 use who: 0 is the player and 1
// the boss, and opcode 5 takes 2 and 3 for the lines. index is the
// script or sprite of opcodes 1 and 2, the line of opcodes 3 and 8, and
// the interrupt of opcode 5. value holds the argument of opcodes 4, 7
// and 13.

typedef struct {
    MSG_SCRIPT *scripts;
    int32_t count;
} GUI_MSG_FILE;

// Reads a dialogue file into out. Each script runs to its first opcode 0,
// 10 or 11. A header or an instruction past the file, fewer argument bytes
// than the opcode reads, an opcode above 14, a text without its NUL or not
// in CP932, and a side, a line or a song out of range fail and leave out
// empty.
RESULT Gui_ReadMsg(READER *reader, GUI_MSG_FILE *out);
void Gui_FreeMsg(GUI_MSG_FILE *file);

// Returns whether opcode stops a script: 0, 10 or 11.
bool Gui_IsFinalMsgOp(uint8_t opcode);
