#include "tests/test.h"

#include "core/base/memory.h"
#include "core/text.h"
#include "core/text/cff_scan.h"

#include <math.h>
#include <string.h>

// The font that M_BuildFont builds: an OpenType CFF font of 1000 units to
// the em. It has no OS/2 table, so its em is its cell height. It maps 'I'
// to a stem from 100 to 300 units across and 700 units tall.
//
// The advance of 514 units is 20.56 pixels at M_EM. GDI's CFF bold adds
// 0.9 of a pixel before rounding, where a whole extra pixel would round
// to one more.
#define M_UNITS_PER_EM 1000
#define M_ADVANCE 514
#define M_EM 40.0f
#define M_MAX_TABLE 256
#define M_TABLE_COUNT 8

// Charstring operators: a value of 1000 or more is the operator value -
// 1000, any other a number.
#define M_OP(op_) (1000 + (op_))
#define M_HSTEM 1
#define M_VSTEM 3
#define M_RLINETO 5
#define M_ENDCHAR 14
#define M_RMOVETO 21

typedef struct {
    uint8_t bytes[M_MAX_TABLE];
    size_t size;
} M_TABLE;

static void M_Put(M_TABLE *const table, const uint32_t value, const int bytes)
{
    for (int i = bytes - 1; i >= 0; i--) {
        table->bytes[table->size++] = (uint8_t)(value >> (8 * i));
    }
}

// Appends a charstring or DICT number as a 16-bit integer.
static void M_PutNumber(M_TABLE *const table, const int32_t value)
{
    M_Put(table, 28, 1);
    M_Put(table, (uint16_t)value, 2);
}

static M_TABLE M_Charstring(const int32_t *const items, const size_t count)
{
    M_TABLE code = {};
    for (size_t i = 0; i < count; i++) {
        if (items[i] >= 1000) {
            M_Put(&code, (uint32_t)(items[i] - 1000), 1);
        } else {
            M_PutNumber(&code, items[i]);
        }
    }
    return code;
}

// Appends an INDEX of one-byte offsets.
static void M_PutIndex(
    M_TABLE *const table, const M_TABLE *const items, const int32_t count)
{
    M_Put(table, (uint32_t)count, 2);
    if (count == 0) {
        return;
    }
    M_Put(table, 1, 1);
    uint32_t offset = 1;
    M_Put(table, offset, 1);
    for (int32_t i = 0; i < count; i++) {
        offset += (uint32_t)items[i].size;
        M_Put(table, offset, 1);
    }
    for (int32_t i = 0; i < count; i++) {
        memcpy(table->bytes + table->size, items[i].bytes, items[i].size);
        table->size += items[i].size;
    }
}

static size_t M_IndexSize(const M_TABLE *const items, const int32_t count)
{
    size_t size = 3 + (size_t)count + 1;
    for (int32_t i = 0; i < count; i++) {
        size += items[i].size;
    }
    return size;
}

static M_TABLE M_BuildCff(void)
{
    const int32_t notdef[] = { M_OP(M_ENDCHAR) };
    const int32_t stem[] = {
        0,
        700,
        M_OP(M_HSTEM),
        100,
        200,
        M_OP(M_VSTEM),
        100,
        0,
        M_OP(M_RMOVETO),
        200,
        0,
        M_OP(M_RLINETO),
        0,
        700,
        M_OP(M_RLINETO),
        -200,
        0,
        M_OP(M_RLINETO),
        M_OP(M_ENDCHAR),
    };
    const M_TABLE glyphs[2] = {
        M_Charstring(notdef, sizeof(notdef) / sizeof(notdef[0])),
        M_Charstring(stem, sizeof(stem) / sizeof(stem[0])),
    };
    // The Private DICT: BlueValues -10 0 690 700, as deltas.
    M_TABLE private_dict = {};
    const int32_t blues[] = { -10, 10, 690, 10 };
    for (size_t i = 0; i < 4; i++) {
        M_PutNumber(&private_dict, blues[i]);
    }
    M_Put(&private_dict, 6, 1);
    // The Top DICT points at the CharStrings and Private DICT behind it,
    // the String and Global Subr INDEXes, both empty.
    const M_TABLE name = { { 'A' }, 1 };
    const size_t top_size = 11;
    const size_t charstrings =
        4 + M_IndexSize(&name, 1) + 3 + 2 + top_size + 2 + 2;
    const size_t private_at = charstrings + M_IndexSize(glyphs, 2);
    M_TABLE top = {};
    M_PutNumber(&top, (int32_t)charstrings);
    M_Put(&top, 17, 1);
    M_PutNumber(&top, (int32_t)private_dict.size);
    M_PutNumber(&top, (int32_t)private_at);
    M_Put(&top, 18, 1);
    CHECK_EQ_INT((int32_t)top.size, (int32_t)top_size);

    M_TABLE table = {};
    M_Put(&table, 0x01000401, 4);
    M_PutIndex(&table, &name, 1);
    M_PutIndex(&table, &top, 1);
    M_PutIndex(&table, nullptr, 0);
    M_PutIndex(&table, nullptr, 0);
    CHECK_EQ_INT((int32_t)table.size, (int32_t)charstrings);
    M_PutIndex(&table, glyphs, 2);
    memcpy(table.bytes + table.size, private_dict.bytes, private_dict.size);
    table.size += private_dict.size;
    return table;
}

// Maps 'I' to glyph 1 with a format 4 subtable of one segment and the
// closing one.
static M_TABLE M_BuildCmap(void)
{
    M_TABLE table = {};
    M_Put(&table, 0, 2);
    M_Put(&table, 1, 2);
    M_Put(&table, 3, 2);
    M_Put(&table, 1, 2);
    M_Put(&table, 12, 4);
    const uint32_t header[] = { 4, 32, 0, 4, 4, 1, 0 };
    for (size_t i = 0; i < 7; i++) {
        M_Put(&table, header[i], 2);
    }
    const uint32_t segments[] = {
        'I', 0xffff, 0, 'I', 0xffff, (uint16_t)(1 - 'I'), 1, 0, 0,
    };
    for (size_t i = 0; i < 9; i++) {
        M_Put(&table, segments[i], 2);
    }
    return table;
}

static M_TABLE M_BuildHead(void)
{
    M_TABLE table = {};
    M_Put(&table, 0x00010000, 4);
    M_Put(&table, 0x00010000, 4);
    M_Put(&table, 0, 4);
    M_Put(&table, 0x5f0f3cf5, 4);
    M_Put(&table, 0, 2);
    M_Put(&table, M_UNITS_PER_EM, 2);
    // The dates, and the bounds 0, 0 to 514, 700.
    M_Put(&table, 0, 4);
    M_Put(&table, 0, 4);
    M_Put(&table, 0, 4);
    M_Put(&table, 0, 4);
    M_Put(&table, 0, 4);
    M_Put(&table, M_ADVANCE, 2);
    M_Put(&table, 700, 2);
    // The fields from macStyle on.
    const uint32_t tail[] = { 0, 8, 2, 0, 0 };
    for (size_t i = 0; i < 5; i++) {
        M_Put(&table, tail[i], 2);
    }
    return table;
}

static M_TABLE M_BuildHhea(void)
{
    M_TABLE table = {};
    M_Put(&table, 0x00010000, 4);
    const int32_t fields[] = { 800, -200, 0, M_ADVANCE, 0, 0, 300, 1, 0, 0 };
    for (size_t i = 0; i < 10; i++) {
        M_Put(&table, (uint16_t)fields[i], 2);
    }
    for (size_t i = 0; i < 5; i++) {
        M_Put(&table, 0, 2);
    }
    M_Put(&table, 2, 2);
    return table;
}

static M_TABLE M_BuildHmtx(void)
{
    M_TABLE table = {};
    M_Put(&table, 500, 2);
    M_Put(&table, 0, 2);
    M_Put(&table, M_ADVANCE, 2);
    M_Put(&table, 100, 2);
    return table;
}

static M_TABLE M_BuildMaxp(void)
{
    M_TABLE table = {};
    M_Put(&table, 0x00005000, 4);
    M_Put(&table, 2, 2);
    return table;
}

// A name table without names.
static M_TABLE M_BuildName(void)
{
    M_TABLE table = {};
    M_Put(&table, 0, 2);
    M_Put(&table, 0, 2);
    M_Put(&table, 6, 2);
    return table;
}

// A post table of version 3, without glyph names.
static M_TABLE M_BuildPost(void)
{
    M_TABLE table = {};
    M_Put(&table, 0x00030000, 4);
    for (size_t i = 0; i < 7; i++) {
        M_Put(&table, 0, 4);
    }
    return table;
}

// Returns the font, which Mem_Free releases, with its tables in tag order.
static uint8_t *M_BuildFont(size_t *const size)
{
    const char *const tags[M_TABLE_COUNT] = {
        "CFF ", "cmap", "head", "hhea", "hmtx", "maxp", "name", "post",
    };
    const M_TABLE tables[M_TABLE_COUNT] = {
        M_BuildCff(),  M_BuildCmap(), M_BuildHead(), M_BuildHhea(),
        M_BuildHmtx(), M_BuildMaxp(), M_BuildName(), M_BuildPost(),
    };
    size_t total = 12 + 16 * M_TABLE_COUNT;
    for (size_t i = 0; i < M_TABLE_COUNT; i++) {
        total += (tables[i].size + 3) & ~(size_t)3;
    }
    uint8_t *const font = Mem_AllocZ(total);
    M_TABLE directory = {};
    M_Put(&directory, 0x4f54544f, 4);
    M_Put(&directory, M_TABLE_COUNT, 2);
    M_Put(&directory, 128, 2);
    M_Put(&directory, 3, 2);
    M_Put(&directory, 0, 2);
    size_t offset = 12 + 16 * M_TABLE_COUNT;
    for (size_t i = 0; i < M_TABLE_COUNT; i++) {
        memcpy(directory.bytes + directory.size, tags[i], 4);
        directory.size += 4;
        M_Put(&directory, 0, 4);
        M_Put(&directory, (uint32_t)offset, 4);
        M_Put(&directory, (uint32_t)tables[i].size, 4);
        memcpy(font + offset, tables[i].bytes, tables[i].size);
        offset += (tables[i].size + 3) & ~(size_t)3;
    }
    memcpy(font, directory.bytes, directory.size);
    *size = total;
    return font;
}

// Returns how many columns of the middle row of the stem have ink.
static int32_t M_StemWidth(
    const FONT *const font, const TEXT_STYLE *const style)
{
    IMAGE image;
    CHECK(IS_OK(Text_Render(font, "I", style, &g_HeapAllocator, &image)));
    int32_t width = 0;
    const int32_t y = image.height / 2;
    for (int32_t x = 0; x < image.width; x++) {
        const size_t at = ((size_t)y * (size_t)image.width + (size_t)x) * 4;
        width += image.pixels[at + 3] != 0;
    }
    Image_Free(&image);
    return width;
}

TEST(cff_bold_widens_the_stem_once_by_the_em_rule)
{
    CHECK(IS_OK(Font_Init()));
    size_t size;
    uint8_t *const data = M_BuildFont(&size);
    FONT *font = nullptr;
    CHECK(IS_OK(Font_Open(data, size, 0, M_EM, &font)));
    CHECK(Font_GetCffHints(font) != nullptr);
    TEXT_STYLE style = Text_GetDefaultStyle();
    style.gdi_raster = true;
    const int32_t regular = M_StemWidth(font, &style);
    style.face = TEXT_FACE_BOLD;
    const int32_t bold = M_StemWidth(font, &style);
    CHECK(regular > 0);
    CHECK_EQ_INT(bold, regular + TextCffScan_BoldWidth(M_EM));
    Font_Close(font);
    Mem_Free(data);
    Font_Shutdown();
}

TEST(cff_bold_rounds_the_advance_after_adding_the_em_share)
{
    CHECK(IS_OK(Font_Init()));
    size_t size;
    uint8_t *const data = M_BuildFont(&size);
    FONT *font = nullptr;
    CHECK(IS_OK(Font_Open(data, size, 0, M_EM, &font)));
    TEXT_STYLE style = Text_GetDefaultStyle();
    style.gdi_raster = true;
    style.face = TEXT_FACE_BOLD;
    int32_t width;
    int32_t height;
    CHECK(IS_OK(Text_Measure(font, "I", &style, &width, &height)));
    const double scaled = (double)M_ADVANCE * M_EM / M_UNITS_PER_EM;
    const double bold = scaled + TextCffScan_BoldAdvance(M_EM);
    CHECK_EQ_INT(width, (int32_t)floor(bold + 0.5));
    CHECK_EQ_INT(width, 21);
    Font_Close(font);
    Mem_Free(data);
    Font_Shutdown();
}
