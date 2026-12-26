#include "tests/test.h"
#include "tests/th02/th02_tram.h"
#include "th02/display/text.h"

#include "core/base/arena.h"
#include "core/base/memory.h"
#include "core/io/reader.h"

#include <string.h>

static void M_PutCell(
    const int cell, const uint16_t code, const uint16_t attribute)
{
    const TEXT_GLYPH glyph = TestTram_Glyph(code, false);
    Text_PutGlyph(
        (uint16_t)(cell % TEXT_COLUMNS), (uint16_t)(cell / TEXT_COLUMNS),
        &glyph, attribute);
}

static void M_PutMask(
    const int cell, const uint8_t mask, const uint16_t attribute)
{
    TEXT_GLYPH glyph = { .advance = 8 };
    for (size_t y = 0; y < 16; y++) {
        glyph.rows[y] = (uint16_t)(mask << 8);
    }
    Text_PutGlyph(
        (uint16_t)(cell % TEXT_COLUMNS), (uint16_t)(cell / TEXT_COLUMNS),
        &glyph, attribute);
}

// Hashes text RAM.
static uint64_t M_Snapshot(void)
{
    const uint8_t *const bytes = (const uint8_t *)g_Text->cells;
    uint64_t hash = UINT64_C(14695981039346656037);
    for (size_t i = 0; i < sizeof(g_Text->cells); i++) {
        hash = (hash ^ bytes[i]) * UINT64_C(1099511628211);
    }
    return hash;
}

static bool M_IsBlinkVisible(void)
{
    return g_Text->blink_frame >= 32;
}

// Scans text RAM out with the blink at its first frame that shows or
// hides blinking cells.
static void M_Scan(
    const bool blink_visible, uint8_t *const pixels, const size_t stride)
{
    while (M_IsBlinkVisible() != blink_visible) {
        Text_AdvanceBlink();
    }
    Text_Scanout(pixels, stride);
}

TEST(console_clear_fills_visible_cells_with_the_console_attribute)
{
    static const uint8_t attributes[] = {
        TEXT_CONSOLE_DEFAULT_ATTRIBUTE,
        0x41,
        0xe5,
    };
    for (size_t mode = 0; mode < ARRAY_SIZE(attributes); mode++) {
        TestTram_Fill(0x9999, 0x99);
        Text_InitConsole(attributes[mode]);
        Text_ClearConsole();
        const uint64_t cleared = M_Snapshot();
        for (int i = 0; i < TEST_TRAM_CELLS; i++) {
            M_PutCell(i, 0, attributes[mode]);
        }
        CHECK(M_Snapshot() == cleared);
    }
}

TEST(display_clock_matches_measured_blink_intervals_without_mutating_text)
{
    static const uint16_t transitions[] = { 32, 128, 160, 256, 288 };

    Text_InitRam();
    TEXT_GLYPH bank[256] = {};
    bank[1].rows[0] = 0xffff;
    Text_SetGaiji(bank);
    Text_PutGaiji(0, 0, 1, 0xe3);
    Text_PutGaiji(2, 0, 1, 0xe1);
    const uint64_t saved = M_Snapshot();
    uint8_t *const pixels = Mem_Alloc(640 * 400);
    bool visible = false;
    size_t next = 0;
    for (uint16_t frame = 0; frame < 300; frame++) {
        if (next < ARRAY_SIZE(transitions) && frame == transitions[next]) {
            visible = !visible;
            next++;
        }
        CHECK(M_IsBlinkVisible() == visible);
        Text_Scanout(pixels, 640);
        CHECK_EQ_INT(pixels[0], visible ? 8 : 0);
        CHECK_EQ_INT(pixels[15], visible ? 8 : 0);
        CHECK_EQ_INT(pixels[16], 8);
        CHECK_EQ_INT(pixels[31], 8);
        Text_AdvanceBlink();
    }
    CHECK_EQ_INT(next, ARRAY_SIZE(transitions));
    CHECK(g_Text->visible);
    CHECK(M_Snapshot() == saved);
    Mem_Free(pixels);
}

TEST(hidden_text_keeps_blinking_and_the_blink_wraps_after_128_edges)
{
    Text_InitRam();
    CHECK_EQ_INT(g_Text->blink_frame, 0);
    CHECK(g_Text->visible);
    Text_SetVisible(false);
    for (size_t edge = 1; edge < 32; edge++) {
        Text_AdvanceBlink();
        CHECK(!M_IsBlinkVisible());
    }
    Text_AdvanceBlink();
    CHECK(M_IsBlinkVisible());
    for (size_t edge = 33; edge < 128; edge++) {
        Text_AdvanceBlink();
        CHECK(M_IsBlinkVisible());
    }
    Text_AdvanceBlink();
    CHECK_EQ_INT(g_Text->blink_frame, 0);
    CHECK(!g_Text->visible);
    uint8_t *const pixels = Mem_Alloc(640 * 400);
    memset(pixels, 0xa5, 640 * 400);
    Text_PutGaiji(0, 0, 1, 0xe1);
    Text_Scanout(pixels, 640);
    for (size_t i = 0; i < 640 * 400; i++) {
        CHECK_EQ_INT(pixels[i], 0);
    }
    Mem_Free(pixels);
}

TEST(clear_blanks_every_cell_with_the_attribute)
{
    TestTram_Fill(0xa5a5, 0xa5);
    Text_InitRam();
    const uint64_t initial = M_Snapshot();
    TestTram_Fill(0, 0);
    CHECK(M_Snapshot() == initial);
    TestTram_Fill(0xa5a5, 0xa5);
    Text_Clear(0x34);
    const uint64_t cleared = M_Snapshot();
    for (int cell = 0; cell < TEST_TRAM_CELLS; cell++) {
        M_PutCell(cell, 0, 0x34);
    }
    CHECK(M_Snapshot() == cleared);
}

TEST(gaiji_writes_take_both_halves_from_the_bank_and_spill_across_rows)
{
    Text_InitRam();
    TestTram_SetGaiji();
    Text_PutGaiji(79, 0, 0x7f, 0x34e1);
    Text_PutGaiji(79, 24, 128, 0x21);
    Text_PutGaiji(0, 0, 0, 0xe1);
    Text_PutGaiji(2, 0, 255, 0xe1);
    const uint64_t written = M_Snapshot();
    Text_InitRam();
    M_PutCell(79, 0x7f56, 0xe1);
    M_PutCell(80, 0xff56, 0xe1);
    M_PutCell(1999, 0x57, 0x21);
    M_PutCell(0, 0x56, 0xe1);
    M_PutCell(1, 0x8056, 0xe1);
    M_PutCell(2, 0x7f57, 0xe1);
    M_PutCell(3, 0xff57, 0xe1);
    CHECK(M_Snapshot() == written);
}

TEST(gaiji_strings_keep_overlap)
{
    Text_InitRam();
    TestTram_SetGaiji();
    const uint8_t glyphs[] = { 1, 128, 255, 0, 2 };
    Text_PutGaijiText(78, 0, glyphs, 0xabcd);
    const uint16_t expected[] = {
        0x0156, 0x8156, 0x0057, 0x8057, 0x7f57, 0xff57,
    };
    const uint64_t written = M_Snapshot();
    const uint8_t empty[] = { 0 };
    Text_PutGaijiText(0, 0, empty, 0);
    CHECK(M_Snapshot() == written);
    Text_InitRam();
    for (int cell = 0; cell < 6; cell++) {
        M_PutCell(78 + cell, expected[cell], 0xcd);
    }
    CHECK(M_Snapshot() == written);
}

TEST(attribute_boxes_preserve_codes_and_other_cells)
{
    TestTram_Fill(0xa5a5, 0xa5);
    Text_FillAttributes(4, 1, 51, 23, 0x0501);
    Text_FillAttributes(79, 24, 79, 24, 0x8021);
    const uint64_t filled = M_Snapshot();
    for (int cell = 0; cell < TEST_TRAM_CELLS; cell++) {
        const int x = cell % 80;
        const int y = cell / 80;
        const uint16_t expected = cell == 1999 //
            ? 0x21
            : x >= 4 && x <= 51 && y >= 1 && y <= 23 //
                ? 0x01
                : 0xa5;
        M_PutCell(cell, 0xa5a5, expected);
    }
    CHECK(M_Snapshot() == filled);
}

TEST(scanout_draws_masks_with_hidden_reverse_blink_and_cross_cell_lines)
{
    Text_InitRam();
    M_PutMask(0, 0, 0xe5);
    M_PutMask(1, 0x20, 0x63);
    M_PutMask(2, 0, 0x29);
    M_PutMask(3, 0, 0x81);
    M_PutMask(4, 0, 0x11);
    M_PutMask(5, 0, 0x44);
    M_PutMask(6, 0x80, 0xe0);
    uint8_t *const pixels = Mem_Alloc(640 * 400);
    M_Scan(false, pixels, 640);
    for (size_t y = 0; y < 16; y++) {
        const uint8_t *const line = pixels + y * 640;
        for (size_t x = 0; x < 8; x++) {
            CHECK_EQ_INT(line[x], 8);
            CHECK_EQ_INT(line[8 + x], 0);
            CHECK_EQ_INT(line[40 + x], 3);
            CHECK_EQ_INT(line[48 + x], 0);
        }
        CHECK_EQ_INT(line[36], 1);
    }
    for (size_t x = 16; x < 32; x++) {
        CHECK_EQ_INT(
            pixels[15 * 640 + x],
            x >= 20 && x < 24 //
                ? 2
                : x >= 24 && x < 28 //
                    ? 5
                    : 0);
    }
    M_Scan(true, pixels, 640);
    CHECK_EQ_INT(pixels[10], 4);
    CHECK_EQ_INT(pixels[9], 0);
    Mem_Free(pixels);
}

TEST(scanout_keeps_the_stride_tail_and_text_ram)
{
    Text_InitRam();
    M_PutMask(0, 0xff, 0xe1);
    M_PutMask(80, 0x01, 0xe1);
    const uint64_t before = M_Snapshot();
    uint8_t *const pixels = Mem_Alloc(648 * 400);
    memset(pixels, 0xa5, 648 * 400);
    M_Scan(true, pixels, 648);
    CHECK_EQ_INT(pixels[0], 8);
    CHECK_EQ_INT(pixels[15 * 648 + 7], 8);
    CHECK_EQ_INT(pixels[16 * 648], 0);
    CHECK_EQ_INT(pixels[16 * 648 + 7], 8);
    for (size_t y = 0; y < 400; y++) {
        for (size_t x = 640; x < 648; x++) {
            CHECK_EQ_INT(pixels[y * 648 + x], 0xa5);
        }
    }
    CHECK(M_Snapshot() == before);
    Mem_Free(pixels);
}

TEST(blink_follows_elapsed_display_time_between_game_vsyncs)
{
    Text_InitRam();
    Text_SetVisible(false);
    Text_SampleClock(551000);
    CHECK(!M_IsBlinkVisible());
    Text_SampleClock(552000);
    CHECK(M_IsBlinkVisible());
    Text_SampleClock(2252000);
    CHECK(M_IsBlinkVisible());
    Text_SampleClock(2254000);
    CHECK(!M_IsBlinkVisible());
    CHECK(!g_Text->visible);
}

static RESULT M_Read(
    const TEXT_FONT *const font, const uint8_t *const bytes, const size_t size,
    ARENA *const arena, FONTS_TRAM_TEXT *const text)
{
    READER reader;
    Reader_OpenBuffer(&reader, bytes, size, nullptr);
    const RESULT result = FontAssets_ReadTramText(
        &reader, size, font, Arena_Allocator(arena), text);
    Reader_Close(&reader);
    return result;
}

TEST(original_text_keeps_source_byte_reveal_boundaries)
{
    TEXT_FONT font = TestTram_OpenFont();
    ARENA arena;
    Arena_Create(&arena, "original text", 8192);
    uint8_t bytes[] = { 'A', 0x82, 0xa0, 0xb1, 0 };
    FONTS_TRAM_TEXT text;
    CHECK(Result_Ignore(M_Read(&font, bytes, sizeof(bytes), &arena, &text)));
    CHECK_EQ_INT(text.count, 3);
    CHECK_EQ_INT(text.glyphs[0].full.advance, 8);
    CHECK_EQ_INT(text.glyphs[0].source_end, 1);
    CHECK_EQ_INT(text.glyphs[1].full.advance, 16);
    CHECK_EQ_INT(text.glyphs[1].partial.advance, 16);
    CHECK_EQ_INT(text.glyphs[1].source_end, 3);
    CHECK_EQ_INT(text.glyphs[2].source_end, 4);

    Text_InitRam();
    const size_t used = arena.used;
    Text_PutText(79, 0, &text, 2, 0xabe1);
    CHECK_EQ_INT(TestTram_Code(79), 'A');
    CHECK_EQ_INT(TestTram_Code(80), 0x6102);
    CHECK_EQ_INT(TestTram_Code(81), 0x6182);
    CHECK_EQ_INT(TestTram_Code(82), 0);
    CHECK_EQ_INT(TestTram_Attribute(81), 0xe1);
    CHECK_EQ_INT(TestTram_Attribute(82), 0);
    Text_PutText(79, 0, &text, UINT16_MAX, 0x21);
    CHECK_EQ_INT(TestTram_Code(80), 0x2204);
    CHECK_EQ_INT(TestTram_Code(81), 0x2284);
    CHECK_EQ_INT(TestTram_Code(82), 0xb1);
    CHECK_EQ_INT(TestTram_Attribute(82), 0x21);
    static TEST_TRAM before;
    TestTram_Read(&before);
    Text_PutText(0, 0, &text, 0, 0);
    CHECK(TestTram_Equals(&before));
    Text_PutText(79, 24, &text, UINT16_MAX, 0x41);
    CHECK_EQ_INT(TestTram_Code(1999), 'A');
    CHECK(TestTram_Equals(&before) == false);
    CHECK_EQ_INT(arena.used, used);
    Arena_Free(&arena);
    FontRom_Free(font.rom);
}

TEST(noncanonical_original_selectors_keep_their_own_cells)
{
    TEXT_FONT font = TestTram_OpenFont();
    ARENA arena;
    Arena_Create(&arena, "text aliases", 4096);
    const uint8_t bytes[] = { 0x87, 0x90, 0x81, 0xe0 };
    FONTS_TRAM_TEXT text;
    CHECK(Result_Ignore(M_Read(&font, bytes, sizeof(bytes), &arena, &text)));
    CHECK_EQ_INT(text.count, 2);
    Text_InitRam();
    Text_PutText(0, 0, &text, UINT16_MAX, 0xe1);
    CHECK_EQ_INT(TestTram_Code(0), 0x700d);
    CHECK_EQ_INT(TestTram_Code(1), 0x708d);
    CHECK_EQ_INT(TestTram_Code(2), 0x6202);
    CHECK_EQ_INT(TestTram_Code(3), 0x6282);
    CHECK_EQ_INT(text.glyphs[0].source_end, 2);
    CHECK_EQ_INT(text.glyphs[1].source_end, 4);
    Arena_Free(&arena);
    FontRom_Free(font.rom);
}

TEST(field_boundaries_and_zero_termination_do_not_read_following_bytes)
{
    TEXT_FONT font = TestTram_OpenFont();
    ARENA arena;
    Arena_Create(&arena, "bounded text", 4096);
    const uint8_t bytes[] = { 'A', 0, 0xff, 'B' };
    FONTS_TRAM_TEXT text;
    READER reader;
    Reader_OpenBuffer(&reader, bytes, sizeof(bytes), nullptr);
    CHECK(Result_Ignore(FontAssets_ReadTramText(
        &reader, 3, &font, Arena_Allocator(&arena), &text)));
    CHECK_EQ_INT(text.count, 1);
    CHECK_EQ_INT(Reader_Tell(&reader), 3);
    CHECK_EQ_INT(Reader_ReadU8(&reader), 'B');
    Reader_Close(&reader);
    CHECK(Result_Ignore(M_Read(&font, nullptr, 0, &arena, &text)));
    CHECK(text.glyphs == nullptr && text.count == 0);
    Arena_Free(&arena);
    FontRom_Free(font.rom);
}

TEST(invalid_original_text_leaves_no_final_allocations)
{
    TEXT_FONT font = TestTram_OpenFont();
    ARENA arena;
    Arena_Create(&arena, "invalid original text", 4096);
    const uint8_t truncated[] = { 0x82 };
    const uint8_t invalid[] = { 0x82, 0x20 };
    const uint8_t extension[] = { 0xfd, 'A' };
    FONTS_TRAM_TEXT text;
    CHECK(!Result_Ignore(
        M_Read(&font, truncated, sizeof(truncated), &arena, &text)));
    CHECK(
        !Result_Ignore(M_Read(&font, invalid, sizeof(invalid), &arena, &text)));
    CHECK(!Result_Ignore(
        M_Read(&font, extension, sizeof(extension), &arena, &text)));
    const TEXT_FONT missing = {};
    CHECK(!Result_Ignore(M_Read(&missing, truncated, 0, &arena, &text)));
    CHECK(text.glyphs == nullptr && text.count == 0);
    CHECK_EQ_INT(arena.used, 0);
    READER reader;
    Reader_OpenBuffer(&reader, nullptr, 0, nullptr);
    const ALLOCATOR *const allocator = Arena_Allocator(&arena);
    CHECK(!Result_Ignore(
        FontAssets_ReadTramText(&reader, 1, &font, allocator, &text)));
    CHECK(!Result_Ignore(
        FontAssets_ReadTramText(&reader, 65536, &font, allocator, &text)));
    Reader_Close(&reader);
    CHECK_EQ_INT(arena.used, 0);
    Arena_Free(&arena);
    FontRom_Free(font.rom);
}

TEST(single_glyph_writes_keep_neighbors_and_set_both_wide_attributes)
{
    TestTram_Fill(0xa5, 0xa5);
    const TEXT_GLYPH blank = { .advance = 8 };
    Text_PutGlyph(39, 24, &blank, 0xe1);
    CHECK_EQ_INT(TestTram_Code(24 * 80 + 39), 0);
    CHECK_EQ_INT(TestTram_Attribute(24 * 80 + 39), 0xe1);
    CHECK_EQ_INT(TestTram_Code(24 * 80 + 40), 0xa5);
    CHECK_EQ_INT(TestTram_Code(24 * 80 + 38), 0xa5);
    const TEXT_GLYPH wide = TestTram_Glyph(0x2204, true);
    Text_PutGlyph(78, 0, &wide, 0x43);
    CHECK_EQ_INT(TestTram_Code(78), 0x2204);
    CHECK_EQ_INT(TestTram_Code(79), 0x2284);
    CHECK_EQ_INT(TestTram_Attribute(78), 0x43);
    CHECK_EQ_INT(TestTram_Attribute(79), 0x43);
    CHECK_EQ_INT(TestTram_Code(80), 0xa5);
}

TEST(tram_glyphs_take_their_ank_cell)
{
    TEXT_FONT font = TestTram_OpenFont();
    TEXT_GLYPH glyph;
    CHECK(Result_Ignore(FontAssets_LoadTramGlyph(&font, 'V', &glyph)));
    CHECK_EQ_INT(glyph.advance, 8);
    CHECK_EQ_INT(glyph.rows[0], 0x5600);
    CHECK_EQ_INT(glyph.rows[1], 0);
    FontRom_Free(font.rom);
    const TEXT_FONT missing = {};
    CHECK(!Result_Ignore(FontAssets_LoadTramGlyph(&missing, 'V', &glyph)));
}

// Draws あ as a glyph whose top row is 0xc000, and nothing else.
static bool M_Fallback(const uint32_t code_point, TEXT_GLYPH *const glyph)
{
    memset(glyph, 0, sizeof(*glyph));
    glyph->rows[0] = 0xc000;
    glyph->advance = 16;
    return code_point == 0x3042;
}

TEST(labels_put_n_before_m)
{
    Text_InitRam();
    TEXT_GLYPH bank[256] = {};
    for (size_t id = 0; id < 256; id++) {
        bank[id].rows[0] = (uint16_t)(id << 8);
    }
    Text_SetGaiji(bank);
    CHECK_EQ_INT(Text_PutLabel(0, 0, "AMNZ 09", 0xe1), 14);
    const uint8_t expected[] = { 0xaa, 0xb7, 0xb6, 0xc3, 0xcf, 0xa0, 0xa9 };
    for (size_t i = 0; i < ARRAY_SIZE(expected); i++) {
        CHECK_EQ_INT(g_Text->cells[0][i * 2].rows[0], expected[i]);
    }
}

TEST(labels_measure_two_cells_a_character)
{
    CHECK_EQ_INT(Text_MeasureLabel(""), 0);
    CHECK_EQ_INT(Text_MeasureLabel("PAUSE MENU"), 20);
    CHECK_EQ_INT(Text_MeasureLabel("MENÚ あ"), 12);
}

TEST(labels_of_any_length_draw_other_characters_from_the_fallback)
{
    Text_InitRam();
    TEXT_GLYPH bank[256] = {};
    bank[GAIJI_LETTER_A].rows[0] = 0x8000;
    Text_SetGaiji(bank);
    Text_SetFallback(M_Fallback);
    // 45 characters, past the original's 15 bytes and the row's 40 cells.
    const char text[] =
        "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAあé"
        "AAAAAAAAAAAAA";
    CHECK_EQ_INT(Text_PutLabel(0, 0, text, 0xe1), 90);
    CHECK_EQ_INT(g_Text->cells[0][58].rows[0], 0x80);
    CHECK_EQ_INT(g_Text->cells[0][60].rows[0], 0xc0);
    CHECK_EQ_INT(g_Text->cells[0][62].rows[0], 0);
    CHECK_EQ_INT(g_Text->cells[1][8].rows[0], 0x80);
    Text_SetFallback(nullptr);
    Text_PutLabel(0, 2, "あ", 0xe1);
    CHECK_EQ_INT(g_Text->cells[2][0].rows[0], 0);
}
