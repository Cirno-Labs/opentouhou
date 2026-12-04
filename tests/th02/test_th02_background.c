#include "tests/test.h"
#include "tests/th02/th02_video.h"
#include "th02/background.h"
#include "th02/display/draw.h"
#include "th02/display/video.h"
#include "th02/playfield.h"

#include "core/base/arena.h"
#include "core/base/memory.h"

#include <string.h>

// A tile sheet of `count` images whose every pixel row holds its row
// number, so a drawn tile shows which of its rows reached the screen.
static const MPN m_NoTiles = {};

static void M_RowSheet(
    uint8_t *const pixels, const size_t count, MPN *const out)
{
    for (size_t image = 0; image < count; image++) {
        for (size_t row = 0; row < 16; row++) {
            memset(pixels + image * 256 + row * 16, (int)row, 16);
        }
    }
    *out = (MPN) { .count = (uint16_t)count, .pixels = pixels };
}

static void M_PaintSource(
    const size_t page, const uint8_t image, const size_t row, const int value)
{
    TestVideo_Set(
        (uint8_t)page, (g_Background->sources[image] + row * 80) * 8,
        (uint8_t)value, 16);
}

TEST(init_clears_every_part)
{
    TestVideo_Init();
    Draw_ChargerInit();
    Background_SetMode(TILE_BLACK);
    Background_MarkAll();
    Background_Mark(0, 32, 16, 16, 16);
    Background_SetScrollRate(2, 4);
    Background_BeginStage(nullptr, nullptr, 3, &m_NoTiles);
    Background_Init();
    const uint8_t *const bytes = (const uint8_t *)g_Background;
    for (size_t i = 0; i < sizeof(*g_Background); i++) {
        CHECK_EQ_INT(bytes[i], 0);
    }
    TestVideo_Free();
}

TEST(stage_begin_keeps_dirty_bytes_and_restores_image_mode)
{
    TestVideo_Init();
    Draw_ChargerInit();
    Background_Init();
    Background_SetMode(TILE_BLACK);
    Background_MarkAll();
    Background_Mark(0, 32, 16, 16, 16);
    Background_BeginStage(nullptr, nullptr, 0, &m_NoTiles);
    CHECK_EQ_INT(g_Background->cache.mode, TILE_IMAGES);
    CHECK_EQ_INT(g_Background->cache.redraw_all, 0);
    CHECK_EQ_INT(g_Background->cache.dirty[0][1], 1);
    CHECK_EQ_INT(g_Background->cache.columns[0], 1);
    TestVideo_Free();
}

TEST(aligned_rectangles_and_vertical_wrap_mark_exact_rows)
{
    Background_Init();
    Background_SetMode(TILE_IMAGES);
    Background_Mark(0, 32, 16, 16, 16);
    CHECK_EQ_INT(g_Background->cache.columns[0], 1);
    CHECK_EQ_INT(g_Background->cache.columns[1], 0);
    CHECK_EQ_INT(g_Background->cache.dirty[0][0], 0);
    CHECK_EQ_INT(g_Background->cache.dirty[0][1], 1);
    CHECK_EQ_INT(g_Background->cache.dirty[0][2], 0);
    Background_Mark(399, 32, 0, 16, 16);
    CHECK_EQ_INT(g_Background->cache.dirty[0][24], 1);
    CHECK_EQ_INT(g_Background->cache.dirty[0][0], 1);
    CHECK_EQ_INT(g_Background->cache.reserved, 0);
}

TEST(cache_aliases_keep_mode_ring_and_redraw_effects)
{
    ARENA arena;
    Arena_Init(&arena, "cache alias drawing", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));
    Draw_ChargerInit();
    Background_Init();
    uint8_t pixels[2 * 256] = {};
    const MPN images = { .count = 2, .pixels = pixels };
    Background_BeginStage(nullptr, nullptr, 0, &images);
    Background_SetMode(TILE_BLACK);
    Background_Mark(0, 32, -9632, 16, 1);
    CHECK_EQ_INT(g_Background->cache.mode, TILE_IMAGES);
    Background_Mark(0, 32, -9616, 16, 1);
    CHECK_EQ_INT(g_Background->cache.images[0][0], 1);
    Background_Mark(0, 400, 1584, 16, 1);
    CHECK_EQ_INT(g_Background->cache.redraw_all, 1);
    for (size_t y = 0; y < 400; y++) {
        TestVideo_Set(0, y * VIDEO_WIDTH + 32, 7, 384);
    }
    M_PaintSource(0, 1, 0, 9);
    Background_RepaintDirty();
    for (size_t y = 0; y < 400; y++) {
        for (size_t x = 32; x < 416; x++) {
            CHECK_EQ_INT(
                g_Video->pages[0][y * VIDEO_WIDTH + x],
                y == 0 && x < 48 ? 9 : 0);
        }
    }
    CHECK_EQ_INT(g_DrawGrcg->mode, 0);
    CHECK_EQ_INT(g_Background->cache.redraw_all, 0);
    CHECK_EQ_INT(g_Background->cache.images[0][0], 1);
    Background_Init();
    Background_SetMode(TILE_IMAGES);
    Background_Mark(0, 48, -16, 16, 1);
    CHECK_EQ_INT(g_Background->cache.dirty[0][24], 1);
    CHECK_EQ_INT(g_Background->cache.columns[0], 0);
    CHECK_EQ_INT(g_Background->cache.columns[1], 1);
    TestVideo_Fill(0, 5);
    Background_RepaintDirty();
    for (size_t pixel = 0; pixel < VIDEO_PAGE_SIZE; pixel++) {
        CHECK_EQ_INT(g_Video->pages[0][pixel], 5);
    }
    Arena_Free(&arena);
}

TEST(flush_uses_column_order_and_black_charger_sequence)
{
    ARENA arena;
    Arena_Init(&arena, "cache copy order", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));
    Draw_ChargerInit();
    Background_Init();
    uint8_t pixels[10 * 256] = {};
    const MPN images = { .count = 10, .pixels = pixels };
    Background_BeginStage(nullptr, nullptr, 0, &images);
    Background_SetMode(TILE_IMAGES);
    Background_SetTile(0, 0, 32, 16, 7);
    Background_SetTile(0, 0, 48, 0, 9);
    CHECK_EQ_INT(g_Background->cache.images[1][0], 7);
    CHECK_EQ_INT(g_Background->cache.images[0][1], 9);
    for (size_t row = 0; row < 16; row++) {
        M_PaintSource(0, 7, row, 3);
        M_PaintSource(0, 9, row, row == 15 ? 12 : 9);
    }
    Background_Mark(0, 32, 16, 16, 16);
    Background_Mark(0, 48, 0, 16, 16);
    CHECK_EQ_INT(g_Background->cache.columns[0], 1);
    CHECK_EQ_INT(g_Background->cache.columns[1], 1);
    Background_RepaintDirty();
    CHECK_EQ_INT(g_Video->pages[0][16 * 640 + 32], 3);
    CHECK_EQ_INT(g_Video->pages[0][48], 9);
    CHECK_EQ_INT(g_Background->cache.columns[0], 0);
    CHECK_EQ_INT(g_Background->cache.dirty[0][1], 0);
    TestVideo_Fill(0, 5);
    Background_SetMode(TILE_BLACK);
    Background_Mark(0, 32, 16, 16, 16);
    Background_RepaintDirty();
    CHECK_EQ_INT(g_Video->pages[0][16 * 640 + 32], 12);
    CHECK_EQ_INT(g_Video->pages[0][16 * 640 + 31], 5);
    CHECK_EQ_INT(g_Video->pages[0][16 * 640 + 48], 5);
    CHECK_EQ_INT(g_DrawGrcg->mode, 0);
    for (size_t plane = 0; plane < 4; plane++) {
        CHECK_EQ_INT(g_DrawGrcg->tiles[plane], 0);
    }
    CHECK_EQ_INT(g_Background->cache.dirty[0][1], 0);
    CHECK_EQ_INT(g_Background->cache.columns[0], 0);
    Background_SetMode(TILE_IMAGES);
    Background_MarkAll();
    Background_Mark(0, 32, 0, 16, 16);
    Background_SetMode(TILE_DISABLED);
    const TILE_CACHE before = g_Background->cache;
    Background_Mark(0, 32, -16, 16, 1);
    CHECK(
        memcmp(&g_Background->cache, &before, sizeof(g_Background->cache))
        == 0);
    Draw_ChargerSetColor(5);
    const GRCG charger = *g_DrawGrcg;
    Background_RepaintDirty();
    CHECK(memcmp(&charger, g_DrawGrcg, sizeof(charger)) == 0);
    CHECK_EQ_INT(g_Video->pages[0][32], 5);
    CHECK_EQ_INT(g_Background->cache.redraw_all, 0);
    CHECK_EQ_INT(g_Background->cache.dirty[0][0], 0);
    Arena_Free(&arena);
}

// The dialogue box slides in over the Extra stage after a tile copy read
// a striped word.
TEST(black_tiles_take_the_last_word_a_tile_copy_read)
{
    ARENA arena;
    Arena_Init(&arena, "black tile latch", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));
    Draw_ChargerInit();
    Background_Init();
    uint8_t pixels[256] = {};
    const MPN images = { .count = 1, .pixels = pixels };
    Background_BeginStage(nullptr, nullptr, 0, &images);
    const uint32_t last_row = (g_Background->sources[0] + 15 * 80) * 8;
    TestVideo_Set(0, last_row, 2, 8);
    TestVideo_Set(0, last_row + 8, 13, 8);
    Background_SetMode(TILE_IMAGES);
    Background_SetTile(1, 0, 32, 16, 0);
    TestVideo_Fill(0, 5);
    Background_SetMode(TILE_BLACK);
    Background_Mark(0, 64, 32, 16, 16);
    Background_RepaintDirty();
    for (size_t y = 0; y < 400; y++) {
        for (size_t x = 32; x < 416; x++) {
            const bool tile = x >= 64 && x < 80 && y >= 32 && y < 48;
            CHECK_EQ_INT(
                g_Video->pages[0][y * 640 + x],
                !tile //
                    ? 5
                    : x < 72 //
                        ? 2
                        : 13);
        }
    }
    for (size_t plane = 0; plane < 4; plane++) {
        CHECK_EQ_INT(g_DrawGrcg->tiles[plane], 0);
    }
    Arena_Free(&arena);
}

TEST(set_tile_with_an_image_past_the_sheet_reads_the_ring_as_an_address)
{
    ARENA arena;
    Arena_Init(&arena, "TH02 tile render test", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));
    TestVideo_Fill(0, 3);
    TestVideo_Fill(1, 12);
    Video_AccessPage(1);
    Video_ShowPage(1);
    Video_SetSplit(123, 45, 67);
    Draw_ChargerInit();
    Background_Init();
    Background_SetMode(TILE_IMAGES);
    Background_SetTile(1, 1, 304, 176, 72);
    CHECK_EQ_INT(g_Background->cache.images[11][17], 72);
    for (size_t row = 0; row < 16; row++) {
        TestVideo_Set(1, (72 + row * 80) * 8, (uint8_t)(row | 0xa0), 16);
    }
    Background_SetTile(1, 1, 400, 384, 255);
    CHECK_EQ_INT(g_Background->cache.images[24][23], 255);
    for (size_t pixel = 0; pixel < VIDEO_PAGE_SIZE; pixel++) {
        CHECK_EQ_INT(g_Video->pages[0][pixel], 3);
    }
    for (size_t row = 0; row < 16; row++) {
        const size_t first = (384 + row) * VIDEO_WIDTH + 400;
        CHECK_EQ_INT(g_Video->pages[1][first - 1], 12);
        for (size_t pixel = 0; pixel < 16; pixel++) {
            CHECK_EQ_INT(g_Video->pages[1][first + pixel], row | 0xa0);
        }
        CHECK_EQ_INT(g_Video->pages[1][first + 16], 12);
    }
    CHECK_EQ_INT(g_Video->pages[1][VIDEO_VISIBLE_SIZE], 12);
    CHECK_EQ_INT(g_Video->visible_page, 1);
    CHECK_EQ_INT(g_Video->first_lines, 123);
    CHECK_EQ_INT(g_Video->first_address, 45);
    CHECK_EQ_INT(g_Video->second_address, 67);
    CHECK_EQ_INT(g_DrawGrcg->mode, 0);
    Arena_Free(&arena);
}

TEST(black_and_disabled_passes_keep_charger_and_page_side_effects)
{
    ARENA arena;
    Arena_Init(&arena, "TH02 black tiles test", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));
    TestVideo_Fill(0, 15);
    TestVideo_Fill(1, 7);

    Draw_ChargerSetColor(11);
    Draw_ChargerSetPlanes(1);
    Background_Init();
    Background_SetMode(TILE_BLACK);
    Background_Mark(0, 32, 16, 16, 16);
    Background_RepaintDirty();
    for (size_t pixel = 0; pixel < VIDEO_PAGE_SIZE; pixel++) {
        const size_t x = pixel % VIDEO_WIDTH;
        const size_t y = pixel / VIDEO_WIDTH;
        CHECK_EQ_INT(
            g_Video->pages[0][pixel],
            x >= 32 && x < 48 && y >= 16 && y < 32 ? 0 : 15);
        CHECK_EQ_INT(g_Video->pages[1][pixel], 7);
    }
    CHECK_EQ_INT(g_DrawGrcg->mode, 0);
    for (size_t plane = 0; plane < 4; plane++) {
        CHECK_EQ_INT(g_DrawGrcg->tiles[plane], 0);
    }
    Draw_ChargerSetColor(5);
    Draw_ChargerSetPlanes(12);
    Background_SetMode(TILE_DISABLED);
    Background_MarkAll();
    Background_RepaintDirty();
    CHECK_EQ_INT(g_DrawGrcg->mode, 0xc3);
    CHECK_EQ_INT(g_DrawGrcg->tiles[0], 255);
    CHECK_EQ_INT(g_DrawGrcg->tiles[2], 255);
    CHECK_EQ_INT(g_Background->cache.redraw_all, 0);
    Background_SetMode(TILE_BLACK);
    Background_RepaintDirty();
    CHECK_EQ_INT(g_DrawGrcg->mode, 0);
    CHECK_EQ_INT(g_DrawGrcg->tiles[0], 0);
    Arena_Free(&arena);
}

TEST(set_tile_updates_one_ring_entry_and_preserves_page_specific_sources)
{
    ARENA arena;
    Arena_Init(&arena, "tile ring writes", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));
    Draw_ChargerInit();
    Background_Init();
    uint8_t pixels[10 * 256] = {};
    const MPN images = { .count = 10, .pixels = pixels };
    Background_BeginStage(nullptr, nullptr, 0, &images);
    Draw_ChargerSetColor(9);
    Draw_ChargerSetPlanes(10);
    for (size_t page = 0; page < 2; page++) {
        for (size_t y = 0; y < 16; y++) {
            for (size_t x = 0; x < 16; x++) {
                TestVideo_Set(
                    (uint8_t)page, (g_Background->sources[9] + y * 80) * 8 + x,
                    (uint8_t)(1 + page * 4 + x / 8), 1);
            }
        }
    }
    Background_SetTile(1, 0, 104, 35, 9);
    CHECK_EQ_INT(g_Background->cache.images[2][4], 9);
    CHECK_EQ_INT(g_Background->cache.images[2][5], 0);
    CHECK_EQ_INT(g_Background->cache.dirty[4][2], 0);
    CHECK_EQ_INT(g_Background->scroll.map_row, 23);
    CHECK_EQ_INT(g_Background->scroll.line, 0);
    CHECK_EQ_INT(g_Background->scroll.copy_top, 0);
    CHECK_EQ_INT(g_Background->scroll.copy_height, 16);
    for (size_t page = 0; page < 2; page++) {
        CHECK_EQ_INT(g_Video->pages[page][32 * 640 + 104], 2 + page * 4);
        CHECK_EQ_INT(g_Video->pages[page][32 * 640 + 112], 1 + page * 4);
    }
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(g_DrawGrcg->mode, 0);
    CHECK_EQ_INT(g_DrawGrcg->tiles[0], 255);
    CHECK_EQ_INT(g_DrawGrcg->tiles[1], 0);
    CHECK_EQ_INT(g_DrawGrcg->tiles[3], 0);
    Arena_Free(&arena);
}

TEST(set_tile_left_of_the_field_writes_the_mode_byte)
{
    ARENA arena;
    Arena_Init(&arena, "tile ring alias", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));
    Draw_ChargerInit();
    Background_Init();
    for (size_t y = 0; y < 16; y++) {
        TestVideo_Set(0, y * 640, 3, 8);
        TestVideo_Set(0, y * 640 + 8, 5, 8);
    }
    Background_SetTile(0, 0, 24, 0, 7);
    CHECK_EQ_INT(g_Background->cache.mode, 7);
    CHECK_EQ_INT(g_Video->pages[0][24], 5);
    CHECK_EQ_INT(g_Video->pages[0][32], 3);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    Arena_Free(&arena);
}

TEST(set_tile_resolves_source_aliases_after_updating_copy_parameters)
{
    ARENA arena;
    Arena_Init(&arena, "tile source aliases", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));
    Draw_ChargerInit();
    Background_Init();
    Background_SetMode(TILE_IMAGES);
    for (size_t page = 0; page < 2; page++) {
        for (size_t row = 0; row < 16; row++) {
            TestVideo_Set((uint8_t)page, (16 + row * 80) * 8, 7, 16);
            TestVideo_Set((uint8_t)page, (0x7201 + row * 80) * 8, 9, 8);
            TestVideo_Set((uint8_t)page, (0x7201 + row * 80) * 8 + 8, 11, 8);
        }
    }
    Background_SetTile(0, 1, 64, 32, 101);
    CHECK_EQ_INT(g_Background->scroll.copy_height, 16);
    CHECK_EQ_INT(g_Video->pages[0][32 * 640 + 64], 7);
    CHECK_EQ_INT(g_Video->pages[1][32 * 640 + 64], 7);
    Background_SetTile(0, 1, 32, 0, 114);
    CHECK_EQ_INT(g_Background->cache.images[0][0], 114);
    CHECK_EQ_INT(g_Video->pages[0][32], 11);
    CHECK_EQ_INT(g_Video->pages[0][40], 9);
    CHECK_EQ_INT(g_Video->pages[1][32], 11);
    CHECK_EQ_INT(g_Video->pages[1][40], 9);
    Arena_Free(&arena);
}

// Runs one stage frame of the page scroll at speed, from a cleared scroll
// on the first call: the first frame scrolls to line 400 - speed.
static void M_ScrollFrame(const uint8_t speed)
{
    Background_SetScrollRate(speed, 1);
    Background_BeginScroll();
    Background_AdvanceScroll();
    Background_FinishScroll();
}

static void M_ScrollPages(void)
{
    Background_ClearPages();
    Playfield_Clear();
    Playfield_ResetPages();
}

TEST(reset_and_map_end_keep_the_cache_and_draw_parameters)
{
    ARENA arena;
    Arena_Init(&arena, "tile scroll map end", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));
    Draw_ChargerInit();
    Background_Init();
    Background_SetMode(TILE_BLACK);
    Background_Mark(0, 32, 16, 16, 16);
    Background_BeginStage(nullptr, nullptr, 3, &m_NoTiles);
    CHECK_EQ_INT(g_Background->scroll.map_row, 23);
    CHECK_EQ_INT(g_Background->scroll.line, 0);
    const TILE_CACHE before = g_Background->cache;
    M_ScrollPages();
    M_ScrollFrame(1);
    CHECK_EQ_INT(g_Background->page_scroll.done, 1);
    CHECK_EQ_INT(g_Background->scroll.map_row, 24);
    CHECK_EQ_INT(g_Background->scroll.line, 15);
    CHECK_EQ_INT(g_Background->scroll.copy_top, 0);
    CHECK_EQ_INT(g_Background->scroll.copy_height, 0);
    CHECK(
        memcmp(&g_Background->cache, &before, sizeof(g_Background->cache))
        == 0);
    Arena_Free(&arena);
}

TEST(a_scrolled_row_lands_in_the_pending_row_and_the_ring)
{
    ARENA arena;
    Arena_Init(&arena, "tile scroll wrap drawing", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));
    Draw_ChargerInit();
    Background_Init();
    MAP_SECTION sections[MAP_SECTION_COUNT] = {};
    sections[3].tiles[0][23] = 99;
    const MAP tiles = { sections };
    const uint8_t order[] = { 0, 1, 2, 3 };
    Background_BeginStage(&tiles, order, 4, &m_NoTiles);
    Background_SetMode(TILE_BLACK);
    M_ScrollPages();
    M_ScrollFrame(1);
    CHECK_EQ_INT(g_Background->page_scroll.done, 0);
    CHECK_EQ_INT(g_Background->scroll.map_row, 24);
    CHECK_EQ_INT(g_Background->scroll.line, 15);
    CHECK_EQ_INT(g_Background->scroll.copy_top, 15);
    CHECK_EQ_INT(g_Background->scroll.copy_height, 1);
    CHECK_EQ_INT(g_Background->scroll.row[23], 99);
    CHECK_EQ_INT(g_Background->cache.images[24][23], 99);
    CHECK_EQ_INT(g_Background->cache.images[23][23], 0);
    CHECK_EQ_INT(g_Background->cache.mode, TILE_BLACK);
    CHECK_EQ_INT(g_Background->cache.columns[0], 0);
    CHECK_EQ_INT(g_Background->cache.dirty[23][24], 0);
    M_ScrollFrame(1);
    CHECK_EQ_INT(g_Background->page_scroll.done, 0);
    CHECK_EQ_INT(g_Background->scroll.line, 14);
    CHECK_EQ_INT(g_Background->scroll.map_row, 24);
    CHECK_EQ_INT(g_Background->scroll.copy_top, 14);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    Arena_Free(&arena);
}

TEST(scroll_draws_partial_strips_on_both_pages_and_the_extra_back_column)
{
    ARENA arena;
    Arena_Init(&arena, "TH02 tile scrolling test", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));
    Draw_ChargerInit();
    Background_Init();
    static uint8_t pixels[TILE_SOURCE_COUNT * 256];
    MPN images;
    M_RowSheet(pixels, TILE_SOURCE_COUNT, &images);
    MAP_SECTION sections[MAP_SECTION_COUNT] = {};
    memset(sections[3].tiles[0], 5, MAP_COLUMNS);
    const MAP tiles = { sections };
    const uint8_t order[] = { 0, 1, 2, 3 };
    Background_BeginStage(&tiles, order, 4, &images);
    Background_SetMode(TILE_IMAGES);
    M_ScrollPages();
    M_ScrollFrame(2);
    CHECK_EQ_INT(g_Background->page_scroll.done, 0);
    CHECK_EQ_INT(g_Background->scroll.map_row, 24);
    CHECK_EQ_INT(g_Background->scroll.line, 14);
    CHECK_EQ_INT(g_Background->scroll.copy_top, 14);
    CHECK_EQ_INT(g_Background->scroll.copy_height, 2);
    CHECK_EQ_INT(g_Background->cache.images[24][23], 5);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    for (size_t page = 0; page < 2; page++) {
        for (size_t y = 398; y < 400; y++) {
            const size_t left = page == 0 ? 16 : 32;
            CHECK_EQ_INT(g_Video->pages[page][y * 640 + left - 1], 0);
            for (size_t x = left; x < 416; x++) {
                CHECK_EQ_INT(g_Video->pages[page][y * 640 + x], y - 384);
            }
            CHECK_EQ_INT(g_Video->pages[page][y * 640 + 416], 0);
        }
    }
    Arena_Free(&arena);
}

TEST(page_scroll_setters_store_their_fields)
{
    Background_Init();
    Background_SetScrollRate(2, 4);
    Playfield_ResetPages();
    Background_StopCycling();
    CHECK_EQ_INT(g_Background->page_scroll.speed, 2);
    CHECK_EQ_INT(g_Background->page_scroll.interval, 4);
    CHECK_EQ_INT(g_PlayfieldPages->front, 1);
    CHECK_EQ_INT(g_PlayfieldPages->back, 0);
    CHECK_EQ_INT(g_Background->page_scroll.cycle, 255);
    Background_ClearPages();
    Playfield_Clear();
    CHECK_EQ_INT(g_Background->page_scroll.speed, 0);
    CHECK_EQ_INT(g_PlayfieldPages->front, 0);
    CHECK_EQ_INT(g_Background->page_scroll.cycle, 0);
    Background_ClearPageLines();
    Background_RewindPages();
    CHECK_EQ_INT(g_Background->page_scroll.page_lines[0], 0);
    CHECK_EQ_INT(g_PlayfieldPages->scroll, 0);
    CHECK_EQ_INT(g_Background->page_scroll.address, 0);
}

TEST(source_strip_and_stage_screen_keep_the_unfilled_last_row)
{
    ARENA arena;
    Arena_Init(&arena, "TH02 tile setup test", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));
    TestVideo_Fill(0, 11);
    TestVideo_Fill(1, 12);
    Video_ShowPage(1);
    Video_SetSplit(123, 45, 67);
    Draw_ChargerInit();
    Background_Init();
    static uint8_t pixels[TILE_SOURCE_COUNT * 256];
    for (size_t image = 0; image < TILE_SOURCE_COUNT; image++) {
        memset(pixels + image * 256, (int)(image % 16), 256);
    }
    const MPN images = { .count = 100, .pixels = pixels };
    MAP_SECTION sections[MAP_SECTION_COUNT] = {};
    for (size_t y = 0; y < 24; y++) {
        for (size_t x = 0; x < TILE_COLUMNS; x++) {
            sections[y / 8].tiles[y % 8][x] = (uint8_t)((y * 24 + x) % 100);
        }
    }
    const MAP tiles = { sections };
    const uint8_t order[] = { 0, 1, 2 };
    Background_BeginStage(&tiles, order, 3, &images);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(g_Background->sources[0], 72);
    CHECK_EQ_INT(g_Background->sources[99], 30798);
    for (size_t page = 0; page < 2; page++) {
        for (size_t image = 0; image < TILE_SOURCE_COUNT; image++) {
            for (size_t row = 0; row < 16; row++) {
                for (size_t x = 0; x < 16; x++) {
                    CHECK_EQ_INT(
                        g_Video->pages[page]
                                      [(g_Background->sources[image] + row * 80)
                                           * 8
                                       + x],
                        image % 16);
                }
            }
        }
    }
    Background_SetMode(TILE_IMAGES);
    Background_SetTile(0, 0, 32, 384, 99);
    Background_Mark(0, 32, 0, 16, 16);
    Draw_ClipReset();
    Background_ShowStage();
    CHECK_EQ_INT(g_Background->cache.images[23][0], 0);
    CHECK_EQ_INT(g_Background->cache.images[0][0], 52);
    CHECK_EQ_INT(g_Background->cache.images[24][0], 99);
    CHECK_EQ_INT(g_Video->pages[1][368 * 640 + 32], 0);
    CHECK_EQ_INT(g_Video->pages[1][32], 4);
    CHECK_EQ_INT(g_Video->pages[0][32], 4);
    CHECK_EQ_INT(g_Video->pages[0][368 * 640 + 32], 0);
    CHECK_EQ_INT(g_Video->pages[0][384 * 640 + 32], 3);
    CHECK_EQ_INT(g_Video->pages[0][384 * 640 + 416], 11);
    CHECK_EQ_INT(g_Video->pages[1][384 * 640 + 32], 12);
    CHECK_EQ_INT(g_Background->scroll.map_row, 23);
    CHECK_EQ_INT(g_Background->scroll.line, 0);
    CHECK_EQ_INT(g_Background->scroll.copy_top, 0);
    CHECK_EQ_INT(g_Background->scroll.copy_height, 16);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(g_Video->visible_page, 1);
    CHECK_EQ_INT(g_Video->first_lines, 123);
    CHECK_EQ_INT(g_Video->first_address, 45);
    CHECK_EQ_INT(g_Video->second_address, 67);
    CHECK_EQ_INT(g_DrawGrcg->mode, 0);
    Arena_Free(&arena);
}

TEST(full_redraw_in_disabled_mode_blacks_an_inclusive_byte_rectangle)
{
    ARENA arena;
    Arena_Init(&arena, "TH02 full black redraw test", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));
    TestVideo_Fill(0, 15);
    TestVideo_Fill(1, 7);

    Draw_ChargerSetColor(5);
    Draw_ChargerSetPlanes(1);
    // The disabled-mode redraw builds its vertical clip from the current
    // clip's top and bottom; ScoreTable's 96..304 is a preset the game
    // installs.
    Draw_ClipSetScoreTable();
    Background_Init();
    Background_SetMode(TILE_DISABLED);
    Background_MarkAll();
    const TILE_CACHE before = g_Background->cache;
    Background_RepaintAll();
    CHECK(
        memcmp(&g_Background->cache, &before, sizeof(g_Background->cache))
        == 0);
    for (size_t pixel = 0; pixel < VIDEO_PAGE_SIZE; pixel++) {
        const size_t x = pixel % VIDEO_WIDTH;
        const size_t y = pixel / VIDEO_WIDTH;
        CHECK_EQ_INT(
            g_Video->pages[0][pixel],
            x >= 32 && x <= 423 && y >= 96 && y <= 304 ? 0 : 15);
        CHECK_EQ_INT(g_Video->pages[1][pixel], 7);
    }
    CHECK_EQ_INT(g_DrawGrcg->mode, 0);
    for (size_t plane = 0; plane < 4; plane++) {
        CHECK_EQ_INT(g_DrawGrcg->tiles[plane], 0);
    }
    Arena_Free(&arena);
}

TEST(source_strip_uses_only_loaded_tiles_and_blanks_unloaded_slots)
{
    ARENA arena;
    Arena_Init(&arena, "TH02 bounded tile sources", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));
    const uint16_t counts[] = { 0, 1, 27, 99, 100, 101 };
    Draw_ChargerInit();
    for (size_t c = 0; c < ARRAY_SIZE(counts); c++) {
        const uint16_t count = counts[c];
        uint8_t *const pixels = count == 0 ? nullptr : Mem_Alloc(count * 256);
        if (pixels != nullptr) {
            memset(pixels, 3, count * 256);
        }
        const MPN tiles = { .count = count, .pixels = pixels };
        TestVideo_Fill(0, 7);
        TestVideo_Fill(1, 9);
        Video_AccessPage(1);
        Background_BeginStage(nullptr, nullptr, 0, &tiles);
        CHECK_EQ_INT(g_Video->drawing_page, 0);
        CHECK_EQ_INT(g_Background->last_source, (uint8_t)(count - 1));
        for (size_t page = 0; page < 2; page++) {
            CHECK_EQ_INT(g_Video->pages[page][575], page == 0 ? 7 : 9);
            for (size_t image = 0; image < TILE_SOURCE_COUNT; image++) {
                const uint8_t expected = image < count ? 3 : 0;
                for (size_t row = 0; row < 16; row++) {
                    for (size_t x = 0; x < 16; x++) {
                        CHECK_EQ_INT(
                            g_Video->pages
                                [page]
                                [(g_Background->sources[image] + row * 80) * 8
                                 + x],
                            expected);
                    }
                }
            }
        }
        Mem_Free(pixels);
    }
    Arena_Free(&arena);
}
