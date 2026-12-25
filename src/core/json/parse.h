#pragma once

#include "core/base/memory.h"
#include "core/base/result.h"
#include "core/base/types.h"
#include "core/json/types.h"

// Parses JSON5 text, which includes strict JSON, into a tree of values, as
// hand-written files are often JSON5.

// Sets how deeply arrays and objects may nest. Deeper text is a failure.
#define JSON_MAX_DEPTH 512

// Parses size bytes of UTF-8 JSON5 text, which needs no NUL terminator. On
// success, *out is the root value, which may be of any type.
//
// The whole tree is one block from allocator, meant to be an arena, and
// has no function to free it. On failure, *out is nullptr and nothing is
// allocated from allocator.
//
// Bad text is never fatal. The failure message gives the line and the
// column, counted from 1 in code points.
RESULT Json_Parse(
    const char *text, size_t size, const ALLOCATOR *allocator,
    JSON_VALUE **out);
