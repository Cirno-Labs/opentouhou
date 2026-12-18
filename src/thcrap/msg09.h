#pragma once

#include "core/io/writer.h"
#include "core/json/types.h"

// Writes a TH09 character dialogue file with thcrap's jdiff applied.
// Preserves the weighted script table and non-text instructions. Invalid
// offsets, truncated instructions or text, and oversized patched lines fail.
RESULT ThcrapMsg09_Write(
    const uint8_t *data, size_t size, const JSON_VALUE *diff, WRITER *writer);
