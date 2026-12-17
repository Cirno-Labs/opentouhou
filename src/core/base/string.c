#include "core/base/string.h"

#include "core/base/log.h"
#include "core/base/memory.h"

#include <stdio.h>
#include <string.h>

// Holds what a conversion takes from the arguments.
typedef struct {
    char length[4];
    char conversion;
    int32_t stars;
} M_CONVERSION;

static char M_ToLowerAscii(const char c)
{
    return c >= 'A' && c <= 'Z' ? (char)(c - 'A' + 'a') : c;
}

// Reads the conversion after the '%' at *p into *out and moves *p past it.
// Returns false for a malformed conversion.
static bool M_ReadConversion(const char **const p, M_CONVERSION *const out)
{
    const char *c = *p;
    *out = (M_CONVERSION) {};
    while (*c != '\0' && strchr("-+ #0'", *c) != nullptr) {
        c++;
    }
    if (*c == '*') {
        out->stars++;
        c++;
    } else {
        while (*c >= '0' && *c <= '9') {
            c++;
        }
    }
    if (*c == '.') {
        c++;
        if (*c == '*') {
            out->stars++;
            c++;
        } else {
            while (*c >= '0' && *c <= '9') {
                c++;
            }
        }
    }
    size_t length = 0;
    while (*c != '\0' && strchr("hlLqjzt", *c) != nullptr
           && length < sizeof(out->length) - 1) {
        out->length[length++] = *c++;
    }
    if (*c == '\0' || strchr("diouxXeEfFgGaAcspn", *c) == nullptr) {
        return false;
    }
    out->conversion = *c++;
    *p = c;
    return true;
}

// Moves *p to the next conversion and reads it into *out. Returns 1 for a
// conversion, 0 at the end of the format and -1 for a malformed conversion.
static int M_NextConversion(const char **const p, M_CONVERSION *const out)
{
    while (true) {
        const char *const percent = strchr(*p, '%');
        if (percent == nullptr) {
            return 0;
        }
        if (percent[1] == '%') {
            *p = percent + 2;
            continue;
        }
        *p = percent + 1;
        return M_ReadConversion(p, out) ? 1 : -1;
    }
}

char *Str_Dup(const char *const text)
{
    return Mem_Dup(text, strlen(text) + 1);
}

char *Str_DupWith(const ALLOCATOR *const allocator, const char *const text)
{
    const size_t size = strlen(text) + 1;
    char *const copy = Allocator_Alloc(allocator, size);
    memcpy(copy, text, size);
    return copy;
}

char *Str_Format(const char *const fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    char *const result = Str_FormatV(fmt, args);
    va_end(args);
    return result;
}

char *Str_FormatV(const char *const fmt, va_list args)
{
    va_list measure_args;
    va_copy(measure_args, args);
    const int length = vsnprintf(nullptr, 0, fmt, measure_args);
    va_end(measure_args);
    if (length < 0) {
        LOG_FATAL("Invalid format string: %s", fmt);
    }

    char *const result = Mem_Alloc((size_t)length + 1);
    vsnprintf(result, (size_t)length + 1, fmt, args);
    return result;
}

bool Str_StartsWith(const char *const text, const char *const prefix)
{
    return strncmp(text, prefix, strlen(prefix)) == 0;
}

bool Str_EndsWith(const char *const text, const char *const suffix)
{
    const size_t text_length = strlen(text);
    const size_t suffix_length = strlen(suffix);
    return suffix_length <= text_length
        && memcmp(text + text_length - suffix_length, suffix, suffix_length)
        == 0;
}

bool Str_EqualIgnoreCase(const char *a, const char *b)
{
    while (*a != '\0' && M_ToLowerAscii(*a) == M_ToLowerAscii(*b)) {
        a++;
        b++;
    }
    return M_ToLowerAscii(*a) == M_ToLowerAscii(*b);
}

void Str_ToLower(char *const text)
{
    for (char *c = text; *c != '\0'; c++) {
        *c = M_ToLowerAscii(*c);
    }
}

void Str_UnescapePercents(char *const text)
{
    char *out = text;
    for (const char *c = text; *c != '\0'; c++) {
        *out++ = *c;
        if (c[0] == '%' && c[1] == '%') {
            c++;
        }
    }
    *out = '\0';
}

bool Str_ParseU32(const char *const text, uint32_t *const out)
{
    uint32_t value = 0;
    if (text[0] == '\0') {
        return false;
    }
    for (const char *c = text; *c != '\0'; c++) {
        const uint32_t digit = (uint32_t)(*c - '0');
        if (*c < '0' || *c > '9' || value > (UINT32_MAX - digit) / 10) {
            return false;
        }
        value = value * 10 + digit;
    }
    *out = value;
    return true;
}

bool Str_TakesSameArguments(const char *const format, const char *const other)
{
    const char *p = format;
    const char *q = other;
    while (true) {
        M_CONVERSION first;
        M_CONVERSION second;
        const int a_next = M_NextConversion(&p, &first);
        const int b_next = M_NextConversion(&q, &second);
        if (a_next < 0 || b_next < 0) {
            return strcmp(format, other) == 0;
        }
        if (a_next != b_next) {
            return false;
        }
        if (a_next == 0) {
            return true;
        }
        if (first.conversion != second.conversion || first.stars != second.stars
            || strcmp(first.length, second.length) != 0) {
            return false;
        }
    }
}
