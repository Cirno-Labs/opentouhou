#pragma once

#include "core/base/result.h"

#include <stdint.h>

// Reads the dialogue files (.msg).

// A file holds a script count, an offset and a flags word per script, then
// each script's instructions: its frame (u16), its opcode (u8), its
// argument size (u8) and its arguments. Each script runs to its GUI_MSG_OP_END.

typedef enum : uint8_t {
    GUI_MSG_OP_END = 0,
    GUI_MSG_OP_SHOW_PLAYER = 1, // the player's portrait
    GUI_MSG_OP_SHOW_BOSS = 2, // the boss's portrait
    GUI_MSG_OP_SHOW_TEXT_BOX = 3,
    GUI_MSG_OP_HIDE_PLAYER = 4,
    GUI_MSG_OP_HIDE_BOSS = 5, // with the boss's title
    GUI_MSG_OP_HIDE_TEXT_BOX = 6, // with its lines
    GUI_MSG_OP_FOCUS_PLAYER = 7, // the player speaks
    GUI_MSG_OP_FOCUS_BOSS = 8, // the boss speaks
    GUI_MSG_OP_SKIPPABLE = 9,
    GUI_MSG_OP_WAIT = 10, // for a button or value frames
    GUI_MSG_OP_RELEASE_TIMELINE = 11,
    GUI_MSG_OP_PLAYER_FACE = 12,
    GUI_MSG_OP_BOSS_FACE = 13,
    GUI_MSG_OP_FIRST_LINE = 14,
    GUI_MSG_OP_SECOND_LINE = 15,
    GUI_MSG_OP_TEXT = 16, // the next line of the speaker
    GUI_MSG_OP_CLEAR_TEXT = 17,
    GUI_MSG_OP_BOSS_MUSIC = 18,
    GUI_MSG_OP_BOSS_TITLE = 19,
    GUI_MSG_OP_STAGE_CLEAR = 20,
    GUI_MSG_OP_FADE_OUT_MUSIC = 21,
    GUI_MSG_OP_DIM_PLAYER = 22,
    GUI_MSG_OP_DIM_BOSS = 23,
    GUI_MSG_OP_COUNT = 24,
} GUI_MSG_OP;

// Holds one instruction. value holds the argument of GUI_MSG_OP_SKIPPABLE,
// GUI_MSG_OP_WAIT, GUI_MSG_OP_PLAYER_FACE and GUI_MSG_OP_BOSS_FACE; text the
// line of GUI_MSG_OP_FIRST_LINE, GUI_MSG_OP_SECOND_LINE and GUI_MSG_OP_TEXT, in
// UTF-8.
typedef struct {
    int32_t time;
    GUI_MSG_OP opcode;
    int32_t value;
    char *text;
} GUI_MSG_INSTR;

typedef struct {
    GUI_MSG_INSTR *instrs;
    int32_t count;
} GUI_MSG_SCRIPT;

typedef struct {
    GUI_MSG_SCRIPT *scripts;
    int32_t count;
} GUI_MSG_FILE;

// Reads the dialogue file of stage's route for character into out, which holds
// no scripts, with the edits of the translation applied. A malformed file
// fails and leaves out empty: a header or an instruction past the file, an
// unknown opcode, or a text without its NUL or not in CP932. A missing file
// fails too.
RESULT GuiMsg_Load(int32_t stage, int32_t character, GUI_MSG_FILE *out);

// Frees the scripts of file and empties it.
void GuiMsg_Free(GUI_MSG_FILE *file);

// Cuts the translator note marks of a line out of text: a leading
// U+0015, which hides the shown note, and the note from U+0014 on.
void GuiMsg_CutNoteMarks(char *text);
