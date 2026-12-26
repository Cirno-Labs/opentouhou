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
    TOML_FLOAT,

    // An empty array, which has no items to give.
    TOML_EMPTY_ARRAY,
} TOML_TYPE;

// Holds one value under its whole key: the parts of the table header that
// holds it, then those of its own key, so "[a.b]" then "c.d = 1" give the
// parts a, b, c, d. An inline table gives a value per key, as dotted keys
// do.
typedef struct {
    // The parts of the key.
    const char *const *parts;

    // The number of parts, 1 or more.
    int32_t depth;
    TOML_TYPE type;
    union {
        // A STRING, in UTF-8 without a NUL inside.
        const char *string;
        int64_t integer;
        bool boolean;
        double floating;
    };

    // The line of the value, counted from 1.
    int32_t line;

    // The value's place in the array that holds it, from 0, or -1.
    int32_t item;

    // The number of parts that name that array, or 0.
    int32_t item_depth;
} TOML_VALUE;

// Holds the values of a TOML text, in the order they were written. An
// empty array or inline table gives none.
typedef struct {
    const ALLOCATOR *allocator;
    TOML_VALUE *values;
    int32_t count;
} TOML;

// Parses size bytes of UTF-8 TOML text, which needs no NUL terminator. On
// success, *out is a new TOML built from allocator, which Toml_Free
// releases. Bad text is never fatal; the failure message names the line.
// Line breaks in multiline strings come out as "\n".
//
// Takes the part of TOML 1.0 that hand-written data needs. Arrays of
// arrays, arrays of tables and dates are failures.
RESULT Toml_Parse(
    const char *text, size_t size, const ALLOCATOR *allocator, TOML **out);

// Releases toml and everything it owns; nullptr does nothing.
void Toml_Free(TOML *toml);

// Joins the parts of value's key from first on with '.', into a buffer that
// the caller releases with Mem_Free.
char *TomlValue_Key(const TOML_VALUE *value, int32_t first);
