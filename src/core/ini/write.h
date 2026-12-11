#pragma once

#include "core/base/result.h"
#include "core/ini/types.h"
#include "core/io/writer.h"

// Serializes an INI value back to text, the reverse of ini/parse.h.
//
// Writes ini to path, atomically, through Writer_OpenFile.

RESULT Ini_Save(const INI *ini, const char *path);

// Writes every line of ini to writer, in order. An unchanged INI gives back
// the text it was parsed from exactly, comments, spacing and order
// included, except that a missing final line break is added once anything
// follows that line. Each line keeps its ending (LF or CRLF); a line from
// Ini_Set takes the ending the file already uses, or LF.
void Ini_Write(const INI *ini, WRITER *writer);
