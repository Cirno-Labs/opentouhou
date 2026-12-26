#include "tests/test.h"
#include "tests/test_fonts.h"

#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/text.h"
#include "core/text/font_registry.h"

#include <SDL3/SDL.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include <math.h>
#include <string.h>

#ifdef TEST_MS_GOTHIC
    #define M_FAMILY "ＭＳ ゴシック"
#else
    #define M_FAMILY "IPAGothic"
#endif

// Returns the file of the font under test. Mem_Free releases it.
static uint8_t *M_ReadFont(size_t *const size)
{
#ifdef TEST_MS_GOTHIC
    return TestFonts_ReadFile(TestFonts_RequireMsGothic(), size);
#else
    return TestFonts_Read(TEST_FONT_GOTHIC, size);
#endif
}

// Starts text for a case. In the MS Gothic build it first skips the case
// when the font is missing, before anything is set up.
static void M_Init(void)
{
#ifdef TEST_MS_GOTHIC
    TestFonts_RequireMsGothic();
#endif
    CHECK(IS_OK(Font_Init()));
}

// Adds data to the registry, where it wins M_FAMILY, and opens its face of
// M_FAMILY. The fonts that the registry had stay open, as their data stays
// until M_Shutdown.
static FONT *M_OpenData(
    const uint8_t *const data, const size_t size, const float pixel_height)
{
    CHECK(IS_OK(FontRegistry_Add("font under test", data, size)));
    FONT *font = nullptr;
    CHECK(IS_OK(FontRegistry_Open(M_FAMILY, pixel_height, &font)));
    return font;
}

// Adds the font under test to the registry, as M_OpenData does, and opens
// it.
static RESULT M_Open(const float pixel_height, FONT **const out)
{
    size_t size;
    uint8_t *const data = M_ReadFont(&size);
    const RESULT added = FontRegistry_Add("font under test", data, size);
    Mem_Free(data);
    MUST(added);
    return FontRegistry_Open(M_FAMILY, pixel_height, out);
}

// Forgets the fonts of the registry and shuts text down, after the test
// has freed its fonts.
static void M_Shutdown(void)
{
    FontRegistry_Reset(false);
    Font_Shutdown();
}

// Returns the table of the first face of the font in data with tag, or
// nullptr.
static uint8_t *M_Table(uint8_t *const data, const char *const tag)
{
    const uint8_t *const directory = memcmp(data, "ttcf", 4) == 0
        ? data + TestFonts_ReadU32Be(data + 12)
        : data;
    const int32_t count = directory[4] << 8 | directory[5];
    for (int32_t i = 0; i < count; i++) {
        const uint8_t *const record = directory + 12 + i * 16;
        if (memcmp(record, tag, 4) == 0) {
            return data + TestFonts_ReadU32Be(record + 8);
        }
    }
    return nullptr;
}

// Returns the units per em of the font under test.
static int32_t M_Units(void)
{
    size_t size;
    uint8_t *const data = M_ReadFont(&size);
    const uint8_t *const head = M_Table(data, "head");
    const int32_t units = head[18] << 8 | head[19];
    Mem_Free(data);
    return units;
}

TEST(default_font_renders_japanese)
{
    M_Init();
    FONT *font = nullptr;
    CHECK(IS_OK(M_Open(16, &font)));
    TEXT_STYLE style = Text_GetDefaultStyle();
    style.color = (GFX_COLOR) { 31, 127, 211, 192 };
    int32_t width;
    int32_t height;
    CHECK(IS_OK(Text_Measure(font, "東方紅魔郷", &style, &width, &height)));
    CHECK(width > 0 && height > 0);
    IMAGE image;
    CHECK(IS_OK(
        Text_Render(font, "東方紅魔郷", &style, &g_HeapAllocator, &image)));
    CHECK_EQ_INT(image.width, width);
    CHECK_EQ_INT(image.height, height);
    size_t visible = 0;
    for (int32_t i = 0; i < image.width * image.height; i++) {
        const uint8_t *const pixel = image.pixels + (size_t)i * 4;
        if (pixel[3] != 0) {
            visible++;
            CHECK_EQ_INT(pixel[0], 31);
            CHECK_EQ_INT(pixel[1], 127);
            CHECK_EQ_INT(pixel[2], 211);
            CHECK(pixel[3] <= 192);
        }
    }
    CHECK(visible > 100);
    Image_Free(&image);
    Font_Close(font);
    M_Shutdown();
}

TEST(shadow_offsets_and_width_scale)
{
    M_Init();
    FONT *font = nullptr;
    CHECK(IS_OK(M_Open(16, &font)));
    TEXT_STYLE style = Text_GetDefaultStyle();
    IMAGE original;
    CHECK(
        IS_OK(Text_Render(font, "Reimu", &style, &g_HeapAllocator, &original)));
    style.width_scale = 2;
    style.shadow = (GFX_COLOR) { 255, 0, 0, 255 };
    style.shadow_x = -4;
    style.shadow_y = 3;
    int32_t width;
    int32_t height;
    CHECK(IS_OK(Text_Measure(font, "Reimu", &style, &width, &height)));
    IMAGE styled;
    CHECK(IS_OK(Text_Render(font, "Reimu", &style, &g_HeapAllocator, &styled)));
    CHECK_EQ_INT(styled.width, original.width * 2 + 4);
    CHECK_EQ_INT(styled.height, original.height + 3);
    CHECK_EQ_INT(width, styled.width);
    CHECK_EQ_INT(height, styled.height);
    bool red = false;
    bool white = false;
    for (int32_t i = 0; i < styled.width * styled.height; i++) {
        const uint8_t *const pixel = styled.pixels + (size_t)i * 4;
        red |= pixel[0] != 0 && pixel[1] == 0 && pixel[3] != 0;
        white |= pixel[0] == 255 && pixel[1] == 255 && pixel[3] != 0;
    }
    CHECK(red && white);
    Image_Free(&styled);
    Image_Free(&original);
    Font_Close(font);
    M_Shutdown();
}

TEST(empty_and_invalid_text)
{
    M_Init();
    FONT *font = nullptr;
    CHECK(IS_OK(M_Open(15, &font)));
    TEXT_STYLE style = Text_GetDefaultStyle();
    int32_t width = -1;
    int32_t height = -1;
    CHECK(IS_OK(Text_Measure(font, "", &style, &width, &height)));
    CHECK_EQ_INT(width, 0);
    CHECK_EQ_INT(height, 0);
    IMAGE image;
    CHECK(IS_OK(Text_Render(font, "", &style, &g_HeapAllocator, &image)));
    CHECK(image.pixels == nullptr);
    style.width_scale = NAN;
    CHECK(!Result_Ignore(
        Text_Render(font, "a", &style, &g_HeapAllocator, &image)));
    CHECK(image.pixels == nullptr);
    Font_Close(font);
    M_Shutdown();
}

TEST(invalid_font_and_size)
{
    FONT *font = nullptr;
    CHECK(!Result_Ignore(M_Open(15, &font)));
    CHECK(font == nullptr);
    M_Init();
    CHECK(!Result_Ignore(M_Open(0, &font)));
    CHECK(font == nullptr);
    M_Shutdown();
}

TEST(measure_matches_glyph_bounds)
{
    M_Init();
    FONT *font = nullptr;
    CHECK(IS_OK(M_Open(15, &font)));
    TEXT_STYLE style = Text_GetDefaultStyle();
    style.width_scale = 0.75f;
    style.shadow = (GFX_COLOR) { 0, 0, 0, 255 };
    style.shadow_x = -3;
    style.shadow_y = -2;
    const char *const strings[] = { "東方", "Á", "j", " " };
    for (size_t i = 0; i < sizeof(strings) / sizeof(strings[0]); i++) {
        int32_t width;
        int32_t height;
        CHECK(IS_OK(Text_Measure(font, strings[i], &style, &width, &height)));
        IMAGE image;
        CHECK(IS_OK(
            Text_Render(font, strings[i], &style, &g_HeapAllocator, &image)));
        CHECK_EQ_INT(width, image.width);
        CHECK_EQ_INT(height, image.height);
        Image_Free(&image);
    }
    Font_Close(font);
    M_Shutdown();
}

TEST(resize_uses_loaded_font_data)
{
    M_Init();
    FONT *font = nullptr;
    CHECK(IS_OK(M_Open(15, &font)));
    const TEXT_STYLE style = Text_GetDefaultStyle();
    int32_t width;
    int32_t height;
    CHECK(IS_OK(Text_Measure(font, "東方", &style, &width, &height)));
    CHECK(IS_OK(Font_SetSize(font, 30)));
    int32_t resized_width;
    int32_t resized_height;
    CHECK(IS_OK(
        Text_Measure(font, "東方", &style, &resized_width, &resized_height)));
    CHECK(resized_width > width);
    CHECK(resized_height > height);
    CHECK(!Result_Ignore(Font_SetSize(font, NAN)));
    Font_Close(font);
    M_Shutdown();
}

// Sets the Windows ascent and descent of the first face of the font in
// data.
static void M_SetCell(
    uint8_t *const data, const int32_t ascent, const int32_t descent)
{
    uint8_t *const table = M_Table(data, "OS/2");
    CHECK(table != nullptr);
    table[74] = (uint8_t)(ascent >> 8);
    table[75] = (uint8_t)ascent;
    table[76] = (uint8_t)(descent >> 8);
    table[77] = (uint8_t)descent;
}

// Opens the font under test with the Windows ascent and descent of its
// first face set, at pixel_height.
static FONT *M_LoadWithCell(
    const int32_t ascent, const int32_t descent, const float pixel_height)
{
    size_t size;
    uint8_t *const data = M_ReadFont(&size);
    M_SetCell(data, ascent, descent);
    FONT *const font = M_OpenData(data, size, pixel_height);
    Mem_Free(data);
    return font;
}

// Opens the font under test with a cell of its em, at pixel_height.
static FONT *M_LoadWithEmCell(const float pixel_height)
{
    const int32_t units = M_Units();
    return M_LoadWithCell(units - units / 8, units / 8, pixel_height);
}

TEST(the_font_cell_is_its_em)
{
    M_Init();
    FONT *const bundled = M_LoadWithEmCell(30);
    FONT *const em = M_LoadWithCell(0, 0, 30);
    const TEXT_STYLE style = Text_GetDefaultStyle();
    IMAGE expected;
    IMAGE image;
    CHECK(IS_OK(Text_Render(
        em, "Night Sign 霊夢", &style, &g_HeapAllocator, &expected)));
    CHECK(IS_OK(Text_Render(
        bundled, "Night Sign 霊夢", &style, &g_HeapAllocator, &image)));
    CHECK_EQ_INT(image.width, expected.width);
    CHECK_EQ_INT(image.height, expected.height);
    CHECK(
        memcmp(
            image.pixels, expected.pixels,
            (size_t)image.width * (size_t)image.height * 4)
        == 0);
    Image_Free(&image);
    Image_Free(&expected);
    Font_Close(em);
    Font_Close(bundled);
    M_Shutdown();
}

TEST(rounded_cells_use_whole_em_pixels_and_windows_baselines)
{
    M_Init();
    // Cells of 1.5 em give a 20-pixel em at 30 pixels.
    const int32_t units = M_Units();
    FONT *const font = M_LoadWithCell(units * 11 / 10, units * 4 / 10, 30);
    FONT *const em = M_LoadWithCell(0, 0, 20);
    FONT *const low_ascent = M_LoadWithCell(units / 2, units, 30);
    int32_t offset;
    int32_t low_offset;
    CHECK(IS_OK(Font_SetSizeRounded(font, 30, &offset)));
    CHECK(IS_OK(Font_SetSizeRounded(low_ascent, 30, &low_offset)));
    CHECK_EQ_INT(low_offset - offset, -12);
    TEXT_STYLE style = Text_GetDefaultStyle();
    style.face = TEXT_FACE_BOLD;
    IMAGE expected;
    IMAGE image;
    CHECK(IS_OK(Text_Render(
        em, "Night Sign 霊夢", &style, &g_HeapAllocator, &expected)));
    CHECK(IS_OK(Text_Render(
        font, "Night Sign 霊夢", &style, &g_HeapAllocator, &image)));
    CHECK_EQ_INT(image.width, expected.width);
    CHECK_EQ_INT(image.height, expected.height);
    CHECK(
        memcmp(
            image.pixels, expected.pixels,
            (size_t)image.width * (size_t)image.height * 4)
        == 0);
    Image_Free(&image);
    Image_Free(&expected);
    CHECK(!Result_Ignore(Font_SetSizeRounded(font, NAN, &offset)));
    CHECK(!Result_Ignore(Font_SetSizeRounded(font, 30, nullptr)));
    Font_Close(low_ascent);
    Font_Close(em);
    Font_Close(font);
    M_Shutdown();
}

static void M_PutU16(uint8_t *const at, const uint32_t value)
{
    at[0] = (uint8_t)(value >> 8);
    at[1] = (uint8_t)value;
}

// Writes over the GSUB table of the font in data a table whose feature
// liga, for the script latn, forms the glyph ligature from first and
// second.
static void M_WriteLigature(
    uint8_t *const data, const uint32_t first, const uint32_t second,
    const uint32_t ligature)
{
    // The header, the script list (10) with latn, its script (18) and
    // language system (22), the feature list (30) with liga and its
    // feature (38), the lookup list (44) and its ligature lookup (48), its
    // subtable (56) with coverage (64), ligature set (70) and ligature
    // (74), whose glyph and second component come last.
    static const uint8_t table[] = {
        0x00, 0x01, 0x00, 0x00, 0x00, 0x0a, 0x00, 0x1e, 0x00, 0x2c, //
        0x00, 0x01, 'l',  'a',  't',  'n',  0x00, 0x08, //
        0x00, 0x04, 0x00, 0x00, //
        0x00, 0x00, 0xff, 0xff, 0x00, 0x01, 0x00, 0x00, //
        0x00, 0x01, 'l',  'i',  'g',  'a',  0x00, 0x08, //
        0x00, 0x00, 0x00, 0x01, 0x00, 0x00, //
        0x00, 0x01, 0x00, 0x04, //
        0x00, 0x04, 0x00, 0x00, 0x00, 0x01, 0x00, 0x08, //
        0x00, 0x01, 0x00, 0x08, 0x00, 0x01, 0x00, 0x0e, //
        0x00, 0x01, 0x00, 0x01, 0x00, 0x00, //
        0x00, 0x01, 0x00, 0x04, //
        0x00, 0x00, 0x00, 0x02, 0x00, 0x00, //
    };
    uint8_t *const gsub = M_Table(data, "GSUB");
    CHECK(gsub != nullptr);
    memcpy(gsub, table, sizeof(table));
    M_PutU16(gsub + 68, first);
    M_PutU16(gsub + 74, ligature);
    M_PutU16(gsub + 78, second);
}

static uint32_t M_GlyphIndex(const FONT *const font, const uint32_t c)
{
    return FT_Get_Char_Index(Font_GetRasterFace(font), c);
}

// Renders text with GDI's raster.
static IMAGE M_RenderGdi(FONT *const font, const char *const text)
{
    TEXT_STYLE style = Text_GetDefaultStyle();
    style.gdi_raster = true;
    IMAGE image;
    CHECK(IS_OK(Text_Render(font, text, &style, &g_HeapAllocator, &image)));
    return image;
}

static bool M_SamePixels(const IMAGE *const a, const IMAGE *const b)
{
    return a->width == b->width && a->height == b->height
        && memcmp(a->pixels, b->pixels, (size_t)a->width * a->height * 4) == 0;
}

// U+3040, which no font has, stands for a code point that the font lacks.
#define M_MISSING "\u3040"

TEST(gdi_raster_draws_latin_runs_with_ligatures)
{
    M_Init();
    FONT *plain = nullptr;
    CHECK(IS_OK(M_Open(30, &plain)));
    CHECK_EQ_INT(M_GlyphIndex(plain, 0x3040), 0);
    const uint32_t f = M_GlyphIndex(plain, 'f');
    const uint32_t i = M_GlyphIndex(plain, 'i');
    const uint32_t x = M_GlyphIndex(plain, 'x');
    IMAGE fi = M_RenderGdi(plain, "fi" M_MISSING);
    IMAGE xx = M_RenderGdi(plain, "x" M_MISSING);
    IMAGE letters = M_RenderGdi(plain, "fi");
    IMAGE cut = M_RenderGdi(plain, "f\u3042i" M_MISSING);
    size_t size;
    uint8_t *const data = M_ReadFont(&size);
    M_WriteLigature(data, f, i, x);
    FONT *const font = M_OpenData(data, size, 30);
    // In text that holds a code point the font lacks, the ligature x takes
    // the place of f and i, and the text keeps the width of the two
    // letters.
    IMAGE ligature = M_RenderGdi(font, "fi" M_MISSING);
    CHECK_EQ_INT(ligature.width, fi.width);
    CHECK_EQ_INT(ligature.height, xx.height);
    for (int32_t row = 0; row < ligature.height; row++) {
        for (int32_t column = 0; column < ligature.width; column++) {
            const size_t at = (size_t)row * (size_t)ligature.width + column;
            const uint8_t alpha = ligature.pixels[at * 4 + 3];
            uint8_t expected = 0;
            if (column < xx.width) {
                expected = xx.pixels[((size_t)row * xx.width + column) * 4 + 3];
            }
            CHECK_EQ_INT(alpha, expected);
        }
    }
    // Text that the font draws on its own keeps its letters.
    IMAGE unshaped = M_RenderGdi(font, "fi");
    CHECK(M_SamePixels(&unshaped, &letters));
    // A code point of another script ends the run of Latin letters.
    IMAGE apart = M_RenderGdi(font, "f\u3042i" M_MISSING);
    CHECK(M_SamePixels(&apart, &cut));
    Image_Free(&apart);
    Image_Free(&unshaped);
    Image_Free(&ligature);
    Image_Free(&cut);
    Image_Free(&letters);
    Image_Free(&xx);
    Image_Free(&fi);
    Font_Close(font);
    Font_Close(plain);
    Mem_Free(data);
    M_Shutdown();
}

// Turns every point of the glyph index of the font in data off-curve.
static void M_TakeOffCurve(uint8_t *const data, const uint32_t index)
{
    const uint8_t *const head = M_Table(data, "head");
    const uint8_t *const loca = M_Table(data, "loca");
    uint8_t *const glyf = M_Table(data, "glyf");
    CHECK(head != nullptr && loca != nullptr && glyf != nullptr);
    const bool long_loca = head[51] != 0;
    const uint32_t offset = long_loca
        ? TestFonts_ReadU32Be(loca + index * 4)
        : (uint32_t)(loca[index * 2] << 8 | loca[index * 2 + 1]) * 2;
    uint8_t *const glyph = glyf + offset;
    const int32_t contours = glyph[0] << 8 | glyph[1];
    CHECK(contours > 0 && contours < 0x8000);
    const uint8_t *const last = glyph + 10 + (contours - 1) * 2;
    const int32_t points = (last[0] << 8 | last[1]) + 1;
    const uint8_t *const length = glyph + 10 + contours * 2;
    uint8_t *flag = glyph + 12 + contours * 2 + (length[0] << 8 | length[1]);
    for (int32_t point = 0; point < points;) {
        *flag &= (uint8_t)~0x01;
        const bool repeat = (*flag & 0x08) != 0;
        point += 1 + (repeat ? flag[1] : 0);
        flag += repeat ? 2 : 1;
    }
}

TEST(gdi_raster_draws_contours_of_only_off_curve_points)
{
    M_Init();
    FONT *plain = nullptr;
    CHECK(IS_OK(M_Open(30, &plain)));
    const uint32_t o = M_GlyphIndex(plain, 'O');
    size_t size;
    uint8_t *const data = M_ReadFont(&size);
    M_TakeOffCurve(data, o);
    FONT *const font = M_OpenData(data, size, 30);
    // Each contour of O turns into a rounder one through the points
    // implied between its off-curve points, and still draws.
    IMAGE image = M_RenderGdi(font, "O");
    size_t visible = 0;
    for (int32_t i = 0; i < image.width * image.height; i++) {
        visible += image.pixels[(size_t)i * 4 + 3] != 0;
    }
    CHECK(visible > 50);
    Image_Free(&image);
    Font_Close(font);
    Font_Close(plain);
    Mem_Free(data);
    M_Shutdown();
}

TEST(gdi_raster_uses_quantized_glyph_coverage)
{
    M_Init();
    FONT *font = nullptr;
    CHECK(IS_OK(M_Open(30, &font)));
    int32_t offset;
    CHECK(IS_OK(Font_SetSizeRounded(font, 30, &offset)));
    TEXT_STYLE style = Text_GetDefaultStyle();
    style.face = TEXT_FACE_BOLD;
    style.gdi_raster = true;
    IMAGE image;
    CHECK(IS_OK(Text_Render(font, "東", &style, &g_HeapAllocator, &image)));
    int32_t visible = 0;
    int32_t opaque = 0;
    for (int32_t i = 0; i < image.width * image.height; i++) {
        const uint8_t alpha = image.pixels[(size_t)i * 4 + 3];
        const int32_t level = (alpha * 16 + 127) / 255;
        CHECK_EQ_INT(alpha, (level * 255 + 8) / 16);
        visible += alpha != 0;
        opaque += alpha == 255;
    }
    CHECK(visible > opaque && opaque > 0);
    Image_Free(&image);
    Font_Close(font);
    M_Shutdown();
}

// Renders text with GDI's raster and the given lead.
static IMAGE M_RenderLead(
    FONT *const font, const char *const text, const int32_t lead)
{
    TEXT_STYLE style = Text_GetDefaultStyle();
    style.gdi_raster = true;
    style.lead = lead;
    IMAGE image;
    CHECK(IS_OK(Text_Render(font, text, &style, &g_HeapAllocator, &image)));
    return image;
}

TEST(gdi_lead_keeps_the_ink_left_of_the_pen)
{
    M_Init();
    size_t size;
    uint8_t *const data = TestFonts_Read(TEST_FONT_UI_GOTHIC, &size);
    CHECK(IS_OK(FontRegistry_Add("font with a j", data, size)));
    Mem_Free(data);
    FONT *font = nullptr;
    CHECK(IS_OK(FontRegistry_Open("IPAPGothic", 48, &font)));
    // IPAPGothic's j reaches left of its pen.
    const int32_t lead = 4;
    IMAGE clipped = M_RenderLead(font, "j", 0);
    IMAGE kept = M_RenderLead(font, "j", lead);
    CHECK_EQ_INT(kept.width, clipped.width + lead);
    CHECK_EQ_INT(kept.height, clipped.height);
    int32_t before = 0;
    for (int32_t row = 0; row < kept.height; row++) {
        for (int32_t column = 0; column < kept.width; column++) {
            const size_t at = (size_t)row * (size_t)kept.width + column;
            const uint8_t alpha = kept.pixels[at * 4 + 3];
            if (column < lead) {
                before += alpha != 0;
                continue;
            }
            const size_t from = (size_t)row * (size_t)clipped.width + column;
            CHECK_EQ_INT(alpha, clipped.pixels[(from - lead) * 4 + 3]);
        }
    }
    CHECK(before > 0);
    Image_Free(&kept);
    Image_Free(&clipped);
    Font_Close(font);
    M_Shutdown();
}

// Gives the first and last rows with ink in image and the leftmost inked
// column of each.
static void M_FindInkRows(
    const IMAGE *const image, int32_t *const top, int32_t *const top_left,
    int32_t *const bottom, int32_t *const bottom_left)
{
    *top = -1;
    *top_left = 0;
    *bottom = -1;
    *bottom_left = 0;
    for (int32_t y = 0; y < image->height; y++) {
        for (int32_t x = 0; x < image->width; x++) {
            const size_t pixel = (size_t)y * (size_t)image->width + (size_t)x;
            if (image->pixels[pixel * 4 + 3] < 128) {
                continue;
            }
            if (*top < 0) {
                *top = y;
                *top_left = x;
            }
            *bottom = y;
            *bottom_left = x;
            break;
        }
    }
}

TEST(gdi_italic_slants_by_a_third_and_keeps_the_advances)
{
    M_Init();
    FONT *font = nullptr;
    CHECK(IS_OK(M_Open(30, &font)));
    TEXT_STYLE style = Text_GetDefaultStyle();
    style.gdi_raster = true;
    int32_t width = 0;
    int32_t height = 0;
    CHECK(IS_OK(Text_Measure(font, "Il", &style, &width, &height)));
    style.face = TEXT_FACE_ITALIC;
    int32_t italic_width = 0;
    CHECK(IS_OK(Text_Measure(font, "Il", &style, &italic_width, &height)));
    CHECK_EQ_INT(italic_width, width);
    IMAGE image;
    CHECK(IS_OK(Text_Render(font, "I", &style, &g_HeapAllocator, &image)));
    int32_t top = 0;
    int32_t top_left = 0;
    int32_t bottom = 0;
    int32_t bottom_left = 0;
    M_FindInkRows(&image, &top, &top_left, &bottom, &bottom_left);
    CHECK(top >= 0 && bottom - top > 10);
    // The leftmost inked pixel of a row moves by a third of a pixel per
    // row, so rounding and the antialiased edge put it within a pixel of
    // a third of the rows between.
    const int32_t slant = top_left - bottom_left;
    const int32_t expected = (bottom - top) / 3;
    CHECK(slant >= expected - 1 && slant <= expected + 1);
    Image_Free(&image);
    Font_Close(font);
    M_Shutdown();
}

static int32_t M_Level(
    const IMAGE *const image, const int32_t x, const int32_t y)
{
    if (x < 0 || x >= image->width) {
        return 0;
    }
    const uint8_t alpha =
        image->pixels[((size_t)y * (size_t)image->width + (size_t)x) * 4 + 3];
    return (alpha * 16 + 127) / 255;
}

TEST(gdi_bold_adds_the_levels_one_pixel_left)
{
    M_Init();
    FONT *font = nullptr;
    CHECK(IS_OK(M_Open(30, &font)));
    int32_t offset;
    CHECK(IS_OK(Font_SetSizeRounded(font, 30, &offset)));
    TEXT_STYLE style = Text_GetDefaultStyle();
    style.gdi_raster = true;
    IMAGE regular;
    CHECK(IS_OK(Text_Render(font, "東", &style, &g_HeapAllocator, &regular)));
    style.face = TEXT_FACE_BOLD;
    IMAGE bold;
    CHECK(IS_OK(Text_Render(font, "東", &style, &g_HeapAllocator, &bold)));
    CHECK_EQ_INT(bold.height, regular.height);
    int32_t mismatches = 0;
    int32_t summed = 0;
    for (int32_t y = 0; y < bold.height; y++) {
        for (int32_t x = 0; x < bold.width; x++) {
            const int32_t left = M_Level(&regular, x - 1, y);
            const int32_t here = M_Level(&regular, x, y);
            const int32_t sum = left + here < 16 ? left + here : 16;
            mismatches += M_Level(&bold, x, y) != sum;
            summed += left != 0 && here != 0 && sum < 16;
        }
    }
    CHECK_EQ_INT(mismatches, 0);
    CHECK(summed > 0);
    Image_Free(&bold);
    Image_Free(&regular);
    Font_Close(font);
    M_Shutdown();
}

#ifdef TEST_MS_GOTHIC
// GDI's levels of 禁 in MS Gothic at height 28, from GetGlyphOutline with
// GGO_GRAY4_BITMAP on Windows. Its outline has edges right on sample
// centres, which GDI counts as inside, and thin diagonal tips, where GDI
// adds no dropout samples.
TEST(gdi_raster_samples_the_outline_as_gdi_does)
{
    static const char *const levels[] = {
        "000000683000000009c5000000", "000000cg400000000cg4000000",
        "000000cg400000000cg4000000", "048888ega88804888ega888820",
        "08gggggggggg08gggggggggg40", "048889ggb88804888ggd888820",
        "00000bggg9100000aggg900000", "0001dgggggf5001agggdge4000",
        "007fgdcg6dgd03dgdcg4aggd61", "3eggd1cg40a6aggd1cg407fgf1",
        "1fg900cg4000ag910cg4002aa0", "06200068200024000682000000",
        "00002888888888888888820000", "00004gggggggggggggggg40000",
        "00002888888888888888820000", "00000000000000000000000000",
        "06cccccccccccccccccccccc60", "08gggggggggggggggggggggg80",
        "02444444444agga44444444420", "000000aa0008gg8001c7000000",
        "00002dgg9008gg800cggc40000", "0007fggd3008gg8002dgggd610",
        "05eggga0004agg800008fggg90", "05ggf50000gggg80000019ff10",
        "00a8100000gggg500000000200", "0000000000acc8000000000000",
    };
    M_Init();
    FONT *font = nullptr;
    CHECK(IS_OK(M_Open(28, &font)));
    int32_t offset;
    CHECK(IS_OK(Font_SetSizeRounded(font, 28, &offset)));
    TEXT_STYLE style = Text_GetDefaultStyle();
    style.gdi_raster = true;
    IMAGE image;
    CHECK(IS_OK(Text_Render(font, "禁", &style, &g_HeapAllocator, &image)));
    int32_t mismatches = 0;
    for (int32_t y = 0; y < image.height; y++) {
        for (int32_t x = 0; x < image.width; x++) {
            const int32_t row = y - 2;
            const int32_t column = x - 1;
            const int32_t rows = (int32_t)ARRAY_SIZE(levels);
            const int32_t columns = (int32_t)strlen(levels[0]);
            int32_t want = 0;
            if (row >= 0 && row < rows && column >= 0 && column < columns) {
                const char level = levels[row][column];
                want = level <= '9' ? level - '0' : level - 'a' + 10;
            }
            mismatches += M_Level(&image, x, y) != want;
        }
    }
    CHECK_EQ_INT(mismatches, 0);
    Image_Free(&image);
    Font_Close(font);
    M_Shutdown();
}

// GDI's levels of y in MS Gothic at height 28, from GetGlyphOutline with
// GGO_GRAY4_BITMAP on Windows: its top is row 8 of the cell and its tail
// reaches the cell's last row, 27, below SDL_ttf's baseline and height.
TEST(gdi_raster_draws_down_to_the_cell_bottom)
{
    static const char *const levels[] = {
        "442000000343", "cga000000dg9", "6gf100002gg4", "1fg600007gf0",
        "0agb0000cga0", "05gg2001gg50", "00eg7006gf00", "009gd00bga00",
        "002gg30fg600", "000dg95gg100", "0006geagb000", "0001gggg6000",
        "0000aggg1000", "00005ggb0000", "00000eg70000", "00000fg20000",
        "00007gd00000", "0989gg600000", "0cgggb000000", "058860000000",
    };
    M_Init();
    FONT *font = nullptr;
    CHECK(IS_OK(M_Open(28, &font)));
    int32_t offset = 0;
    CHECK(IS_OK(Font_SetSizeRounded(font, 28, &offset)));
    TEXT_STYLE style = Text_GetDefaultStyle();
    style.gdi_raster = true;
    IMAGE image;
    CHECK(IS_OK(Text_Render(font, "y", &style, &g_HeapAllocator, &image)));
    CHECK(image.height + offset >= 28);
    int32_t width = 0;
    int32_t height = 0;
    CHECK(IS_OK(Text_Measure(font, "y", &style, &width, &height)));
    CHECK_EQ_INT(height, image.height);
    const int32_t rows = (int32_t)ARRAY_SIZE(levels);
    const int32_t columns = (int32_t)strlen(levels[0]);
    int32_t mismatches = 0;
    for (int32_t y = 0; y < image.height; y++) {
        const int32_t row = y + offset - 8;
        for (int32_t x = 0; x < image.width; x++) {
            const int32_t column = x - 1;
            int32_t want = 0;
            if (row >= 0 && row < rows && column >= 0 && column < columns) {
                const char level = levels[row][column];
                want = level <= '9' ? level - '0' : level - 'a' + 10;
            }
            mismatches += M_Level(&image, x, y) != want;
        }
    }
    CHECK_EQ_INT(mismatches, 0);
    Image_Free(&image);
    Font_Close(font);
    M_Shutdown();
}
#endif

// Values of GDI on Windows, painting MS Gothic on a 16-bit DIB section.
TEST(gdi_paint_uses_gdis_sixteen_bit_weights)
{
    // The five-bit text color, surface color, level and painted color.
    const uint8_t cases[][4] = {
        { 31, 0, 2, 12 },  { 31, 0, 7, 21 },  { 31, 0, 15, 30 },
        { 0, 31, 2, 29 },  { 0, 31, 9, 21 },  { 0, 31, 15, 9 },
        { 10, 20, 9, 17 }, { 20, 10, 9, 17 }, { 30, 3, 5, 19 },
        { 3, 28, 12, 16 }, { 17, 17, 8, 17 }, { 31, 0, 1, 0 },
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        const uint8_t *const c = cases[i];
        const uint8_t text = (uint8_t)(c[0] << 3 | c[0] >> 2);
        const uint8_t painted = (uint8_t)(c[3] << 3 | c[3] >> 2);
        IMAGE glyph = Image_Create(1, 1, &g_HeapAllocator);
        glyph.pixels[3] = (uint8_t)((c[2] * 255 + 8) / 16);
        IMAGE surface = Image_Create(1, 1, &g_HeapAllocator);
        memset(surface.pixels, c[1] << 3 | c[1] >> 2, 3);
        Text_StampGdi(
            &surface, &glyph, 0, 0, (GFX_COLOR) { text, text, text, 255 }, 5);
        CHECK_EQ_INT(surface.pixels[0], painted);
        CHECK_EQ_INT(surface.pixels[2], painted);
        Image_Free(&surface);
        Image_Free(&glyph);
    }
}

// A four-bit surface blends the top four bits of each color, with the
// sixteen-bit weights, and stores the result's top four bits repeated.
TEST(gdi_paint_keeps_four_bits)
{
    // The eight-bit text color, the four-bit surface color, the level and
    // the painted color.
    const uint8_t cases[][4] = {
        { 0xff, 0, 4, 0x88 },  { 0x8f, 0, 15, 0x77 }, { 0x80, 0, 15, 0x77 },
        { 0x00, 15, 9, 0xaa }, { 0xff, 0, 1, 0x00 },  { 0xff, 0, 16, 0xff },
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        const uint8_t *const c = cases[i];
        IMAGE glyph = Image_Create(1, 1, &g_HeapAllocator);
        glyph.pixels[3] = (uint8_t)((c[2] * 255 + 8) / 16);
        IMAGE surface = Image_Create(1, 1, &g_HeapAllocator);
        memset(surface.pixels, c[1] * 17, 3);
        const GFX_COLOR color = { c[0], c[0], c[0], 255 };
        Text_StampGdi(&surface, &glyph, 0, 0, color, 4);
        CHECK_EQ_INT(surface.pixels[0], c[3]);
        CHECK_EQ_INT(surface.pixels[1], c[3]);
        Image_Free(&surface);
        Image_Free(&glyph);
    }
}

TEST(a_tall_cell_shrinks_the_em)
{
    M_Init();
    const int32_t units = M_Units();
    FONT *const tall = M_LoadWithCell(units, units, 30);
    FONT *const half = M_LoadWithEmCell(15);
    const TEXT_STYLE style = Text_GetDefaultStyle();
    int32_t width;
    int32_t height;
    int32_t half_width;
    int32_t half_height;
    CHECK(IS_OK(Text_Measure(tall, "Night Sign", &style, &width, &height)));
    CHECK(IS_OK(
        Text_Measure(half, "Night Sign", &style, &half_width, &half_height)));
    CHECK_EQ_INT(width, half_width);
    CHECK(IS_OK(Font_SetSize(tall, 60)));
    CHECK(IS_OK(Font_SetSize(half, 30)));
    CHECK(IS_OK(Text_Measure(tall, "Night Sign", &style, &width, &height)));
    CHECK(IS_OK(
        Text_Measure(half, "Night Sign", &style, &half_width, &half_height)));
    CHECK_EQ_INT(width, half_width);
    Font_Close(half);
    Font_Close(tall);
    M_Shutdown();
}

// Returns the number of pixels of text that are not transparent.
static int32_t M_CountInk(
    const FONT *const font, const char *const text,
    const TEXT_STYLE *const style)
{
    IMAGE image;
    CHECK(IS_OK(Text_Render(font, text, style, &g_HeapAllocator, &image)));
    int32_t ink = 0;
    for (int32_t i = 0; i < image.width * image.height; i++) {
        ink += image.pixels[(size_t)i * 4 + 3] != 0;
    }
    Image_Free(&image);
    return ink;
}

TEST(faces_change_the_glyphs)
{
    M_Init();
    FONT *font = nullptr;
    CHECK(IS_OK(M_Open(30, &font)));
    TEXT_STYLE style = Text_GetDefaultStyle();
    const int32_t plain = M_CountInk(font, "Reimu", &style);
    style.face = TEXT_FACE_BOLD;
    CHECK(M_CountInk(font, "Reimu", &style) > plain);
    style.face = TEXT_FACE_UNDERLINE;
    CHECK(M_CountInk(font, "Reimu", &style) > plain);
    style.face = TEXT_FACE_ITALIC;
    int32_t width;
    int32_t height;
    int32_t italic_width;
    CHECK(IS_OK(Text_Measure(font, "Reimu", &style, &italic_width, &height)));
    style.face = 0;
    CHECK(IS_OK(Text_Measure(font, "Reimu", &style, &width, &height)));
    CHECK(italic_width >= width);
    CHECK_EQ_INT(M_CountInk(font, "Reimu", &style), plain);
    Font_Close(font);
    M_Shutdown();
}

// Opens the font under test with its first face marked bold, or regular
// when bold is false.
static FONT *M_LoadWeight(const bool bold)
{
    size_t size;
    uint8_t *const data = M_ReadFont(&size);
    uint8_t *const os2 = M_Table(data, "OS/2");
    uint8_t *const head = M_Table(data, "head");
    os2[4] = bold ? 2 : 1;
    os2[5] = bold ? 0xbc : 0x90;
    os2[63] =
        bold ? (uint8_t)((os2[63] | 0x20) & ~0x40) : (uint8_t)(os2[63] & ~0x20);
    head[45] = bold ? (uint8_t)(head[45] | 1) : (uint8_t)(head[45] & ~1);
    FONT *const font = M_OpenData(data, size, 30.0f);
    Mem_Free(data);
    return font;
}

static FONT *M_LoadRegularFont(void)
{
    return M_LoadWeight(false);
}

TEST(bold_on_a_bold_font_changes_nothing)
{
    M_Init();
    FONT *const font = M_LoadWeight(true);
    TEXT_STYLE style = Text_GetDefaultStyle();
    const int32_t plain = M_CountInk(font, "Reimu", &style);
    style.face = TEXT_FACE_BOLD;
    CHECK_EQ_INT(M_CountInk(font, "Reimu", &style), plain);
    Font_Close(font);
    M_Shutdown();
}

TEST(synthetic_bold_advances_one_pixel_per_glyph_at_every_size)
{
    M_Init();
    FONT *const font = M_LoadRegularFont();
    const int32_t sizes[] = { 8, 15, 30, 60 };
    for (size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
        CHECK(IS_OK(Font_SetSize(font, (float)sizes[i])));
        TEXT_STYLE style = Text_GetDefaultStyle();
        int32_t regular;
        int32_t bold;
        int32_t height;
        CHECK(IS_OK(Text_Measure(font, "      ", &style, &regular, &height)));
        style.face = TEXT_FACE_BOLD;
        CHECK(IS_OK(Text_Measure(font, "      ", &style, &bold, &height)));
        CHECK_EQ_INT(bold, regular + 6);
        IMAGE image;
        CHECK(IS_OK(
            Text_Render(font, "      ", &style, &g_HeapAllocator, &image)));
        CHECK_EQ_INT(image.width, bold);
        CHECK_EQ_INT(image.height, height);
        Image_Free(&image);
    }
    Font_Close(font);
    M_Shutdown();
}

TEST(synthetic_bold_moves_glyphs_without_scaling_their_pixels)
{
    M_Init();
    FONT *const font = M_LoadRegularFont();
    TEXT_STYLE style = Text_GetDefaultStyle();
    style.face = TEXT_FACE_BOLD;
    int32_t space;
    int32_t height;
    CHECK(IS_OK(Text_Measure(font, " ", &style, &space, &height)));
    IMAGE single;
    IMAGE repeated;
    IMAGE markup;
    CHECK(IS_OK(Text_Render(font, "I", &style, &g_HeapAllocator, &single)));
    CHECK(IS_OK(Text_Render(font, "I I", &style, &g_HeapAllocator, &repeated)));
    style.face = 0;
    CHECK(IS_OK(Text_RenderMarkup(
        font, "<b$I I>", &style, nullptr, &g_HeapAllocator, &markup)));
    CHECK_EQ_INT(markup.width, repeated.width);
    CHECK_EQ_INT(markup.height, repeated.height);
    CHECK(
        memcmp(
            markup.pixels, repeated.pixels,
            (size_t)markup.width * (size_t)markup.height * 4)
        == 0);
    CHECK(repeated.width >= space * 2 + single.width);
    for (int32_t y = 0; y < single.height; y++) {
        for (int32_t x = 0; x < single.width; x++) {
            const size_t from =
                ((size_t)y * (size_t)single.width + (size_t)x) * 4;
            const size_t first =
                ((size_t)y * (size_t)repeated.width + (size_t)x) * 4;
            const size_t last = first + (size_t)space * 8;
            CHECK_EQ_INT(repeated.pixels[first + 3], single.pixels[from + 3]);
            CHECK_EQ_INT(repeated.pixels[last + 3], single.pixels[from + 3]);
        }
    }
    Image_Free(&markup);
    Image_Free(&repeated);
    Image_Free(&single);
    Font_Close(font);
    M_Shutdown();
}

TEST(synthetic_bold_keeps_shaped_text_and_decorations_within_its_bounds)
{
    M_Init();
    FONT *const font = M_LoadRegularFont();
    TEXT_STYLE style = Text_GetDefaultStyle();
    style.face = TEXT_FACE_BOLD | TEXT_FACE_ITALIC | TEXT_FACE_UNDERLINE;
    style.width_scale = 0.75f;
    style.shadow = (GFX_COLOR) { 0, 0, 0, 255 };
    style.shadow_x = -2;
    style.shadow_y = 1;
    const char *const strings[] = { "Á Â", "霊夢 A", "שלום", "مرحبا" };
    for (size_t i = 0; i < sizeof(strings) / sizeof(strings[0]); i++) {
        int32_t width;
        int32_t height;
        CHECK(IS_OK(Text_Measure(font, strings[i], &style, &width, &height)));
        IMAGE image;
        CHECK(IS_OK(
            Text_Render(font, strings[i], &style, &g_HeapAllocator, &image)));
        CHECK_EQ_INT(image.width, width);
        CHECK_EQ_INT(image.height, height);
        Image_Free(&image);
    }
    Font_Close(font);
    M_Shutdown();
}

static int32_t M_Width(const FONT *const font, const char *const text)
{
    const TEXT_STYLE style = Text_GetDefaultStyle();
    int32_t width;
    int32_t height;
    CHECK(IS_OK(
        Text_MeasureMarkup(font, text, &style, nullptr, &width, &height)));
    return width;
}

// Returns the first column of image with ink, or -1.
static int32_t M_FirstInk(const IMAGE *const image)
{
    for (int32_t x = 0; x < image->width; x++) {
        for (int32_t y = 0; y < image->height; y++) {
            if (image->pixels
                    [((size_t)y * (size_t)image->width + (size_t)x) * 4 + 3]
                != 0) {
                return x;
            }
        }
    }
    return -1;
}

static FONT *M_OpenMarkupFont(void)
{
    M_Init();
    FONT *font = nullptr;
    CHECK(IS_OK(M_Open(30, &font)));
    return font;
}

TEST(a_line_without_markup_renders_as_plain_text)
{
    FONT *const font = M_OpenMarkupFont();
    TEXT_STYLE style = Text_GetDefaultStyle();
    style.shadow = (GFX_COLOR) { 0, 0, 0, 255 };
    style.shadow_x = 3;
    style.shadow_y = 2;
    IMAGE plain;
    IMAGE markup;
    CHECK(
        IS_OK(Text_Render(font, "霊夢 <b>", &style, &g_HeapAllocator, &plain)));
    CHECK(IS_OK(Text_RenderMarkup(
        font, "霊夢 <b>", &style, nullptr, &g_HeapAllocator, &markup)));
    CHECK_EQ_INT(markup.width, plain.width);
    CHECK_EQ_INT(markup.height, plain.height);
    CHECK(
        memcmp(
            markup.pixels, plain.pixels,
            (size_t)plain.width * (size_t)plain.height * 4)
        == 0);
    int32_t width;
    int32_t height;
    int32_t plain_width;
    int32_t plain_height;
    CHECK(IS_OK(Text_MeasureMarkup(
        font, "霊夢 <b>", &style, nullptr, &width, &height)));
    CHECK(IS_OK(
        Text_Measure(font, "霊夢 <b>", &style, &plain_width, &plain_height)));
    CHECK_EQ_INT(width, plain_width);
    CHECK_EQ_INT(height, plain_height);
    Image_Free(&markup);
    Image_Free(&plain);
    Font_Close(font);
    M_Shutdown();
}

TEST(center_aligns_the_text_in_its_column)
{
    FONT *const font = M_OpenMarkupFont();
    const int32_t column = M_Width(font, "Youkai of the Dusk");
    const int32_t text = M_Width(font, "Rumia");
    CHECK_EQ_INT(M_Width(font, "<c$Rumia$Youkai of the Dusk>"), column);
    CHECK_EQ_INT(
        M_Width(font, "<c$Rumia$Youkai of the Dusk>!"),
        column + M_Width(font, "!"));
    const TEXT_STYLE style = Text_GetDefaultStyle();
    IMAGE image;
    IMAGE alone;
    CHECK(IS_OK(Text_RenderMarkup(
        font, "<c$Rumia$Youkai of the Dusk>", &style, nullptr, &g_HeapAllocator,
        &image)));
    CHECK(IS_OK(Text_Render(font, "Rumia", &style, &g_HeapAllocator, &alone)));
    CHECK_EQ_INT(
        M_FirstInk(&image), column / 2 - text / 2 + M_FirstInk(&alone));
    Image_Free(&alone);
    Image_Free(&image);
    Font_Close(font);
    M_Shutdown();
}

TEST(right_aligns_the_text_at_the_column_end)
{
    FONT *const font = M_OpenMarkupFont();
    const int32_t column = M_Width(font, "12345678");
    const int32_t text = M_Width(font, "Reimu:");
    CHECK_EQ_INT(M_Width(font, "<r$Reimu:$12345678>"), column);
    const TEXT_STYLE style = Text_GetDefaultStyle();
    IMAGE image;
    IMAGE alone;
    CHECK(IS_OK(Text_RenderMarkup(
        font, "<r$Reimu:$12345678>", &style, nullptr, &g_HeapAllocator,
        &image)));
    CHECK(IS_OK(Text_Render(font, "Reimu:", &style, &g_HeapAllocator, &alone)));
    CHECK_EQ_INT(M_FirstInk(&image), column - text + M_FirstInk(&alone));
    Image_Free(&alone);
    Image_Free(&image);
    Font_Close(font);
    M_Shutdown();
}

TEST(an_empty_column_ends_at_the_line_width)
{
    FONT *const font = M_OpenMarkupFont();
    const int32_t text = M_Width(font, "Rumia");
    CHECK_EQ_INT(M_Width(font, "<c$Rumia$>"), text);
    TEXT_STYLE style = Text_GetDefaultStyle();
    style.line_width = 200;
    int32_t width;
    int32_t height;
    CHECK(IS_OK(Text_MeasureMarkup(
        font, "<c$Rumia$>", &style, nullptr, &width, &height)));
    CHECK_EQ_INT(width, 200);
    IMAGE image;
    IMAGE alone;
    CHECK(IS_OK(Text_RenderMarkup(
        font, "<c$Rumia$>", &style, nullptr, &g_HeapAllocator, &image)));
    CHECK(IS_OK(Text_Render(font, "Rumia", &style, &g_HeapAllocator, &alone)));
    CHECK_EQ_INT(M_FirstInk(&image), 100 - text / 2 + M_FirstInk(&alone));
    Image_Free(&alone);
    Image_Free(&image);
    Font_Close(font);
    M_Shutdown();
}

// Returns the width of text measured with style and tabs.
static int32_t M_TabbedWidth(
    const FONT *const font, const char *const text,
    const TEXT_STYLE *const style, TEXT_TABS *const tabs)
{
    int32_t width;
    int32_t height;
    CHECK(IS_OK(Text_MeasureMarkup(font, text, style, tabs, &width, &height)));
    return width;
}

TEST(a_tab_stop_holds_between_lines)
{
    FONT *const font = M_OpenMarkupFont();
    const int32_t reimu = M_Width(font, "Reimu  ");
    const int32_t marisa = M_Width(font, "Marisa  ");
    const int32_t stop = reimu > marisa ? reimu : marisa;
    TEXT_TABS tabs = {};
    TEXT_STYLE style = Text_GetDefaultStyle();
    style.line_width = 400;
    CHECK_EQ_INT(
        M_TabbedWidth(font, "<ts$Reimu  $Marisa  >Morning", &style, &tabs),
        M_Width(font, "Morning"));
    CHECK_EQ_INT(tabs.count, 1);
    CHECK_EQ_INT(tabs.stops[0], stop);
    // A column without a third parameter ends at the tab stop.
    CHECK_EQ_INT(
        M_TabbedWidth(font, "<l$>x", &style, &tabs), stop + M_Width(font, "x"));
    CHECK_EQ_INT(M_TabbedWidth(font, "<r$Reimu  >", &style, &tabs), stop);
    // Past the last tab stop, a command that ends the line reaches the
    // line width.
    CHECK_EQ_INT(M_TabbedWidth(font, "<l$>a<r$b>", &style, &tabs), 400);
    const int32_t pen = stop + M_Width(font, " ");
    const int32_t text = M_Width(font, "Rumia");
    IMAGE image;
    IMAGE alone;
    CHECK(IS_OK(Text_RenderMarkup(
        font, "<l$> <c$Rumia$>", &style, &tabs, &g_HeapAllocator, &image)));
    CHECK(IS_OK(Text_Render(font, "Rumia", &style, &g_HeapAllocator, &alone)));
    CHECK_EQ_INT(
        M_FirstInk(&image),
        pen + (400 - pen) / 2 - text / 2 + M_FirstInk(&alone));
    Image_Free(&alone);
    Image_Free(&image);
    // Without tab stops, the column is the text itself.
    CHECK_EQ_INT(
        M_TabbedWidth(font, "<l$>x", &style, nullptr), M_Width(font, "x"));
    CHECK_EQ_INT(M_TabbedWidth(font, "<r$Reimu  >", &style, nullptr), reimu);
    Font_Close(font);
    M_Shutdown();
}

TEST(a_tab_stop_past_the_set_ones_fills_the_gap_with_zeros)
{
    FONT *const font = M_OpenMarkupFont();
    TEXT_TABS tabs = {};
    const TEXT_STYLE style = Text_GetDefaultStyle();
    const int32_t pen = M_Width(font, "a") + M_Width(font, "b");
    const int32_t end = pen + M_Width(font, "xx");
    CHECK_EQ_INT(M_TabbedWidth(font, "<l$a><l$b><t$xx>", &style, &tabs), end);
    CHECK_EQ_INT(tabs.count, 3);
    CHECK_EQ_INT(tabs.stops[0], 0);
    CHECK_EQ_INT(tabs.stops[1], 0);
    CHECK_EQ_INT(tabs.stops[2], end);
    Font_Close(font);
    M_Shutdown();
}

TEST(left_and_faces_keep_the_text_width)
{
    FONT *const font = M_OpenMarkupFont();
    const int32_t a = M_Width(font, "Reimu");
    const int32_t b = M_Width(font, " Hakurei");
    CHECK_EQ_INT(M_Width(font, "<l$Reimu> Hakurei"), a + b);
    const int32_t bold = M_Width(font, "<ub$Reimu>");
    CHECK(bold >= a + 5);
    CHECK_EQ_INT(M_Width(font, "<ub$Reimu> Hakurei"), bold + b);
    CHECK_EQ_INT(
        M_Width(font, "<l$Reimu$Reimu Hakurei>!"),
        M_Width(font, "Reimu Hakurei") + M_Width(font, "!"));
    Font_Close(font);
    M_Shutdown();
}

TEST(a_spacer_draws_nothing)
{
    FONT *const font = M_OpenMarkupFont();
    CHECK_EQ_INT(
        M_Width(font, "a<s$hidden>b"), M_Width(font, "a") + M_Width(font, "b"));
    CHECK_EQ_INT(M_Width(font, "<s$hidden$column>"), 0);
    const TEXT_STYLE style = Text_GetDefaultStyle();
    IMAGE image;
    CHECK(IS_OK(Text_RenderMarkup(
        font, "<s$hidden>", &style, nullptr, &g_HeapAllocator, &image)));
    CHECK(image.pixels == nullptr);
    Font_Close(font);
    M_Shutdown();
}

TEST(a_translator_note_is_left_out)
{
    FONT *const font = M_OpenMarkupFont();
    CHECK_EQ_INT(M_Width(font, "Hello\x14note"), M_Width(font, "Hello"));
    CHECK_EQ_INT(M_Width(font, "\x14note"), 0);
    Font_Close(font);
    M_Shutdown();
}

TEST(incomplete_markup_is_text)
{
    FONT *const font = M_OpenMarkupFont();
    const TEXT_STYLE style = Text_GetDefaultStyle();
    int32_t width;
    int32_t height;
    CHECK(IS_OK(Text_Measure(font, "<c$a$b", &style, &width, &height)));
    CHECK_EQ_INT(M_Width(font, "<c$a$b"), width);
    CHECK(IS_OK(Text_Measure(font, "<text>", &style, &width, &height)));
    CHECK_EQ_INT(M_Width(font, "<text>"), width);
    CHECK_EQ_INT(
        M_Width(font, "x<c$a>"), M_Width(font, "x") + M_Width(font, "a"));
    Font_Close(font);
    M_Shutdown();
}

TEST(gdi_latin_text_keeps_individual_letters_and_advances)
{
    M_Init();
    FONT *font = nullptr;
    CHECK(IS_OK(M_Open(30, &font)));
    TEXT_STYLE style = Text_GetDefaultStyle();
    style.face = TEXT_FACE_BOLD;
    style.gdi_raster = true;
    const char *const text = "AV Night office";
    IMAGE line;
    CHECK(IS_OK(Text_Render(font, text, &style, &g_HeapAllocator, &line)));
    int32_t pen = 0;
    for (const char *p = text; *p != 0; p++) {
        const char letter[] = { *p, 0 };
        IMAGE glyph;
        CHECK(
            IS_OK(Text_Render(font, letter, &style, &g_HeapAllocator, &glyph)));
        CHECK_EQ_INT(glyph.height, line.height);
        CHECK(pen + glyph.width <= line.width);
        for (int32_t y = 0; y < glyph.height; y++) {
            for (int32_t x = 0; x < glyph.width; x++) {
                CHECK_EQ_INT(
                    line.pixels[((size_t)y * line.width + pen + x) * 4 + 3],
                    glyph.pixels[((size_t)y * glyph.width + x) * 4 + 3]);
            }
        }
        pen += glyph.width;
        Image_Free(&glyph);
    }
    CHECK_EQ_INT(pen, line.width);
    Image_Free(&line);
    Font_Close(font);
    M_Shutdown();
}

// Takes the hinting instructions out of the font in data, as a font that
// ships none, such as thcrap's Aroania.
static void M_StripInstructions(uint8_t *const data)
{
    const int32_t count = data[4] << 8 | data[5];
    for (int32_t i = 0; i < count; i++) {
        uint8_t *const record = data + 12 + i * 16;
        if (memcmp(record, "fpgm", 4) == 0 || memcmp(record, "prep", 4) == 0
            || memcmp(record, "cvt ", 4) == 0) {
            record[0] = 'x';
        }
    }
    uint8_t *const maxp = M_Table(data, "maxp");
    CHECK(maxp != nullptr);
    maxp[26] = 0;
    maxp[27] = 0;
}

TEST(gdi_advances_of_a_font_without_instructions_scale_by_the_cell)
{
    M_Init();
    size_t size;
    uint8_t *const data = TestFonts_Read(TEST_FONT_UI_GOTHIC, &size);
    M_StripInstructions(data);
    uint8_t *const head = M_Table(data, "head");
    CHECK(head != nullptr);
    head[17] &= (uint8_t)~0x10;
    CHECK(IS_OK(FontRegistry_Add("font without instructions", data, size)));
    Mem_Free(data);
    FONT *font = nullptr;
    CHECK(IS_OK(FontRegistry_Open("IPAPGothic", 24, &font)));
    int32_t offset;
    CHECK(IS_OK(Font_SetSizeRounded(font, 24, &offset)));
    CHECK(Font_GetEmSize(font) == 22.0f);
    TEXT_STYLE style = Text_GetDefaultStyle();
    style.gdi_raster = true;
    // Their advances at the em of the cell, 22.31 pixels, rounded: at 22
    // pixels "&" is 15, and the auto-hinter widens "(", "f" and "n" by a
    // pixel.
    const char *const letters[] = { "&", "(", "f", "n" };
    const int32_t advances[] = { 16, 7, 7, 13 };
    for (size_t i = 0; i < sizeof(letters) / sizeof(letters[0]); i++) {
        int32_t width;
        int32_t height;
        CHECK(IS_OK(Text_Measure(font, letters[i], &style, &width, &height)));
        CHECK_EQ_INT(width, advances[i]);
    }
    Font_Close(font);
    M_Shutdown();
}

TEST(gdi_white_text_uses_eight_bit_intensity)
{
    CHECK_EQ_INT(Text_GdiIntensity(0), 0);
    CHECK_EQ_INT(Text_GdiIntensity(16), 0);
    CHECK_EQ_INT(Text_GdiIntensity(32), 104);
    CHECK_EQ_INT(Text_GdiIntensity(128), 189);
    CHECK_EQ_INT(Text_GdiIntensity(255), 255);
}

TEST(gdi_mixed_latin_and_han_keep_individual_glyphs)
{
    M_Init();
    FONT *font = nullptr;
    CHECK(IS_OK(M_Open(32, &font)));
    TEXT_STYLE style = Text_GetDefaultStyle();
    style.face = TEXT_FACE_BOLD;
    style.gdi_raster = true;
    IMAGE line;
    CHECK(IS_OK(Text_Render(font, "A十Vā—", &style, &g_HeapAllocator, &line)));
    const char *const letters[] = { "A", "十", "V", "ā", "—" };
    int32_t pen = 0;
    for (size_t i = 0; i < sizeof(letters) / sizeof(letters[0]); i++) {
        IMAGE glyph;
        CHECK(IS_OK(
            Text_Render(font, letters[i], &style, &g_HeapAllocator, &glyph)));
        CHECK_EQ_INT(glyph.height, line.height);
        CHECK(pen + glyph.width <= line.width);
        for (int32_t y = 0; y < glyph.height; y++) {
            for (int32_t x = 0; x < glyph.width; x++) {
                CHECK_EQ_INT(
                    line.pixels[((size_t)y * line.width + pen + x) * 4 + 3],
                    glyph.pixels[((size_t)y * glyph.width + x) * 4 + 3]);
            }
        }
        pen += glyph.width;
        Image_Free(&glyph);
    }
    CHECK_EQ_INT(pen, line.width);
    Image_Free(&line);
    Font_Close(font);
    M_Shutdown();
}

TEST(gdi_combining_accents_keep_shaped_advances)
{
    M_Init();
    FONT *font = nullptr;
    CHECK(IS_OK(M_Open(32, &font)));
    TEXT_STYLE style = Text_GetDefaultStyle();
    style.face = TEXT_FACE_BOLD;
    style.gdi_raster = true;
    int32_t gdi;
    int32_t shaped;
    int32_t height;
    const char *const texts[] = { "é", "が", "ガ" };
    for (size_t i = 0; i < sizeof(texts) / sizeof(texts[0]); i++) {
        style.gdi_raster = true;
        CHECK(IS_OK(Text_Measure(font, texts[i], &style, &gdi, &height)));
        style.gdi_raster = false;
        CHECK(IS_OK(Text_Measure(font, texts[i], &style, &shaped, &height)));
        CHECK_EQ_INT(gdi, shaped);
    }
    Font_Close(font);
    M_Shutdown();
}

// Checks that fallback, a font whose em is its cell, has the em size em
// and measures "十　あ" as the font under test at that cell height does.
static void M_CheckFallbackEm(const FONT *const fallback, const float em)
{
    CHECK(Font_GetEmSize(fallback) == em);
    FONT *const expected = M_LoadWithEmCell(em);
    TEXT_STYLE style = Text_GetDefaultStyle();
    style.face = TEXT_FACE_BOLD;
    style.gdi_raster = true;
    int32_t width;
    int32_t height;
    int32_t expected_width;
    int32_t expected_height;
    CHECK(IS_OK(Text_Measure(fallback, "十　あ", &style, &width, &height)));
    CHECK(IS_OK(Text_Measure(
        expected, "十　あ", &style, &expected_width, &expected_height)));
    CHECK_EQ_INT(width, expected_width);
    // Compares the lines without GDI's, which reaches down to the cell of
    // the font that fallback is linked to.
    style.gdi_raster = false;
    CHECK(IS_OK(Text_Measure(fallback, "十　あ", &style, &width, &height)));
    CHECK(IS_OK(Text_Measure(
        expected, "十　あ", &style, &expected_width, &expected_height)));
    CHECK_EQ_INT(height, expected_height);
    Font_Close(expected);
}

TEST(fallback_glyphs_take_the_base_em)
{
    M_Init();
    const int32_t units = M_Units();
    FONT *const font = M_LoadWithCell(units, units / 2, 28);
    FONT *const fallback = M_LoadWithEmCell(20);
    Font_SetFallback(font, fallback);
    CHECK(Font_GetEmSize(font) < 28.0f);
    M_CheckFallbackEm(fallback, Font_GetEmSize(font));
    int32_t offset;
    CHECK(IS_OK(Font_SetSizeRounded(font, 28, &offset)));
    CHECK(Font_GetEmSize(font) == 19.0f);
    M_CheckFallbackEm(fallback, 19.0f);
    CHECK(IS_OK(Font_SetSize(font, 35)));
    M_CheckFallbackEm(fallback, Font_GetEmSize(font));
    Font_Close(font);
    M_Shutdown();
}

TEST(default_fallback_glyphs_take_the_em_that_gdi_links)
{
    M_Init();
    const int32_t units = M_Units();
    // Aroania's proportions, and the em sizes at which GDI links MS UI
    // Gothic to it on Windows: Microsoft Sans Serif's em at that cell
    // height, with ems 11 and 13 moved up to 12 and 15 (cells 14 and 16).
    const int32_t ascent = units * 1896 / 2048;
    const int32_t descent = units * 700 / 2048;
    const struct {
        int32_t cell;
        float em;
        float linked;
    } cases[] = {
        { 13, 10.0f, 10.0f }, { 14, 11.0f, 12.0f }, { 16, 13.0f, 15.0f },
        { 17, 13.0f, 14.0f }, { 25, 20.0f, 20.0f }, { 32, 25.0f, 28.0f },
        { 40, 32.0f, 36.0f },
    };
    FONT *const font = M_LoadWithCell(ascent, descent, 32);
    FONT *const fallback = M_LoadWithEmCell(20);
    Font_SetDefaultFallback(font, fallback);
    for (size_t i = 0; i < ARRAY_SIZE(cases); i++) {
        int32_t offset;
        CHECK(IS_OK(Font_SetSizeRounded(font, (float)cases[i].cell, &offset)));
        CHECK(Font_GetEmSize(font) == cases[i].em);
        M_CheckFallbackEm(fallback, cases[i].linked);
    }
    // A fallback whose cell is larger than its em still takes the linked
    // em, since GDI links at an em size.
    FONT *const tall = M_LoadWithCell(units, units / 4, 20);
    Font_SetDefaultFallback(font, tall);
    int32_t offset;
    CHECK(IS_OK(Font_SetSizeRounded(font, 32.0f, &offset)));
    CHECK(Font_GetEmSize(tall) == 28.0f);
    // A fallback that is not on the default list takes the base em.
    FONT *const linked = M_LoadWithEmCell(20);
    Font_SetFallback(font, linked);
    M_CheckFallbackEm(linked, Font_GetEmSize(font));
    Font_Close(font);
    M_Shutdown();
}

// Opens the font under test as M_LoadWithCell does, without character
// maps, so that it maps no text and its fallback draws it all.
static FONT *M_LoadWithoutGlyphs(
    const int32_t ascent, const int32_t descent, const float pixel_height)
{
    size_t size;
    uint8_t *const data = M_ReadFont(&size);
    M_SetCell(data, ascent, descent);
    uint8_t *const cmap = M_Table(data, "cmap");
    CHECK(cmap != nullptr);
    cmap[2] = 0;
    cmap[3] = 0;
    FONT *const font = M_OpenData(data, size, pixel_height);
    Mem_Free(data);
    return font;
}

// Returns the first row of image with ink, or -1.
static int32_t M_FirstInkRow(const IMAGE *const image)
{
    for (int32_t y = 0; y < image->height; y++) {
        for (int32_t x = 0; x < image->width; x++) {
            if (image->pixels
                    [((size_t)y * (size_t)image->width + (size_t)x) * 4 + 3]
                != 0) {
                return y;
            }
        }
    }
    return -1;
}

// Returns the first row with ink of "あ" drawn with font as GDI does.
static int32_t M_StyledKanaTop(const FONT *const font, const uint32_t face)
{
    TEXT_STYLE style = Text_GetDefaultStyle();
    style.face = face;
    style.gdi_raster = true;
    IMAGE image;
    CHECK(IS_OK(Text_Render(font, "あ", &style, &g_HeapAllocator, &image)));
    const int32_t top = M_FirstInkRow(&image);
    Image_Free(&image);
    CHECK(top >= 0);
    return top;
}

static int32_t M_KanaTop(const FONT *const font)
{
    return M_StyledKanaTop(font, 0);
}

TEST(cell_fallback_glyphs_keep_their_own_size_and_baseline)
{
    M_Init();
    const int32_t units = M_Units();
    const int32_t base_ascent = units * 1896 / 2048;
    const int32_t base_descent = units * 700 / 2048;
    const int32_t symbol_ascent = units * 2210 / 2048;
    const int32_t symbol_descent = units * 514 / 2048;
    FONT *const font = M_LoadWithoutGlyphs(base_ascent, base_descent, 48);
    FONT *const fallback = M_LoadWithCell(symbol_ascent, symbol_descent, 48);
    Font_SetCellFallback(font, fallback);
    const int32_t cells[] = { 24, 32, 48 };
    const int32_t drops[] = { 1, 3, 4 };
    const uint32_t faces[] = { 0, TEXT_FACE_UNDERLINE };
    for (size_t i = 0; i < ARRAY_SIZE(cells); i++) {
        FONT *const expected =
            M_LoadWithCell(symbol_ascent, symbol_descent, (float)cells[i]);
        int32_t base_offset;
        int32_t expected_offset;
        CHECK(IS_OK(Font_SetSizeRounded(font, (float)cells[i], &base_offset)));
        CHECK(IS_OK(
            Font_SetSizeRounded(expected, (float)cells[i], &expected_offset)));
        M_CheckFallbackEm(fallback, Font_GetEmSize(expected));
        CHECK_EQ_INT(Font_GetFallbackDrop(font, font), 0);
        CHECK_EQ_INT(Font_GetFallbackDrop(font, fallback), drops[i]);
        for (size_t j = 0; j < ARRAY_SIZE(faces); j++) {
            CHECK_EQ_INT(
                M_StyledKanaTop(font, faces[j]) + base_offset,
                M_StyledKanaTop(expected, faces[j]) + expected_offset);
        }
        Font_Close(expected);
    }
    Font_SetCellFallback(font, nullptr);
    CHECK(Font_GetFallback(font) == nullptr);
    Font_Close(font);
    M_Shutdown();
}

TEST(default_glyphs_after_a_cell_fallback_keep_their_old_placement)
{
    M_Init();
    const int32_t units = M_Units();
    const int32_t ascent = units * 1896 / 2048;
    const int32_t descent = units * 700 / 2048;
    FONT *const expected = M_LoadWithoutGlyphs(ascent, descent, 48);
    FONT *const old_fallback = M_LoadWithEmCell(48);
    Font_SetDefaultFallback(expected, old_fallback);
    FONT *const font = M_LoadWithoutGlyphs(ascent, descent, 48);
    FONT *const symbol =
        M_LoadWithoutGlyphs(units * 2210 / 2048, units * 514 / 2048, 48);
    FONT *const fallback = M_LoadWithEmCell(48);
    Font_SetDefaultFallback(symbol, fallback);
    Font_SetCellFallback(font, symbol);
    const int32_t cells[] = { 24, 32, 48 };
    const uint32_t faces[] = { 0, TEXT_FACE_UNDERLINE };
    for (size_t i = 0; i < ARRAY_SIZE(cells); i++) {
        int32_t offset;
        CHECK(IS_OK(Font_SetSizeRounded(font, (float)cells[i], &offset)));
        CHECK(IS_OK(Font_SetSizeRounded(expected, (float)cells[i], &offset)));
        M_CheckFallbackEm(fallback, Font_GetEmSize(old_fallback));
        CHECK_EQ_INT(
            Font_GetFallbackDrop(font, fallback),
            Font_GetFallbackDrop(expected, old_fallback));
        for (size_t j = 0; j < ARRAY_SIZE(faces); j++) {
            CHECK_EQ_INT(
                M_StyledKanaTop(font, faces[j]),
                M_StyledKanaTop(expected, faces[j]));
        }
    }
    const float unrounded[] = { 24.5f, 31.5f };
    for (size_t i = 0; i < ARRAY_SIZE(unrounded); i++) {
        CHECK(IS_OK(Font_SetSize(font, unrounded[i])));
        CHECK(IS_OK(Font_SetSize(expected, unrounded[i])));
        M_CheckFallbackEm(fallback, Font_GetEmSize(old_fallback));
        CHECK_EQ_INT(M_KanaTop(font), M_KanaTop(expected));
    }
    Font_Close(font);
    Font_Close(expected);
    M_Shutdown();
}

TEST(fallback_glyphs_sit_on_the_base_baseline)
{
    M_Init();
    const int32_t units = M_Units();
    const int32_t ascent = units;
    const int32_t descent = units / 4;
    FONT *const expected = M_LoadWithCell(ascent, descent, 32);
    const int32_t top = M_KanaTop(expected);
    Font_Close(expected);
    // A fallback that rises above the base font and one that sits below it.
    const int32_t shifts[] = { units / 4, -units / 4 };
    for (size_t i = 0; i < sizeof(shifts) / sizeof(shifts[0]); i++) {
        FONT *const font = M_LoadWithoutGlyphs(ascent, descent, 32);
        FONT *const fallback =
            M_LoadWithCell(ascent + shifts[i], descent - shifts[i], 32);
        Font_SetFallback(font, fallback);
        CHECK_EQ_INT(M_KanaTop(font), top);
        Font_Close(font);
    }
    M_Shutdown();
}

TEST(default_fallback_glyphs_drop_as_gdi_draws_them)
{
    M_Init();
    const int32_t units = M_Units();
    // Cell 28, where Microsoft Sans Serif's ascent is 21: a base ascent of
    // 20 (Aroania's proportions), 21 and 23 (Arial's).
    const struct {
        int32_t ascent;
        int32_t descent;
        int32_t drop;
    } cases[] = {
        { units * 1896 / 2048, units * 700 / 2048, 1 },
        { units * 21 / 28, units * 7 / 28, 0 },
        { units * 1854 / 2048, units * 434 / 2048, -1 },
    };
    for (size_t i = 0; i < ARRAY_SIZE(cases); i++) {
        const int32_t ascent = cases[i].ascent;
        const int32_t descent = cases[i].descent;
        FONT *const linked = M_LoadWithoutGlyphs(ascent, descent, 28);
        Font_SetFallback(linked, M_LoadWithCell(ascent, descent, 28));
        CHECK_EQ_INT(Font_GetFallbackDrop(linked, Font_GetFallback(linked)), 0);
        FONT *const font = M_LoadWithoutGlyphs(ascent, descent, 28);
        Font_SetDefaultFallback(font, M_LoadWithCell(ascent, descent, 28));
        CHECK_EQ_INT(
            Font_GetFallbackDrop(font, Font_GetFallback(font)), cases[i].drop);
        CHECK_EQ_INT(M_KanaTop(font), M_KanaTop(linked) + cases[i].drop);
        Font_Close(font);
        Font_Close(linked);
    }
    M_Shutdown();
}

// Holds the GDI advances of bold "あ", "A", "　", "？" and "↓" at 22 pixels
// in a face.
typedef struct {
    const char *family;
    int32_t kana;
    int32_t latin;
    int32_t space;
    int32_t fullwidth;
    int32_t arrow;
} M_ADVANCES;

#ifdef TEST_MS_GOTHIC
// Retail's advances, from GDI.
static const M_ADVANCES m_Advances[] = {
    { "MS Gothic", 23, 12, 23, 23, 23 },
    { "ＭＳ Ｐゴシック", 22, 15, 16, 23, 23 },
    { "MS UI Gothic", 19, 15, 16, 23, 23 },
};
#else
static const M_ADVANCES m_Advances[] = {
    { "IPAGothic", 21, 11, 21, 21, 21 },
    { "IPAPGothic", 19, 14, 21, 15, 21 },
};
#endif

TEST(each_face_has_its_gdi_advances)
{
    M_Init();
    FontRegistry_Reset(false);
    size_t size;
    uint8_t *const data = M_ReadFont(&size);
    CHECK(IS_OK(FontRegistry_Add("font under test", data, size)));
    Mem_Free(data);
#ifndef TEST_MS_GOTHIC
    TestFonts_Add(TEST_FONT_UI_GOTHIC);
#endif
    for (size_t i = 0; i < sizeof(m_Advances) / sizeof(m_Advances[0]); i++) {
        FONT *font = nullptr;
        CHECK(IS_OK(FontRegistry_Open(m_Advances[i].family, 22, &font)));
        TEXT_STYLE style = Text_GetDefaultStyle();
        style.face = TEXT_FACE_BOLD;
        style.gdi_raster = true;
        int32_t width;
        int32_t height;
        CHECK(IS_OK(Text_Measure(font, "あ", &style, &width, &height)));
        CHECK_EQ_INT(width, m_Advances[i].kana);
        CHECK(IS_OK(Text_Measure(font, "A", &style, &width, &height)));
        CHECK_EQ_INT(width, m_Advances[i].latin);
        CHECK(IS_OK(Text_Measure(font, "　", &style, &width, &height)));
        CHECK_EQ_INT(width, m_Advances[i].space);
        CHECK(IS_OK(Text_Measure(font, "？？", &style, &width, &height)));
        CHECK_EQ_INT(width, m_Advances[i].fullwidth * 2);
        CHECK(IS_OK(Text_Measure(font, "↓↓", &style, &width, &height)));
        CHECK_EQ_INT(width, m_Advances[i].arrow * 2);
        Font_Close(font);
    }
    M_Shutdown();
}

// A line of 16 kanji, as th06 draws its comments in two halves, takes MS
// Gothic's width at the cell height 30, 31 pixels a bold kanji or 248 at the
// row's half size: in MS Gothic, and in IPAGothic sized em to cell.
TEST(a_kanji_line_takes_ms_gothics_width_in_the_text_font)
{
    M_Init();
#ifdef TEST_MS_GOTHIC
    size_t size;
    uint8_t *const data = M_ReadFont(&size);
    FontRegistry_Reset(false);
    CHECK(IS_OK(FontRegistry_Add("font under test", data, size)));
    Mem_Free(data);
#else
    TestFonts_UseBuiltin();
#endif
    FONT *font = nullptr;
#ifdef TEST_MS_GOTHIC
    CHECK(IS_OK(FontRegistry_Open("ＭＳ ゴシック", 30, &font)));
#else
    CHECK(IS_OK(FontRegistry_Open("IPAGothic", 30, &font)));
    CHECK(IS_OK(Font_SetEmToCell(font)));
#endif
    int32_t offset_y;
    CHECK(IS_OK(Font_SetSizeRounded(font, 30, &offset_y)));
    TEXT_STYLE style = Text_GetDefaultStyle();
    style.face = TEXT_FACE_BOLD;
    style.gdi_raster = true;
    int32_t width;
    int32_t height;
    CHECK(IS_OK(Text_Measure(
        font, "東方紅魔郷東方紅魔郷東方紅魔郷東", &style, &width, &height)));
    CHECK_EQ_INT(width, 2 * 248);
    Font_Close(font);
    M_Shutdown();
}

#ifdef TEST_MS_GOTHIC
// Returns whether family draws "Reimu 霊夢" as other does.
static bool M_DrawsAs(const char *const family, const char *const other)
{
    FONT *font = nullptr;
    FONT *other_font = nullptr;
    CHECK(IS_OK(FontRegistry_Open(family, 30, &font)));
    CHECK(IS_OK(FontRegistry_Open(other, 30, &other_font)));
    const TEXT_STYLE style = Text_GetDefaultStyle();
    IMAGE image = {};
    IMAGE other_image = {};
    CHECK(IS_OK(
        Text_Render(font, "Reimu 霊夢", &style, &g_HeapAllocator, &image)));
    CHECK(IS_OK(Text_Render(
        other_font, "Reimu 霊夢", &style, &g_HeapAllocator, &other_image)));
    const bool same = image.width == other_image.width
        && image.height == other_image.height
        && memcmp(
               image.pixels, other_image.pixels,
               (size_t)image.width * (size_t)image.height * 4)
            == 0;
    Image_Free(&other_image);
    Image_Free(&image);
    Font_Close(other_font);
    Font_Close(font);
    return same;
}

TEST(an_added_font_changes_the_face_that_draws)
{
    M_Init();
    TestFonts_UseBuiltin();
    FONT *font = nullptr;
    CHECK(!Result_Ignore(FontRegistry_Open("ＭＳ ゴシック", 30, &font)));
    size_t size;
    uint8_t *const data = M_ReadFont(&size);
    CHECK(IS_OK(FontRegistry_Add("msgothic.ttc", data, size)));
    CHECK(!M_DrawsAs("ＭＳ ゴシック", "IPAGothic"));
    CHECK(M_DrawsAs("ＭＳ ゴシック", "MS Gothic"));
    CHECK(!M_DrawsAs("MS UI Gothic", "MS Gothic"));
    Mem_Free(data);
    M_Shutdown();
}
#endif

TEST(gdi_fits_advances_when_the_font_flags_changes_without_instructions)
{
    M_Init();
    size_t size;
    uint8_t *const data = TestFonts_Read(TEST_FONT_UI_GOTHIC, &size);
    M_StripInstructions(data);
    uint8_t *const head = M_Table(data, "head");
    CHECK(head != nullptr);
    head[17] |= 0x10;
    CHECK(IS_OK(FontRegistry_Add("font with fitted advances", data, size)));
    Mem_Free(data);
    FONT *font = nullptr;
    CHECK(IS_OK(FontRegistry_Open("IPAPGothic", 24, &font)));
    int32_t offset;
    CHECK(IS_OK(Font_SetSizeRounded(font, 24, &offset)));
    CHECK(Font_GetEmSize(font) == 22.0f);
    TEXT_STYLE style = Text_GetDefaultStyle();
    style.gdi_raster = true;
    const char *const letters[] = { "&", "(", "f", "n" };
    const int32_t advances[] = { 15, 7, 7, 13 };
    for (size_t i = 0; i < ARRAY_SIZE(letters); i++) {
        int32_t width;
        int32_t height;
        CHECK(IS_OK(Text_Measure(font, letters[i], &style, &width, &height)));
        CHECK_EQ_INT(width, advances[i]);
    }
    Font_Close(font);
    M_Shutdown();
}
