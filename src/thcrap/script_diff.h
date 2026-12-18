#pragma once

#include "core/json/types.h"
#include "stg/msg.h"

#include <stddef.h>
#include <stdint.h>

// Applies thcrap's jdiff patches to the games' dialogue and ending
// scripts.

// Tells ThcrapScriptDiff_ApplyMsg a game's own dialogue format: the opcode
// of a line instruction, the opcode of a nameplate instruction, the number
// of lines a box can hold (past which a jdiff line is dropped), and a
// predicate for the opcodes that end a script. A game whose nameplates
// have no text sets nameplate to THCRAP_MSG_NO_OPCODE. A game whose lines
// carry no line number also gives thcrap's auto lines: a predicate for the
// opcodes that write the box's next line, and one for the opcodes that end
// a box of them. Other games leave both predicates nullptr.
typedef struct {
    uint8_t line;
    uint8_t nameplate;
    int32_t line_count;
    bool (*is_final)(uint8_t opcode);
    bool (*is_auto_line)(uint8_t opcode);
    bool (*is_auto_end)(uint8_t opcode);
} THCRAP_MSG_FORMAT;

// Marks a role of THCRAP_MSG_FORMAT that no opcode has.
#define THCRAP_MSG_NO_OPCODE 0xff

// Applies the jdiff diff to count scripts, as thcrap's MSG patcher
// applies it: script i takes its entry from key "<i>", and each box of a
// time code takes its lines from "<time>_<box>" of that entry, or
// "<time>_h1_<box>" for a nameplate. Fewer lines delete the extra line
// instructions of the box; more lines add copies of its last one, up to
// format.line_count. The box counter restarts at a new time code, and
// whenever a nameplate instruction meets a line instruction or the
// reverse. A line instruction starts a box at its line 0; auto lines
// fill a box in order, which ends at an auto end after an auto line, and
// an auto line after a line instruction starts a box of its own. A
// jdiff line keeps its markup and translator notes; removes_note marks
// the line that hides a shown note, as thcrap's patcher marks it.
void ThcrapScriptDiff_ApplyMsg(
    MSG_SCRIPT *scripts, int32_t count, const JSON_VALUE *diff,
    THCRAP_MSG_FORMAT format);

// Applies a jdiff to an ending script (data/end*.end), as thcrap's .end
// patcher applies it: a key "<n>", the 0-based number of the line that
// starts a block of text lines, gives the lines that replace the whole
// block. A line that starts with '@' is a command and counts as one line;
// any other line counts until its '\n' or the end of data. The lines keep
// their markup and translator notes.
//
// Returns a copy of the size bytes of data with diff applied, and sets
// *out_size to its size. Mem_Free releases the copy.

uint8_t *ThcrapScriptDiff_ApplyEnd(
    const uint8_t *data, size_t size, const JSON_VALUE *diff, size_t *out_size);
