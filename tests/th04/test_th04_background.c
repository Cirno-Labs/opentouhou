#include "tests/test.h"
#include "th04/background.h"
#include "th04/display/video.h"

#include <string.h>

typedef struct {
    MAP_SECTION sections[8];
    uint8_t order[64];
    uint8_t speeds[65];
    uint8_t pixels[64 * 256];
    STAGE_SCRIPT stage;
    STAGE_MAP map;
    TILE_IMAGES tiles;
} FIXTURE;

static FIXTURE m_Fixture;
static SPRITE_PIXEL m_StarPixels[96 * 80];

static uint8_t M_Color(const size_t image, const size_t x, const size_t y)
{
    return (image + x * 5 + y * 3) & 15;
}

static void M_Begin(void)
{
    memset(&m_Fixture, 0, sizeof(m_Fixture));
    for (size_t section = 0; section < 8; section++) {
        m_Fixture.order[section] = section;
        m_Fixture.speeds[section] = 16;
        for (size_t row = 0; row < 5; row++) {
            memset(
                m_Fixture.sections[section].tiles[row], section * 5 + row, 24);
        }
    }
    for (size_t image = 0; image < 64; image++) {
        for (size_t y = 0; y < 16; y++) {
            for (size_t x = 0; x < 16; x++) {
                m_Fixture.pixels[image * 256 + y * 16 + x] =
                    M_Color(image, x, y);
            }
        }
    }
    m_Fixture.stage.storage = m_Fixture.order;
    m_Fixture.stage.order = m_Fixture.order;
    m_Fixture.stage.order_count = 8;
    m_Fixture.stage.speeds = m_Fixture.speeds;
    m_Fixture.stage.speed_count = 9;
    m_Fixture.map.sections = m_Fixture.sections;
    m_Fixture.map.count = 8;
    m_Fixture.map.required_tile_count = 40;
    m_Fixture.tiles.pixels = m_Fixture.pixels;
    m_Fixture.tiles.count = 40;
    Video_Init(&g_HeapAllocator);
    Background_ResetStageEffects();
    CHECK(Result_Ignore(Background_Begin(
        STAGE_ONE, &m_Fixture.stage, &m_Fixture.map, &m_Fixture.tiles,
        nullptr)));
}

static void M_End(void)
{
    Background_End();
    Video_Shutdown();
}

static uint8_t M_Pixel(const size_t x, const size_t y)
{
    return g_Video->pages[g_Video->drawing_page][y * 640 + x];
}

TEST(carpet_delays_paint_and_retains_counters_until_fresh_main)
{
    M_Begin();
    m_Fixture.tiles.count = 64;
    CHECK(Result_Ignore(Background_Begin(
        STAGE_FOUR, &m_Fixture.stage, &m_Fixture.map, &m_Fixture.tiles,
        nullptr)));
    Background_DrawAll();
    const uint8_t previous = M_Pixel(32, 16);
    CHECK(Result_Ignore(Background_DrawStage(0, 0, true)));
    CHECK_EQ_INT(g_Background->ring[1][0], 0);
    CHECK_EQ_INT(g_Background->ring[1][3], 48);
    CHECK_EQ_INT(g_Background->ring[1][18], 49);
    CHECK_EQ_INT(M_Pixel(32, 16), previous);
    Background_DrawInvalidated();
    CHECK_EQ_INT(M_Pixel(32, 16), M_Color(0, 0, 0));
    for (uint16_t frame = 2; frame <= 1724; frame++) {
        CHECK(Result_Ignore(Background_DrawStage(frame, 0, true)));
    }
    CHECK_EQ_INT(g_Background->ring[12][0], 39);
    CHECK_EQ_INT(g_Background->ring[12][3], 52);
    CHECK_EQ_INT(g_Background->ring[12][18], 53);
    CHECK(Result_Ignore(Background_SetTile((MATH16_VECTOR) { 0, -256 }, 1)));
    CHECK(Result_Ignore(Background_DrawStage(1725, 0, true)));
    CHECK_EQ_INT(g_Background->ring[0][0], 39);
    CHECK(Result_Ignore(Background_SetTile((MATH16_VECTOR) { 0, -256 }, 2)));
    CHECK(Result_Ignore(Background_DrawStage(1726, 0, true)));
    CHECK_EQ_INT(g_Background->ring[0][0], 2);
    Background_End();
    CHECK(Result_Ignore(Background_Begin(
        STAGE_FOUR, &m_Fixture.stage, &m_Fixture.map, &m_Fixture.tiles,
        nullptr)));
    CHECK(Result_Ignore(Background_DrawStage(10, 0, true)));
    CHECK_EQ_INT(g_Background->ring[0][0], 39);
    Background_End();
    Background_ResetStageEffects();
    CHECK(Result_Ignore(Background_Begin(
        STAGE_FOUR, &m_Fixture.stage, &m_Fixture.map, &m_Fixture.tiles,
        nullptr)));
    CHECK(Result_Ignore(Background_DrawStage(10, 0, true)));
    CHECK_EQ_INT(g_Background->ring[0][0], 0);
    M_End();
}

TEST(carpet_missing_tile_reports_at_use_after_preceding_ring_writes)
{
    M_Begin();
    CHECK(Result_Ignore(Background_Begin(
        STAGE_FOUR, &m_Fixture.stage, &m_Fixture.map, &m_Fixture.tiles,
        nullptr)));
    CHECK(!Result_Ignore(Background_DrawStage(0, 0, true)));
    CHECK_EQ_INT(g_Background->ring[0][0], 0);
    CHECK_EQ_INT(g_Background->ring[0][2], 0);
    CHECK_EQ_INT(g_Background->ring[0][3], 20);
    CHECK_EQ_INT(g_Background->ring[1][0], 21);
    M_End();
}

TEST(initial_ring_chunk_speed_and_physical_full_render)
{
    M_Begin();
    CHECK_EQ_INT(g_Background->speed, 9);
    for (size_t row = 0; row < 25; row++) {
        CHECK_EQ_INT(g_Background->ring[row][0], (4 - row / 5) * 5 + row % 5);
    }
    Background_DrawAll();
    for (size_t y = 0; y < 400; y++) {
        const uint8_t image = g_Background->ring[y / 16][0];
        CHECK_EQ_INT(M_Pixel(32, y), M_Color(image, 0, y & 15));
        CHECK_EQ_INT(M_Pixel(415, y), M_Color(image, 15, y & 15));
        CHECK_EQ_INT(M_Pixel(31, y), 0);
        CHECK_EQ_INT(M_Pixel(416, y), 0);
    }
    Background_Update(false);
    CHECK_EQ_INT(g_Background->fraction, 9);
    CHECK_EQ_INT(g_Background->scroll_line, 0);
    Background_Update(false);
    CHECK_EQ_INT(g_Background->fraction, 2);
    CHECK_EQ_INT(g_Background->scroll_line, 399);
    CHECK_EQ_INT(g_Background->speed, 16);
    CHECK_EQ_INT(g_Background->section_cursor, 5);
    M_End();
}

TEST(scroll_tail_erases_only_revealed_actor_rows_and_delays_gdc)
{
    M_Begin();
    Background_SetSpeed(16);
    Video_WritePixel(398 * 640 + 32, 0, 15);
    Video_WritePixel(399 * 640 + 32, 0, 15);
    Background_Update(true);
    CHECK_EQ_INT(g_Background->scroll_line, 399);
    CHECK_EQ_INT(g_Background->display_line, 0);
    CHECK_EQ_INT(g_Background->prepared_line[0], 0);
    CHECK_EQ_INT(M_Pixel(32, 398), 15);
    CHECK_EQ_INT(M_Pixel(32, 399), M_Color(29, 0, 15));
    Video_WritePixel(398 * 640 + 32, 0, 15);
    Video_WritePixel(399 * 640 + 32, 0, 15);
    Background_Update(true);
    CHECK_EQ_INT(g_Background->display_line, 399);
    CHECK_EQ_INT(g_Video->scroll, 399);
    CHECK_EQ_INT(g_Background->prepared_line[0], 399);
    CHECK_EQ_INT(g_Background->prepared_line[1], 0);
    CHECK_EQ_INT(M_Pixel(32, 398), M_Color(29, 0, 14));
    CHECK_EQ_INT(M_Pixel(32, 399), M_Color(29, 0, 15));
    M_End();
}

TEST(invalidation_restores_half_tiles_then_preserves_new_pixels)
{
    M_Begin();
    CHECK(Result_Ignore(Background_SetTile((MATH16_VECTOR) { 0, 0 }, 7)));
    Video_WritePixel(32 + 16 * 640, 0, 15);
    Video_WritePixel(32 + 24 * 640, 0, 15);
    Background_DrawInvalidated();
    CHECK_EQ_INT(M_Pixel(32, 16), 15);
    Background_Invalidate((MATH16_VECTOR) { 8 * 16, 4 * 16 }, 2, 2);
    Background_DrawInvalidated();
    CHECK_EQ_INT(M_Pixel(32, 16), M_Color(7, 0, 0));
    CHECK_EQ_INT(M_Pixel(32, 23), M_Color(7, 0, 7));
    CHECK_EQ_INT(M_Pixel(32, 24), 15);
    Video_WritePixel(32 + 16 * 640, 0, 15);
    Background_DrawInvalidated();
    CHECK_EQ_INT(M_Pixel(32, 16), 15);
    Background_InvalidateAll();
    Background_DrawAll();
    Video_WritePixel(32 + 16 * 640, 0, 15);
    Background_DrawInvalidated();
    CHECK_EQ_INT(M_Pixel(32, 16), M_Color(7, 0, 0));
    M_End();
}

TEST(restoration_reads_the_physical_tile_bank_and_tail_splits_only_once)
{
    M_Begin();
    const uint8_t image = g_Background->ring[1][0];
    Video_WritePixel((image % 25 * 16) * 640 + 576 + image / 25 * 16, 0, 14);
    Background_Invalidate((MATH16_VECTOR) { 8 * 16, 4 * 16 }, 2, 2);
    Background_DrawInvalidated();
    CHECK_EQ_INT(M_Pixel(32, 16), 14);
    Background_SetSpeed(48);
    Background_Update(false);
    Background_SetSpeed(240);
    Background_Update(false);
    CHECK_EQ_INT(g_Background->scroll_line, 382);
    CHECK(Result_Ignore(Background_SetTile((MATH16_VECTOR) { 0, -224 }, 3)));
    CHECK_EQ_INT(g_Background->ring[24][0], 3);
    Background_SetSpeed(240);
    Background_Update(true);
    CHECK_EQ_INT(g_Background->scroll_line, 367);
    CHECK_EQ_INT(M_Pixel(32, 367), M_Color(27, 0, 15));
    CHECK_EQ_INT(M_Pixel(32, 368), M_Color(28, 0, 0));
    CHECK_EQ_INT(M_Pixel(32, 384), M_Color(29, 0, 0));
    CHECK_EQ_INT(g_Background->ring[24][0], 3);
    M_End();
}

TEST(page_origin_and_exact_wrap_dirty_row)
{
    M_Begin();
    Background_SetSpeed(240);
    Background_Update(false);
    Background_SetSpeed(240);
    Background_Update(false);
    CHECK_EQ_INT(g_Background->prepared_line[0], 385);
    Video_WritePixel(32, 0, 15);
    Video_WritePixel(392 * 640 + 32, 0, 15);
    Background_Invalidate((MATH16_VECTOR) { 8 * 16, -5 * 16 }, 2, 8);
    Background_DrawInvalidated();
    CHECK_EQ_INT(M_Pixel(32, 0), M_Color(g_Background->ring[0][0], 0, 0));
    CHECK_EQ_INT(M_Pixel(32, 392), M_Color(g_Background->ring[24][0], 0, 8));
    Video_AccessPage(1);
    Video_WritePixel(32, 0, 15);
    Video_WritePixel(392 * 640 + 32, 0, 15);
    Background_Invalidate((MATH16_VECTOR) { 8 * 16, -5 * 16 }, 2, 8);
    Background_DrawInvalidated();
    CHECK_EQ_INT(M_Pixel(32, 392), 15);
    CHECK_EQ_INT(M_Pixel(32, 0), M_Color(g_Background->ring[0][0], 0, 0));
    CHECK_EQ_INT(M_Pixel(32, 8), M_Color(g_Background->ring[0][0], 0, 8));
    M_End();
}

TEST(large_scroll_tail_keeps_hidden_destination_writes)
{
    M_Begin();
    for (size_t section = 0; section < 64; section++) {
        m_Fixture.order[section] = section % 8;
        m_Fixture.speeds[section] = 16;
    }
    m_Fixture.stage.order_count = 64;
    m_Fixture.stage.speed_count = 65;
    CHECK(Result_Ignore(Background_Begin(
        STAGE_ONE, &m_Fixture.stage, &m_Fixture.map, &m_Fixture.tiles,
        nullptr)));
    for (size_t frame = 0; frame < 389; frame++) {
        Background_SetSpeed(16);
        Background_Update(false);
    }
    CHECK_EQ_INT(g_Background->scroll_line, 11);
    Background_SetSpeed(240);
    Background_Update(false);
    CHECK_EQ_INT(g_Background->scroll_line, 396);
    const uint8_t image = g_Background->ring[24][0];
    const size_t source =
        ((72 + image / 25 * 2 + image % 25 * 1280 + 16 * 80) * 8)
        % VIDEO_PAGE_SIZE;
    Video_WritePixel(source, 0, 14);
    Background_SetSpeed(240);
    Background_Update(true);
    CHECK_EQ_INT(g_Background->scroll_line, 381);
    CHECK_EQ_INT(g_Video->pages[0][400 * 640 + 32], 14);
    M_End();
}

TEST(mask_polarity_and_current_scroll_origin)
{
    M_Begin();
    TRANSITION_MASKS masks;
    memset(&masks, 255, sizeof(masks));
    masks.bytes[3][0] = 0x7f;
    Background_InvalidateMask(&masks, 3);
    Background_DrawInvalidated();
    CHECK_EQ_INT(M_Pixel(32, 16), M_Color(g_Background->ring[1][0], 0, 0));
    CHECK_EQ_INT(M_Pixel(48, 16), 0);
    Background_SetSpeed(16);
    Background_Update(false);
    CHECK_EQ_INT(g_Background->scroll_line, 399);
    Background_SetDisplayLine(32);
    Background_SetMaskColor(0xa5);
    Background_DrawMask(&masks, 3);
    CHECK_EQ_INT(g_Background->mask_color, 0xa5);
    CHECK_EQ_INT(M_Pixel(48, 15), 5);
    CHECK_EQ_INT(M_Pixel(32, 15), 0);
    CHECK_EQ_INT(M_Pixel(48, 383), 0);
    Background_End();
    CHECK_EQ_INT(g_Background->mask_color, 0xa5);
    CHECK(Result_Ignore(Background_Begin(
        STAGE_ONE, &m_Fixture.stage, &m_Fixture.map, &m_Fixture.tiles,
        nullptr)));
    CHECK_EQ_INT(g_Background->mask_color, 0xa5);
    m_Fixture.stage.order_count = 0;
    CHECK(!Result_Ignore(Background_Begin(
        STAGE_ONE, &m_Fixture.stage, &m_Fixture.map, &m_Fixture.tiles,
        nullptr)));
    CHECK_EQ_INT(g_Background->mask_color, 0xa5);
    CHECK_EQ_INT(g_Background->scroll_line, 0);
    Background_SetMaskColor(0);
    M_End();
}

TEST(stopped_stream_lifetime_and_failed_resource_validation)
{
    M_Begin();
    Background_SetSpeed(16);
    for (size_t frame = 0; frame < 1000 && g_Background->speed != 0; frame++) {
        Background_Update(false);
    }
    CHECK_EQ_INT(g_Background->speed, 0);
    CHECK_EQ_INT(g_Background->scroll_line, 0);
    Background_ReleaseStreams();
    memset(&m_Fixture.tiles, 0, sizeof(m_Fixture.tiles));
    memset(m_Fixture.sections, 255, sizeof(m_Fixture.sections));
    memset(m_Fixture.order, 255, sizeof(m_Fixture.order));
    Background_DrawAll();
    CHECK_EQ_INT(M_Pixel(32, 0), M_Color(g_Background->ring[0][0], 0, 0));
    CHECK(Result_Ignore(
        Background_SetTileVram((MATH16_VECTOR) { 0, 0 }, 72 + 1280 * 3 + 2)));
    CHECK_EQ_INT(g_Background->ring[1][0], 28);
    CHECK(!Result_Ignore(Background_SetTileVram((MATH16_VECTOR) { 0, 0 }, 73)));
    CHECK(!Result_Ignore(Background_SetTile((MATH16_VECTOR) { 0, 0 }, 40)));
    CHECK(!Result_Ignore(Background_Begin(
        STAGE_ONE, &m_Fixture.stage, &m_Fixture.map, &m_Fixture.tiles,
        nullptr)));
    CHECK_EQ_INT(g_Background->speed, 0);
    CHECK(!g_Background->streams_released);
    M_End();
}

TEST(stars_freeze_with_boss_and_or_only_blue_into_intensity)
{
    M_Begin();
    memset(m_StarPixels, 0, sizeof(m_StarPixels));
    m_StarPixels[0].color = 1;
    m_StarPixels[1].color = 2;
    const SPRITE_BANK stars = {
        .width = 96,
        .height = 80,
        .count = 1,
        .layout = CDG_COLORS,
        .pixels = m_StarPixels,
    };
    CHECK(Result_Ignore(Background_Begin(
        STAGE_FIVE, &m_Fixture.stage, &m_Fixture.map, &m_Fixture.tiles,
        &stars)));
    Video_Clear();
    Video_WritePixel(300 * 640 + 48, 0, 7);
    CHECK(Result_Ignore(Background_DrawStage(0, 0, false)));
    CHECK_EQ_INT(M_Pixel(48, 300), 15);
    CHECK_EQ_INT(M_Pixel(49, 300), 0);
    CHECK_EQ_INT(M_Pixel(176, 20), 8);
    CHECK_EQ_INT(M_Pixel(304, 170), 8);
    CHECK_EQ_INT(g_Video->pages[1][300 * 640 + 48], 0);
    Video_Clear();
    CHECK(Result_Ignore(Background_DrawStage(1, 1, false)));
    CHECK(Result_Ignore(Background_DrawStage(2, 253, false)));
    CHECK_EQ_INT(M_Pixel(48, 300), 0);
    CHECK(Result_Ignore(Background_DrawStage(3, 254, false)));
    CHECK_EQ_INT(M_Pixel(48, 304), 8);
    Background_SetSpeed(16);
    Background_Update(true);
    CHECK_EQ_INT(g_Background->scroll_line, 399);
    Video_Clear();
    CHECK(Result_Ignore(Background_DrawStage(4, 255, true)));
    CHECK_EQ_INT(M_Pixel(48, 307), 8);
    M_End();
}

TEST(stars_invalidate_previous_centers_even_when_drawing_freezes)
{
    M_Begin();
    memset(m_StarPixels, 0, sizeof(m_StarPixels));
    m_StarPixels[0].color = 1;
    const SPRITE_BANK stars = {
        .width = 96,
        .height = 80,
        .count = 1,
        .layout = CDG_COLORS,
        .pixels = m_StarPixels,
    };
    CHECK(Result_Ignore(Background_Begin(
        STAGE_FIVE, &m_Fixture.stage, &m_Fixture.map, &m_Fixture.tiles,
        &stars)));
    Background_DrawAll();
    const uint8_t previous = M_Pixel(48, 300);
    CHECK(Result_Ignore(Background_DrawStage(0, 0, false)));
    CHECK_EQ_INT(M_Pixel(48, 300), previous | 8);
    CHECK(Result_Ignore(Background_DrawStage(1, 1, false)));
    Background_InvalidateStage();
    Background_DrawInvalidated();
    CHECK_EQ_INT(M_Pixel(48, 300), previous);
    Background_End();
    CHECK(!Result_Ignore(Background_Begin(
        STAGE_FIVE, &m_Fixture.stage, &m_Fixture.map, &m_Fixture.tiles,
        nullptr)));
    CHECK(Result_Ignore(Background_DrawStage(2, 0, false)));
    M_End();
}
