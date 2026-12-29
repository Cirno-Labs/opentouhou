#pragma once

#include "core/base/memory.h"
#include "core/base/utils.h"

#include <stdarg.h>
#include <stdint.h>

// Helpers for NUL-terminated UTF-8 strings. The functions that return a new
// string allocate it with core/base/memory; Mem_Free releases it.

// Returns a copy of text.
char *Str_Dup(const char *text);

// Returns a copy of text from allocator; Allocator_Free(allocator, copy,
// strlen(copy) + 1) releases it.
char *Str_DupWith(const ALLOCATOR *allocator, const char *text);

// Returns a new string from format: as printf formats it when arguments
// follow, through Str_FormatArgs, else through Str_FormatNoArgs.
#define Str_Format(format, ...)                                                \
    PICK_BY_ARGS(Str_FormatArgs, Str_FormatNoArgs, __VA_ARGS__)(               \
        format __VA_OPT__(, ) __VA_ARGS__)

// Returns a new string formatted as printf formats it.
PRINTF_FORMAT(1, 2)
char *Str_FormatArgs(const char *fmt, ...);
PRINTF_FORMAT(1, 0)
char *Str_FormatV(const char *fmt, va_list args);

// Returns a new copy of format as printf prints it with no arguments: each
// "%%" becomes "%" and other conversions stay as written. A nullptr format
// returns nullptr.
char *Str_FormatNoArgs(const char *format);

bool Str_StartsWith(const char *text, const char *prefix);
bool Str_EndsWith(const char *text, const char *suffix);

// Compares two strings, treating ASCII letters of either case as equal.
// Other bytes compare exactly.
bool Str_EqualIgnoreCase(const char *a, const char *b);

// Turns the ASCII capitals of text into lowercase, in place.
void Str_ToLower(char *text);

// Turns each "%%" of text into "%", in place, as printf prints a format
// that takes no arguments. Other conversions stay as written.
void Str_UnescapePercents(char *text);

// Reads text, a whole decimal number, into *out. Fails on an empty text,
// a byte that is not a digit, or a number past UINT32_MAX, and then leaves
// *out unchanged.
bool Str_ParseU32(const char *text, uint32_t *out);

// Returns whether two printf formats take the same arguments: the same
// conversions in the same order, with the same length modifiers and '*'
// fields.
bool Str_TakesSameArguments(const char *format, const char *other);
