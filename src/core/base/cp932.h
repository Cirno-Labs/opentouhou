#pragma once

#include "core/base/result.h"
#include "core/base/types.h"

// Converts text between UTF-8, which all text inside the program uses, and
// CP932, the originals' Shift-JIS variant with the NEC and IBM extensions.
// Strict: input that does not convert exactly, or a NUL byte, fails.

// Returns whether byte starts a two-byte CP932 character: 0x81 to 0x9F or
// 0xE0 to 0xFC. Every other byte is a character of its own.
bool Cp932_IsLeadByte(uint8_t byte);

// Converts size bytes of CP932 text to UTF-8. Each conversion's output is
// a new NUL-terminated string that Mem_Free releases, or nullptr on
// failure.
RESULT Cp932_Decode(const char *bytes, size_t size, char **utf8);

// Converts size bytes of UTF-8 text to CP932. A code point that CP932 cannot
// represent is a failure.
RESULT Cp932_Encode(const char *utf8, size_t size, char **bytes);

// Converts size bytes of text that is either UTF-8 or CP932 to UTF-8. Bytes
// that are valid UTF-8 are copied; any other bytes convert as CP932 does.
// Game text that a mod replaces with UTF-8 reads this way.
// CP932 text that happens to be valid UTF-8 is read as UTF-8.
RESULT Cp932_DecodeText(const char *bytes, size_t size, char **utf8);
