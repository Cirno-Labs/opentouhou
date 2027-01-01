#pragma once

#include "core/base/result.h"
#include "core/text/translation.h"
#include "stg/msg.h"

#include <stddef.h>
#include <stdint.h>

// Applies the edits of a translation's msg/ and end/ files to the dialogue
// and ending scripts of the Windows games (docs/TRANSLATIONS.md).

// Describes a game's dialogue format to TranslatorScript_ApplyMsg.
typedef struct {
    // Writes one numbered line of a box.
    uint8_t line;

    // Writes the nameplate; TRANSLATOR_SCRIPT_NO_OPCODE where nameplates have
    // no text.
    uint8_t nameplate;

    // Holds the most lines a box holds; edited lines past it are dropped.
    int32_t line_count;

    // Tells whether an opcode ends a script.
    bool (*is_final)(uint8_t opcode);

    // Tells whether an opcode writes the box's next line, in games whose
    // lines carry no number; nullptr in other games.
    bool (*is_auto_line)(uint8_t opcode);

    // Tells whether an opcode closes a box of such lines; nullptr in other
    // games.
    bool (*is_auto_end)(uint8_t opcode);

    // Tells whether an opcode is left out of the scripts that the edits
    // change; nullptr in games that keep every opcode.
    bool (*is_deleted)(uint8_t opcode);
} TRANSLATOR_SCRIPT_MSG_FORMAT;

// Marks a role of TRANSLATOR_SCRIPT_MSG_FORMAT that no opcode has.
#define TRANSLATOR_SCRIPT_NO_OPCODE 0xff

// Replaces the text of each box of count scripts with the [lines] and [names]
// edits of file. Lines keep their markup and translator notes. A script that
// the edits change loses the instructions that format deletes. file may be
// nullptr.
void TranslatorScript_ApplyMsg(
    MSG_SCRIPT *scripts, int32_t count, const TRANSLATION_FILE *file,
    TRANSLATOR_SCRIPT_MSG_FORMAT format);

// Returns a copy of the ending script data with the [lines] edits of file
// applied, and sets *out_size to its size. Mem_Free releases the copy. file
// may be nullptr.
uint8_t *TranslatorScript_ApplyEnd(
    const uint8_t *data, size_t size, const TRANSLATION_FILE *file,
    size_t *out_size);

// Applies the edits of file to th09's ciphered dialogue file data, as
// TranslatorScript_ApplyMsg does. Sets *out to the edited copy, which Mem_Free
// releases, and *out_size to its size. Fails on a malformed file or a line too
// long for its instruction. file may be nullptr.
RESULT TranslatorScript_ApplyCipheredMsg(
    const uint8_t *data, size_t size, const TRANSLATION_FILE *file,
    TRANSLATOR_SCRIPT_MSG_FORMAT format, uint8_t **out, size_t *out_size);
