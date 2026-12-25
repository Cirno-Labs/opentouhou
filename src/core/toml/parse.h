#pragma once

#include "core/base/memory.h"
#include "core/base/result.h"

#include <stdint.h>

// Parses TOML text, such as a translation's files, into the list of its
// values, each under its whole key.

typedef enum {
    TOML_STRING,
    TOML_INTEGER,
    TOML_BOOLEAN,
} TOML_TYPE;

// One value, under its whole key: the parts of the table header that holds
// it, then those of its own key. "[a.b]" then "c.d = 1" give the parts a, b,
// c, d. An inline table gives a value per key, as dotted keys do: "a = { b
// = 1 }" gives the parts a, b. An element of an array is an item of it: "a
// = [1, { b = 2 }]" gives a with item 0, then a, b with item 1, both with
// item_depth 1.
typedef struct {
    const char *const *parts;
    int32_t depth; // the number of parts, 1 or more
    TOML_TYPE type;
    union {
        const char *string; // a STRING, UTF-8 without a NUL inside
        int64_t integer;
        bool boolean;
    };
    int32_t line; // the line of the value, counted from 1
    int32_t item; // its place in the array that holds it, from 0, or -1
    int32_t item_depth; // the number of parts that name that array, or 0
} TOML_VALUE;

// The values of a TOML text, in the order they were written. An empty
// array or inline table gives none.
typedef struct {
    const ALLOCATOR *allocator;
    TOML_VALUE *values;
    int32_t count;
} TOML;

// Parses size bytes of TOML text, which needs no NUL terminator. The text
// must be UTF-8; a byte order mark at its start is skipped. On success, *out
// is a new TOML built from allocator, which Toml_Free releases. Bad text is
// never fatal: the failure message names the line, such as "line 3: a
// float, which this reader does not take". Line breaks in multiline
// strings come out as "\n", whether the text has "\n" or "\r\n". A string
// that would hold U+0000 is a failure.
//
// It takes the part of TOML 1.0 that hand-written data needs:
// - tables ("[a.b]"), and keys that are bare, quoted ("a b") or literal
//   ('a\b'), alone or joined by dots;
// - basic, literal and multiline strings, with TOML's escapes;
// - integers, in decimal, hexadecimal (0x), octal (0o) or binary (0b), with
//   '_' between digits;
// - true and false;
// - arrays, whose elements are values or inline tables but no arrays;
// - inline tables;
// - comments, from '#' to the end of the line.
// Arrays in arrays, arrays of tables, floats and dates are failures, as are
// a key or table given twice and anything else that TOML forbids.
RESULT Toml_Parse(
    const char *text, size_t size, const ALLOCATOR *allocator, TOML **out);

// Releases toml and everything it owns; nullptr does nothing.
void Toml_Free(TOML *toml);

// Joins the parts of value's key from first on with '.', each written
// as it is, into a buffer that the caller releases with Mem_Free. For
// "[a]" then "b.c = 1", first 1 gives "b.c".
char *TomlValue_Key(const TOML_VALUE *value, int32_t first);
