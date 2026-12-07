#include "th01/assets/loaders/font_assets.h"

#include "core/base/array.h"
#include "core/base/assert.h"
#include "core/text/font_registry.h"

#include <stdlib.h>
#include <string.h>

typedef ARRAY(DRAW_TEXT_GLYPH) GLYPH_ARRAY;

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

static int M_Compare(const void *const first, const void *const second)
{
    const uint32_t a = ((const DRAW_TEXT_GLYPH *)first)->code_point;
    const uint32_t b = ((const DRAW_TEXT_GLYPH *)second)->code_point;
    return (a > b) - (a < b);
}

static RESULT M_Glyphs(const char *const text, GLYPH_ARRAY *const glyphs)
{
    const size_t size = strlen(text);
    for (size_t offset = 0; offset < size;) {
        uint32_t code_point;
        const size_t length =
            Draw_DecodeChar(text + offset, size - offset, &code_point);
        FAIL_IF(length == 0, "Invalid UTF-8 at text offset %zu", offset);
        const DRAW_TEXT_GLYPH glyph = {
            .code_point = code_point,
            .width = Draw_GetCellWidth(code_point),
        };
        Array_Append(glyphs, glyph);
        offset += length;
    }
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
    return OK;
}

static void M_Copy(const FONT_ROM *const rom, DRAW_TEXT_GLYPH *const glyph)
{
    uint8_t width;
    if (!FontRom_Glyph(rom, glyph->code_point, glyph->rows, &width)) {
        LOG_WARNING("The font ROM has no cell for U+%04X", glyph->code_point);
    }
}

RESULT FontAssets_LoadGlyphs(
    const DRAW_TEXT_GLYPH *const glyphs, const int32_t count,
    const ALLOCATOR *const allocator, DRAW_TEXT_FONT *const out)
{
    *out = (DRAW_TEXT_FONT) {};
    FAIL_IF(
        count < 0 || (count != 0 && glyphs == nullptr),
        "Invalid graphics glyph array");
    for (int32_t i = 0; i < count; i++) {
        FAIL_IF(
            !M_Scalar(glyphs[i].code_point) || glyphs[i].code_point == 0
                || glyphs[i].width != Draw_GetCellWidth(glyphs[i].code_point),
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
    DRAW_TEXT_GLYPH *const sorted = Mem_Dup(glyphs, size);
    qsort(sorted, (size_t)count, sizeof(*sorted), M_Compare);
    for (int32_t i = 1; i < count; i++) {
        if (sorted[i - 1].code_point == sorted[i].code_point) {
            Mem_Free(sorted);
            return FAIL("Duplicate graphics glyph");
        }
    }
    DRAW_TEXT_GLYPH *const copied = Allocator_Alloc(allocator, size);
    memcpy(copied, sorted, size);
    Mem_Free(sorted);
    *out = (DRAW_TEXT_FONT) { copied, count };
    return OK;
}

RESULT FontAssets_LoadText(
    const TEXT_FONT *const font, const char *const text,
    const ALLOCATOR *const allocator, DRAW_TEXT_FONT *const out)
{
    *out = (DRAW_TEXT_FONT) {};
    FAIL_IF(
        font == nullptr || font->rom == nullptr || text == nullptr,
        "Missing font ROM or code points");
    GLYPH_ARRAY glyphs;
    Array_Create(&glyphs, &g_HeapAllocator);
    RESULT result = M_Glyphs(text, &glyphs);
    for (int32_t i = 0; IS_OK(result) && i < glyphs.count; i++) {
        M_Copy(font->rom, &glyphs.items[i]);
    }
    if (IS_OK(result) && glyphs.count != 0) {
        const size_t size =
            Mem_ArrSize((size_t)glyphs.count, sizeof(*glyphs.items));
        DRAW_TEXT_GLYPH *const copied = Allocator_Alloc(allocator, size);
        memcpy(copied, glyphs.items, size);
        *out = (DRAW_TEXT_FONT) { copied, glyphs.count };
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
