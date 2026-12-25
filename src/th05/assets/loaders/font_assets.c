#include "th05/assets/loaders/font_assets.h"

#include "core/base/cp932.h"
#include "core/base/memory.h"
#include "core/text/font_registry.h"
#include "pc98/translator/bfnt.h"

#include <string.h>

// ZUN.COM bundles its members behind a launcher that runs at COM offset
// 0x100 from file offset 0x12f. The launcher's table holds a member count,
// 32 eight-byte names and the COM offset of each member and of the end.
#define M_FILE_FROM_COM 0x2f
#define M_MEMBER_COUNT 0x1df
#define M_MEMBER_NAMES 0x1e1
#define M_MEMBER_OFFSETS 0x2e1
#define M_MEMBER_SLOTS 32
// The -G member starts with "mov si, pixels" at byte 7, where pixels is
// its 256 glyphs of 16 rows, the left byte of each row first.
#define M_GAIJI_SI 7
#define M_GAIJI_BYTES (256 * 16 * 2)
#define M_GAIJI_NAME "-G      "

static const char *const m_FontFiles[][2] = {
    { "FONT.ROM", nullptr },
    { "NEC.BMP", nullptr },
    { "ANEX86.BMP", nullptr },
    { "FREECG98.BMP", nullptr },
    { "shnmk16.bdf", "shnm8x16r.bdf" },
};

// Loads a character through direct ANK or fullwidth JIS cells.
static RESULT M_LoadEncoded(
    const FONT_ROM *const rom, const uint8_t lead, const uint8_t trail,
    const bool wide, TEXT_GLYPH *const out)
{
    memset(out, 0, sizeof(*out));
    uint16_t selector = lead;
    if (wide) {
        uint16_t row = (lead - (lead < 0xa0 ? 0x81 : 0xc1)) * 2 + 0x21;
        uint16_t column = 0;
        if (trail >= 0x9f) {
            row++;
            column = trail - 0x7e;
        } else {
            column = trail - (trail > 0x7e ? 0x20 : 0x1f);
        }
        selector = (row << 8) | column;
    }
    const uint16_t *const rows = FontRom_Cell(rom, selector, wide);
    FAIL_IF(rows == nullptr, "Unsupported font selector");
    memcpy(out->rows, rows, sizeof(out->rows));
    out->selector = selector;
    out->advance = wide ? 16 : 8;
    return OK;
}

// Returns the file offset of the -G member's glyphs, or fails.
static RESULT M_FindGaiji(READER *const zun_com, size_t *const out)
{
    Reader_Seek(zun_com, M_MEMBER_COUNT + M_FILE_FROM_COM);
    const uint16_t count = Reader_ReadU16(zun_com);
    MUST(Reader_Result(zun_com));
    FAIL_IF(
        count == 0 || count > M_MEMBER_SLOTS, "Invalid ZUN.COM member table");
    size_t member = count;
    for (size_t i = 0; i < count; i++) {
        char name[8] = {};
        Reader_ReadBytes(zun_com, name, sizeof(name));
        if (memcmp(name, M_GAIJI_NAME, sizeof(name)) == 0) {
            member = i;
            break;
        }
    }
    MUST(Reader_Result(zun_com));
    FAIL_IF(member == count, "ZUN.COM has no -G member");
    Reader_Seek(zun_com, M_MEMBER_OFFSETS + M_FILE_FROM_COM + member * 2);
    const size_t start = (size_t)Reader_ReadU16(zun_com) + M_FILE_FROM_COM;
    const size_t end = (size_t)Reader_ReadU16(zun_com) + M_FILE_FROM_COM;
    MUST(Reader_Result(zun_com));
    FAIL_IF(
        end <= start || end > Reader_Size(zun_com),
        "Invalid ZUN.COM -G extent");
    Reader_Seek(zun_com, start + M_GAIJI_SI);
    const uint8_t opcode = Reader_ReadU8(zun_com);
    const uint16_t pixels = Reader_ReadU16(zun_com);
    MUST(Reader_Result(zun_com));
    FAIL_IF(opcode != 0xbe || pixels < 0x100, "Invalid ZUN.COM -G glyphs");
    const size_t offset = (size_t)pixels - 0x100;
    FAIL_IF(offset + M_GAIJI_BYTES > end - start, "Invalid ZUN.COM -G glyphs");
    *out = start + offset;
    return OK;
}

RESULT FontAssets_Load(TEXT_FONT *const font)
{
    font->rom = nullptr;
    for (size_t i = 0; i < ARRAY_SIZE(m_FontFiles); i++) {
        const void *data = nullptr;
        size_t size = 0;
        if (FontRegistry_FindFile(m_FontFiles[i][0], &data, &size)
            && Result_Log(
                FontRom_Load(m_FontFiles[i][0], m_FontFiles[i][1], &font->rom),
                LOG_LEVEL_WARNING)) {
            return OK;
        }
    }
    return FAIL(
        "No PC-98 font: supply FONT.ROM, an Anex86 BMP or the BDF pair");
}

void FontAssets_Free(TEXT_FONT *const font)
{
    FontRom_Free(font->rom);
    font->rom = nullptr;
}

RESULT FontAssets_LoadGlyph(
    const TEXT_FONT *const font, const char *const character,
    TEXT_GLYPH *const out)
{
    memset(out, 0, sizeof(*out));
    FAIL_IF(font->rom == nullptr, "Invalid text font");
    char *bytes = nullptr;
    MUST(Cp932_Encode(character, strlen(character), &bytes));
    const size_t size = strlen(bytes);
    if (size != 1 && (size != 2 || !Cp932_IsLeadByte((uint8_t)bytes[0]))) {
        Mem_Free(bytes);
        return FAIL("Expected one text character");
    }
    const RESULT result = M_LoadEncoded(
        font->rom, (uint8_t)bytes[0], size == 2 ? (uint8_t)bytes[1] : 0,
        size == 2, out);
    Mem_Free(bytes);
    return result;
}

RESULT FontAssets_LoadText(
    const TEXT_FONT *const font, const char *const text,
    const ALLOCATOR *const allocator, FONTS_TEXT *const out)
{
    return Glyphs_LoadText(font->rom, text, M_LoadEncoded, allocator, out);
}

RESULT FontAssets_LoadTramGlyph(
    const TEXT_FONT *const font, const uint32_t code_point,
    TEXT_GLYPH *const out)
{
    memset(out, 0, sizeof(*out));
    const bool half = (code_point >= 0x20 && code_point <= 0x7e)
        || (code_point >= 0xff61 && code_point <= 0xff9f);
    FAIL_IF(
        !half
            && (code_point < 0x80 || code_point >= 0x10000
                || (code_point >= 0xd800 && code_point <= 0xdfff)),
        "Unsupported text RAM character");
    char text[4] = {};
    if (code_point < 0x80) {
        text[0] = (char)code_point;
    } else if (code_point < 0x800) {
        text[0] = (char)(0xc0 | (code_point >> 6));
        text[1] = (char)(0x80 | (code_point & 0x3f));
    } else {
        text[0] = (char)(0xe0 | (code_point >> 12));
        text[1] = (char)(0x80 | ((code_point >> 6) & 0x3f));
        text[2] = (char)(0x80 | (code_point & 0x3f));
    }
    TEXT_GLYPH glyph = {};
    MUST(FontAssets_LoadGlyph(font, text, &glyph));
    FAIL_IF(!half && glyph.advance != 16, "Unsupported text RAM character");
    *out = glyph;
    return OK;
}

RESULT FontAssets_LoadGaiji(READER *const zun_com, TEXT_GLYPH out[256])
{
    size_t at = 0;
    MUST(M_FindGaiji(zun_com, &at));
    Reader_Seek(zun_com, at);
    uint8_t bytes[M_GAIJI_BYTES] = {};
    Reader_ReadBytes(zun_com, bytes, sizeof(bytes));
    MUST(Reader_Result(zun_com));
    uint8_t *const pixels = Mem_Alloc(M_GAIJI_BYTES * 8);
    for (size_t i = 0; i < M_GAIJI_BYTES * 8; i++) {
        pixels[i] = (bytes[i / 8] >> (7 - i % 8)) & 1;
    }
    BFNT glyphs = {
        .width = 16,
        .height = 16,
        .count = 256,
        .bits_per_pixel = 1,
        .pixels = pixels,
    };
    TranslatorBfnt_Edits(FONT_ASSETS_GAIJI_FILE, &glyphs, nullptr);
    for (size_t glyph = 0; glyph < 256; glyph++) {
        memset(&out[glyph], 0, sizeof(out[glyph]));
        for (size_t row = 0; row < 16; row++) {
            const uint8_t *const from = &pixels[(glyph * 16 + row) * 16];
            for (size_t x = 0; x < 16; x++) {
                out[glyph].rows[row] |= (uint16_t)(from[x] << (15 - x));
            }
        }
        out[glyph].advance = 16;
    }
    Mem_Free(pixels);
    return OK;
}
