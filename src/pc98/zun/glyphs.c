#include "pc98/zun/glyphs.h"

#include "core/base/cp932.h"
#include "core/base/memory.h"

#include <string.h>

size_t Glyphs_CharacterSize(const char *const text, const size_t size)
{
    size_t bytes = 1;
    while (bytes < size && ((uint8_t)text[bytes] & 0xc0) == 0x80) {
        bytes++;
    }
    return bytes;
}

// Loads the glyph of the CP932 character in bytes, which must be one.
static RESULT M_LoadEncoded(
    const FONT_ROM *const rom, const char *const bytes, const GLYPH_LOADER load,
    GLYPH *const out)
{
    const size_t size = strlen(bytes);
    const uint8_t lead = (uint8_t)bytes[0];
    const bool wide = Cp932_IsLeadByte(lead);
    FAIL_IF(size != (wide ? 2u : 1u), "Expected one text character");
    memset(out, 0, sizeof(*out));
    return load(rom, lead, wide ? (uint8_t)bytes[1] : 0, wide, out);
}

void Glyphs_LoadCharacter(
    const FONT_ROM *const rom, const char *const character, const size_t size,
    const GLYPH_LOADER load, GLYPH *const out)
{
    char *bytes = nullptr;
    const RESULT encoded = Cp932_Encode(character, size, &bytes);
    if (Result_Log(encoded, LOG_LEVEL_WARNING)) {
        const RESULT loaded = M_LoadEncoded(rom, bytes, load, out);
        Mem_Free(bytes);
        if (Result_Log(loaded, LOG_LEVEL_WARNING)) {
            return;
        }
    }
    memset(out, 0, sizeof(*out));
    out->selector = 0x2121;
    out->advance = 16;
}

RESULT Glyphs_LoadText(
    const FONT_ROM *const rom, const char *const text, const GLYPH_LOADER load,
    const ALLOCATOR *const allocator, GLYPH_TEXT *const out)
{
    memset(out, 0, sizeof(*out));
    const size_t length = strlen(text);
    FAIL_IF(length > INT32_MAX, "Text exceeds glyph count limit");
    size_t count = 0;
    for (size_t i = 0; i < length;) {
        i += Glyphs_CharacterSize(&text[i], length - i);
        count++;
    }
    if (count == 0) {
        return OK;
    }
    FAIL_IF(rom == nullptr, "Invalid text font");
    GLYPH *const glyphs = Allocator_Alloc(allocator, count * sizeof(*glyphs));
    size_t at = 0;
    for (size_t i = 0; i < length;) {
        const size_t size = Glyphs_CharacterSize(&text[i], length - i);
        Glyphs_LoadCharacter(rom, &text[i], size, load, &glyphs[at++]);
        i += size;
    }
    out->glyphs = glyphs;
    out->count = (int32_t)count;
    return OK;
}

uint8_t Glyphs_Columns(const GLYPH_TEXT *const text)
{
    unsigned columns = 0;
    for (int32_t i = 0; i < text->count; i++) {
        columns += text->glyphs[i].advance / 8;
    }
    return columns < UINT8_MAX ? (uint8_t)columns : UINT8_MAX;
}
