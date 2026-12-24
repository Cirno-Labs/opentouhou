#include "th01/assets/loaders/font_assets.h"

#include "th01/strings.h"

#include "core/base/array.h"
#include "core/base/assert.h"
#include "core/text/font_registry.h"

#include <stdlib.h>
#include <string.h>

typedef ARRAY(TEXT_GLYPH) GLYPH_ARRAY;

// DOSBox-X's order, then the built-in Shinonome 16.
static const char *const m_FontCandidates[][2] = {
    { "FONT.ROM", nullptr },
    { "NEC.BMP", nullptr },
    { "ANEX86.BMP", nullptr },
    { "FREECG98.BMP", nullptr },
    { "shnmk16.bdf", "shnm8x16r.bdf" },
};

static bool M_Scalar(const uint32_t value)
{
    return value <= 0x10ffff && (value < 0xd800 || value > 0xdfff);
}

static bool M_Control(const uint32_t value)
{
    return value < 0x20 || (value >= 0x7f && value <= 0x9f);
}

static uint32_t M_Normalize(const uint32_t value)
{
    return value < 0x20 || (value >= 0x7f && value <= 0x9f) ? 0x20 : value;
}

static int M_Compare(const void *const first, const void *const second)
{
    const uint32_t a = ((const TEXT_GLYPH *)first)->code_point;
    const uint32_t b = ((const TEXT_GLYPH *)second)->code_point;
    return (a > b) - (a < b);
}

// Appends the code points of text, each with its cell width.
static RESULT M_Append(const char *const text, GLYPH_ARRAY *const glyphs)
{
    const size_t size = strlen(text);
    for (size_t offset = 0; offset < size;) {
        uint32_t code_point;
        const size_t length =
            FontAssets_DecodeChar(text + offset, size - offset, &code_point);
        FAIL_IF(length == 0, "Invalid UTF-8 at text offset %zu", offset);
        const TEXT_GLYPH glyph = {
            .code_point = code_point,
            .width = FontAssets_GetCellWidth(code_point),
        };
        Array_Append(glyphs, glyph);
        offset += length;
    }
    return OK;
}

// Sorts the glyphs and drops repeated code points.
static void M_Unique(GLYPH_ARRAY *const glyphs)
{
    if (glyphs->count > 1) {
        qsort(
            glyphs->items, (size_t)glyphs->count, sizeof(*glyphs->items),
            M_Compare);
    }
    int32_t count = 0;
    for (int32_t i = 0; i < glyphs->count; i++) {
        if (count == 0
            || glyphs->items[i].code_point
                != glyphs->items[count - 1].code_point) {
            glyphs->items[count++] = glyphs->items[i];
        }
    }
    glyphs->count = count;
}

static void M_Copy(const FONT_ROM *const rom, TEXT_GLYPH *const glyph)
{
    uint8_t width;
    if (!FontRom_Glyph(rom, glyph->code_point, glyph->rows, &width)) {
        LOG_WARNING("The font ROM has no cell for U+%04X", glyph->code_point);
    }
}

uint8_t FontAssets_GetCellWidth(const uint32_t value)
{
    return value < 0x80 || (value >= 0xff61 && value <= 0xff9f) ? 8 : 16;
}

size_t FontAssets_DecodeChar(
    const char *const text, const size_t size, uint32_t *const value)
{
    if (size == 0) {
        return 0;
    }
    const uint8_t first = (uint8_t)text[0];
    if (first < 0x80) {
        *value = M_Normalize(first);
        return 1;
    }
    const size_t length = first >= 0xc2 && first <= 0xdf //
        ? 2
        : first >= 0xe0 && first <= 0xef //
            ? 3
            : first >= 0xf0 && first <= 0xf4 //
                ? 4
                : 0;
    if (length == 0 || length > size) {
        return 0;
    }
    uint32_t result = first & (0x7f >> length);
    for (size_t i = 1; i < length; i++) {
        const uint8_t byte = (uint8_t)text[i];
        if ((byte & 0xc0) != 0x80) {
            return 0;
        }
        result = (result << 6) | (byte & 0x3f);
    }
    if (!M_Scalar(result) || (length == 2 && result < 0x80)
        || (length == 3 && result < 0x800)
        || (length == 4 && result < 0x10000)) {
        return 0;
    }
    *value = M_Normalize(result);
    return length;
}

RESULT FontAssets_LoadGlyphs(
    const TEXT_GLYPH *const glyphs, const int32_t count,
    const ALLOCATOR *const allocator, FONTS_TEXT *const out)
{
    *out = (FONTS_TEXT) {};
    FAIL_IF(
        count < 0 || (count != 0 && glyphs == nullptr),
        "Invalid graphics glyph array");
    for (int32_t i = 0; i < count; i++) {
        FAIL_IF(
            !M_Scalar(glyphs[i].code_point) || glyphs[i].code_point == 0
                || glyphs[i].width
                    != FontAssets_GetCellWidth(glyphs[i].code_point),
            "Invalid graphics glyph %d", i);
        for (int32_t y = 0; y < 16; y++) {
            FAIL_IF(
                glyphs[i].width == 8 && (glyphs[i].rows[y] & 0xff) != 0,
                "Halfwidth glyph %d has pixels outside its cell", i);
        }
        FAIL_IF(
            M_Control(glyphs[i].code_point),
            "Control glyph %d must use the space code point", i);
    }
    if (count == 0) {
        return OK;
    }
    const size_t size = Mem_ArrSize((size_t)count, sizeof(*glyphs));
    TEXT_GLYPH *const sorted = Mem_Dup(glyphs, size);
    qsort(sorted, (size_t)count, sizeof(*sorted), M_Compare);
    for (int32_t i = 1; i < count; i++) {
        if (sorted[i - 1].code_point == sorted[i].code_point) {
            Mem_Free(sorted);
            return FAIL("Duplicate graphics glyph");
        }
    }
    TEXT_GLYPH *const copied = Allocator_Alloc(allocator, size);
    memcpy(copied, sorted, size);
    Mem_Free(sorted);
    *out = (FONTS_TEXT) { copied, count };
    return OK;
}

static RESULT M_Load(
    const TEXT_FONT *const font, const char *const text, const bool all_strings,
    const ALLOCATOR *const allocator, FONTS_TEXT *const out)
{
    *out = (FONTS_TEXT) {};
    FAIL_IF(
        font == nullptr || font->rom == nullptr || text == nullptr,
        "Missing font ROM or code points");
    GLYPH_ARRAY glyphs;
    Array_Create(&glyphs, &g_HeapAllocator);
    RESULT result = M_Append(text, &glyphs);
    for (size_t i = 0; IS_OK(result) && all_strings && i < STRING_COUNT; i++) {
        if (g_Strings[i] != nullptr) {
            result = M_Append(g_Strings[i], &glyphs);
        }
    }
    M_Unique(&glyphs);
    for (int32_t i = 0; IS_OK(result) && i < glyphs.count; i++) {
        M_Copy(font->rom, &glyphs.items[i]);
    }
    if (IS_OK(result) && glyphs.count != 0) {
        const size_t size =
            Mem_ArrSize((size_t)glyphs.count, sizeof(*glyphs.items));
        TEXT_GLYPH *const copied = Allocator_Alloc(allocator, size);
        memcpy(copied, glyphs.items, size);
        *out = (FONTS_TEXT) { copied, glyphs.count };
    }
    Array_Free(&glyphs);
    return result;
}

RESULT FontAssets_Load(TEXT_FONT *const font)
{
    font->rom = nullptr;
    for (size_t i = 0; i < ARRAY_SIZE(m_FontCandidates); i++) {
        const char *const name = m_FontCandidates[i][0];
        const void *data;
        size_t size;
        if (FontRegistry_FindFile(name, &data, &size)
            && Result_Log(
                FontRom_Load(name, m_FontCandidates[i][1], &font->rom),
                LOG_LEVEL_WARNING)) {
            LOG_INFO("Drawing text from %s", name);
            return OK;
        }
    }
    return FAIL(
        "No PC-98 font: put FONT.ROM, NEC.BMP, ANEX86.BMP or FREECG98.BMP, or "
        "shnmk16.bdf with shnm8x16r.bdf, in opentouhou/fonts/");
}

void FontAssets_Free(TEXT_FONT *const font)
{
    FontRom_Free(font->rom);
    font->rom = nullptr;
}

const TEXT_GLYPH *FontAssets_FindGlyph(
    const FONTS_TEXT *const font, const uint32_t code_point)
{
    const uint32_t normalized = M_Normalize(code_point);
    int32_t left = 0;
    int32_t right = font->count;
    while (left < right) {
        const int32_t middle = left + (right - left) / 2;
        const TEXT_GLYPH *const glyph = &font->glyphs[middle];
        if (glyph->code_point == normalized) {
            return glyph;
        }
        if (glyph->code_point < normalized) {
            left = middle + 1;
        } else {
            right = middle;
        }
    }
    return nullptr;
}

RESULT FontAssets_LoadText(
    const TEXT_FONT *const font, const char *const text,
    const ALLOCATOR *const allocator, FONTS_TEXT *const out)
{
    return M_Load(font, text, false, allocator, out);
}

RESULT FontAssets_LoadGameText(
    const TEXT_FONT *const font, const char *const text,
    const ALLOCATOR *const allocator, FONTS_TEXT *const out)
{
    return M_Load(font, text, true, allocator, out);
}
