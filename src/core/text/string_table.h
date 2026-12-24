#pragma once

#include "core/base/allocator.h"
#include "core/base/array.h"
#include "core/base/result.h"
#include "core/io/reader.h"
#include "core/vfs/types.h"

#include <stdint.h>

// A game's text by key: every copy of opentouhou/strings.txt in its files,
// read from the lowest up. The lowest copy, the one the program carries,
// must give every key; each copy above replaces the keys it gives.

// Names the file among a game's files. It is UTF-8, with or without a BOM,
// one entry per line: the key, a tab, then the text, in which "\n", "\t",
// "\r" and "\\" stand for a line break, a tab, a carriage return and a
// backslash. A line that starts with '#' is a comment, and a blank line is
// skipped.
#define STRING_TABLE_PATH "opentouhou/strings.txt"

typedef struct STRING_TABLE STRING_TABLE;

// Holds one field of a line in the format of STRING_TABLE_PATH, ended with
// a '\0'.
typedef ARRAY(char) STRING_TABLE_FIELD;

// Says what StringTable_ReadLine read.
typedef enum {
    STRING_TABLE_LINE_ENTRY, // a key and its text
    STRING_TABLE_LINE_BLANK, // a comment or a blank line
    STRING_TABLE_LINE_NO_TAB, // a key with no tab after it
    STRING_TABLE_LINE_BAD_ESCAPE, // an entry with an escape the format lacks
} STRING_TABLE_LINE;

// One new text for a key of STRING_TABLE_PATH that comes from another file,
// such as a translation. source and line say where it was written, for
// warnings.
typedef struct {
    const char *key;
    const char *text;
    const char *source;
    int32_t line;
} STRING_TABLE_OVERRIDE;

// Reads the copies of STRING_TABLE_PATH in files into texts, count entries
// in the order of keys. A key missing from the lowest copy, or no copy at
// all, is a FAIL, and so is a line of the lowest copy with no tab, an
// escape that the format lacks, or a key that keys lacks or that the copy
// gave before. A copy above skips such a line with a warning, and also a
// text whose printf conversions differ from the lowest copy's
// (Str_TakesSameArguments). texts point into storage that
// StringTable_Free releases.
RESULT StringTable_Load(
    VFS *files, const char *const *keys, int32_t count,
    const ALLOCATOR *allocator, const char **texts, STRING_TABLE **storage);

// Replaces the text of entry's key in storage and in texts, the array that
// StringTable_Load filled. It skips an unknown key, and a text whose
// printf conversions differ from those of the program's own copy, with a
// warning that names entry's file and line, as StringTable_Load does for a
// mod's copy.
void StringTable_Set(
    STRING_TABLE *storage, const STRING_TABLE_OVERRIDE *entry,
    const char **texts);

void StringTable_Free(STRING_TABLE *storage);

// Moves file past the UTF-8 BOM at its position, if one is there.
void StringTable_SkipBom(READER *file);

// Reads the next line of file, in the format of STRING_TABLE_PATH, into key
// and, for an entry, text with its escapes replaced. key and text must be
// created arrays; each ends with a '\0'.
STRING_TABLE_LINE StringTable_ReadLine(
    READER *file, STRING_TABLE_FIELD *key, STRING_TABLE_FIELD *text);
