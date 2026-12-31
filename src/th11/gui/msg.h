#pragma once

#include "core/base/result.h"

#include <stdint.h>

// Owns parsed dialogue scripts and their UTF-8 text.
// Reads the stage's original offset table and byte-sized instructions.

typedef enum : uint8_t {
    GUI_MSG_OP_END = 0,
    GUI_MSG_OP_SHOW_PLAYER,
    GUI_MSG_OP_SHOW_BOSS,
    GUI_MSG_OP_SHOW_TEXT_BOX,
    GUI_MSG_OP_HIDE_PLAYER,
    GUI_MSG_OP_HIDE_BOSS,
    GUI_MSG_OP_HIDE_TEXT_BOX,
    GUI_MSG_OP_FOCUS_PLAYER,
    GUI_MSG_OP_FOCUS_BOSS,
    GUI_MSG_OP_FOCUS_NARRATOR,
    GUI_MSG_OP_SKIPPABLE,
    GUI_MSG_OP_WAIT,
    GUI_MSG_OP_RELEASE_TIMELINE,
    GUI_MSG_OP_PLAYER_FACE,
    GUI_MSG_OP_BOSS_FACE,
    GUI_MSG_OP_FIRST_LINE,
    GUI_MSG_OP_SECOND_LINE,
    GUI_MSG_OP_TEXT,
    GUI_MSG_OP_CLEAR_TEXT,
    GUI_MSG_OP_BOSS_MUSIC,
    GUI_MSG_OP_BOSS_TITLE,
    GUI_MSG_OP_STAGE_CLEAR,
    GUI_MSG_OP_FADE_OUT_MUSIC,
    GUI_MSG_OP_DIM_PLAYER,
    GUI_MSG_OP_DIM_BOSS,
    GUI_MSG_OP_TEXT_OFFSET,
    GUI_MSG_OP_NARRATOR_FONT,
    GUI_MSG_OP_COUNT,
} GUI_MSG_OP;

typedef struct {
    int32_t time;
    GUI_MSG_OP opcode;
    int32_t value;
    char *text;
} GUI_MSG_INSTR;

typedef struct {
    GUI_MSG_INSTR *instrs;
    int32_t count;
    uint32_t flags;
} GUI_MSG_SCRIPT;

typedef struct {
    GUI_MSG_SCRIPT *scripts;
    int32_t count;
} GUI_MSG_FILE;

// Loads the selected stage route through the host's data VFS into empty out.
// A malformed table, instruction, argument or CP932 string fails and leaves
// out empty. Keeps unknown opcodes and skips their payloads during playback.
RESULT GuiMsg_Load(
    int32_t stage, int32_t character, int32_t partner, GUI_MSG_FILE *out);

// Releases every script and text and empties file.
void GuiMsg_Free(GUI_MSG_FILE *file);
