#pragma once

#include "core/base/result.h"

#include <stdint.h>

// Loads the dialogue scripts of a stage, with their text in UTF-8.

// Names the dialogue opcodes.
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

// Holds one dialogue instruction. text is nullptr for an instruction
// without text.
typedef struct {
    int32_t time;
    GUI_MSG_OP opcode;
    int32_t value;
    char *text;
} GUI_MSG_INSTR;

// Holds the instructions of one dialogue script.
typedef struct {
    GUI_MSG_INSTR *instrs;
    int32_t count;
    uint32_t flags;
} GUI_MSG_SCRIPT;

// Holds the dialogue scripts of one stage.
typedef struct {
    GUI_MSG_SCRIPT *scripts;
    int32_t count;
} GUI_MSG_FILE;

// Loads the dialogue of stage for character and partner into out, which
// must be empty. Reports failure for a malformed file and leaves out
// empty. Keeps unknown opcodes, which the dialogue skips as it runs.
RESULT GuiMsg_Load(
    int32_t stage, int32_t character, int32_t partner, GUI_MSG_FILE *out);

// Releases every script and text and empties file.
void GuiMsg_Free(GUI_MSG_FILE *file);

// Cuts the translator note marks of a line out of text: a leading
// U+0015, which hides the shown note, and the note from U+0014 on.
void GuiMsg_CutNoteMarks(char *text);
