#pragma once

#include "th10/scene.h"

#include "core/base/result.h"

#include <stdint.h>

// Runs the ending of the e*.msg scripts and, after a good one, the staff
// roll of staff.msg: pictures, text lines, music and fades.

// Names the ending's own opcodes.
typedef enum : uint8_t {
    ENDING_OP_END = 0,
    ENDING_OP_TEXT = 3, // the next of the five lines
    ENDING_OP_CLEAR_TEXT = 4,
    ENDING_OP_WAIT = 5, // for a button or args[0] frames, or 999 below 0
    ENDING_OP_WAIT_PAGE = 6, // as 5, then the next line is the first
    ENDING_OP_LOAD_ANM = 7, // text into slot args[0] of the ending's four
    ENDING_OP_SPRITE = 8, // sprite args[0]: script args[2] of slot args[1]
    ENDING_OP_TEXT_COLOR = 9, // 0xRRGGBB
    ENDING_OP_MUSIC = 10, // text
    ENDING_OP_FADE_OUT_MUSIC = 11, // and ends the skip button's skipping
    ENDING_OP_NEXT_SCRIPT = 12, // text, the staff roll
    ENDING_OP_FADE_IN = 13, // over args[0] frames
    ENDING_OP_FADE_OUT = 14,
    ENDING_OP_SPRITE_NORMAL = 15, // as 8, on Normal only
    ENDING_OP_SPRITE_HARD = 16,
    ENDING_OP_SPRITE_LUNATIC = 17,
    ENDING_OP_COUNT = 18,
} ENDING_OP;

// Counts the int arguments that an instruction keeps.
#define ENDING_ARG_COUNT 3

// Holds one instruction. text holds, in UTF-8, the line of opcode 3 and
// the path of opcodes 7, 10 and 12; nullptr for the others.
typedef struct {
    int32_t time;
    ENDING_OP opcode;
    int32_t args[ENDING_ARG_COUNT];
    char *text;
} ENDING_INSTR;

typedef struct {
    ENDING_INSTR *instrs;
    int32_t count;
} ENDING_SCRIPT;

// Counts the endings: the bad one of each shot, then the good one.
#define ENDING_COUNT 12

// By ending number: the shot's number (character * SHOT_TYPE_COUNT +
// shot type), plus CHARACTER_COUNT * SHOT_TYPE_COUNT for the good ending.
extern const char *const g_EndingPaths[ENDING_COUNT];

// Runs the ending of g_Session's run at calc priority 28 and marks it
// seen with Progress_MarkEnding. Reports failure when the script does not
// read.
extern const SCENE_STRATEGY g_SceneEnding;

// Reads the ending file of the size bytes of data. A malformed file fails
// the read and leaves out empty.
RESULT Ending_LoadScript(const void *data, size_t size, ENDING_SCRIPT *out);

// Releases a script and leaves it empty.
void Ending_FreeScript(ENDING_SCRIPT *script);
