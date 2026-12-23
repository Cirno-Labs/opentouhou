#pragma once

#include "thcrap/script_diff.h"

#include "core/io/writer.h"
#include "core/json/types.h"

// Writes a TH09 character dialogue file with thcrap's jdiff applied.
// Preserves the weighted script table and non-text instructions. Invalid
// offsets, truncated instructions or text, and oversized patched lines fail.
RESULT ThcrapMsg09_Write(
    const uint8_t *data, size_t size, const JSON_VALUE *diff, WRITER *writer);

// Writes a script file laid out as TH09's dialogue, as ThcrapMsg09_Write
// does, for a game of the same layout whose own opcodes format gives: the
// texts are the arguments of its auto lines, stored as TH09's are.
RESULT ThcrapMsg09_WriteAs(
    const uint8_t *data, size_t size, const JSON_VALUE *diff,
    const THCRAP_MSG_FORMAT *format, WRITER *writer);
