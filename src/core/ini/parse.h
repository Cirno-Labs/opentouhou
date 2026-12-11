#pragma once

#include "core/base/memory.h"
#include "core/base/result.h"
#include "core/ini/types.h"

// Parses INI text, from memory or a file, into an INI in memory, and frees
// what it built.

// Reads path and parses it. A file that does not exist gives an empty INI
// and OK, so a first run with no settings file works like an empty one.
// Fails only when the file exists but cannot be read, or its text fails to
// parse (see Ini_Parse). The INI and everything it owns come from allocator;
// Ini_Free releases it.
RESULT Ini_Load(const char *path, const ALLOCATOR *allocator, INI **out);

// Parses size bytes of INI text. "[section]" starts a section and
// "key = value" sets a key in it, or in the section "" before the first
// header; ';' and '#' start a comment. The text is UTF-8, after an optional
// byte order mark. Names and values are trimmed; values have no quotes or
// escapes and stay on one line. On success, *out is a new INI built from
// allocator. Fails only when the text is not valid UTF-8; every other
// problem in the text is a line kept verbatim, written back unchanged and
// logged as a warning with its line number.
RESULT Ini_Parse(
    const char *text, size_t size, const ALLOCATOR *allocator, INI **out);

// Releases ini and everything it owns.
void Ini_Free(INI *ini);
