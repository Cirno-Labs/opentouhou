#pragma once

#include "core/base/memory.h"
#include "core/base/result.h"
#include "core/ini/types.h"

// Parses INI text, from memory or a file, into an INI in memory, and frees
// what it built.

// Reads path and parses it. A missing file gives an empty INI and OK. Fails
// when the file cannot be read or its text fails to parse (see Ini_Parse). The
// INI and everything it owns come from allocator; Ini_Free releases it.
RESULT Ini_Load(const char *path, const ALLOCATOR *allocator, INI **out);

// Parses size bytes of UTF-8 INI text of "[section]" and "key = value"
// lines, with ';' and '#' comments. On success, *out is a new INI built
// from allocator. Fails only when the text is not valid UTF-8; a line that
// does not parse is kept verbatim and logged as a warning.
RESULT Ini_Parse(
    const char *text, size_t size, const ALLOCATOR *allocator, INI **out);

// Releases ini and everything it owns.
void Ini_Free(INI *ini);
