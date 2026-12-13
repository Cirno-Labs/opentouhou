#pragma once

#include "core/io/writer.h"
#include "core/json/types.h"

// Writes JSON trees as text, for a file that a program builds from
// parsed values.

// Writes value into writer as strict JSON that Json_Parse reads back
// equal: an integer from number.integer, any other number with 17
// significant digits, and a string with its control bytes, NUL included,
// as \u escapes. A number that is not finite is written as null.
void Json_Write(const JSON_VALUE *value, WRITER *writer);
