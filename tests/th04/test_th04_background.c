#include "tests/test.h"
#include "th04/background.h"
#include "th04/display/video.h"

#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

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
    Background_DropStreams();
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
    CHECK(!g_Background->streams_dropped);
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

TEST(yuuka_background_advances_at_draw_and_retains_stage_lifetimes)
{
    M_Begin();
    Random_Init(RANDOM_RING_END_CURSOR);
    Random_Reset();
    Random_Seed(4);
    Random_Fill(RANDOM_FILL_BACKWARD);
    Random_Rewind();
    Palette_Bind(Video_SetDac);
    Palette_SetColor(0, 17, 29, 41);
    bool changed = false;
    CHECK(
        Result_Ignore(Background_DrawYuuka6(0, 1, nullptr, nullptr, &changed)));
    CHECK(!changed);
    CHECK_EQ_INT(g_Random->cursor, 0);
    CHECK_EQ_INT(M_Pixel(32, 16), 1);
    CHECK(
        Result_Ignore(Background_DrawYuuka6(0, 2, nullptr, nullptr, &changed)));
    CHECK_EQ_INT(g_Random->cursor, 112);
    SHOT_TAIL_VALUES tail;
    Background_GetShotTail(&tail);
    CHECK_EQ_INT(tail.background_state, 0);
    CHECK_EQ_INT(tail.background_fade, 0);
    CHECK_EQ_INT(tail.shapes[0].angle, 96);
    CHECK_EQ_INT(tail.shapes[0].speed, 16);
    tail.shapes[0].position = (MATH16_VECTOR) { 0, 0 };
    tail.shapes[0].angle = 0;
    Background_SetShotTail(&tail);
    const uint8_t bytes[6 * 160] = {};
    const BFNT_PATTERN_BANK bank = {
        .width = 16,
        .height = 16,
        .count = 6,
        .bytes = bytes,
    };
    BFNT_PATTERN_IMAGE patterns[256] = {};
    for (size_t i = 0; i < 6; i++) {
        patterns[120 + i].bank = &bank;
        patterns[120 + i].image = (uint16_t)i;
    }
    CHECK(Result_Ignore(
        Background_DrawYuuka6(2, 0, nullptr, patterns, &changed)));
    CHECK(changed);
    CHECK_EQ_INT(g_Palette->colors[0][0], 17);
    CHECK_EQ_INT(g_Palette->colors[0][1], 29);
    CHECK_EQ_INT(g_Palette->colors[0][2], 0);
    Background_GetShotTail(&tail);
    CHECK_EQ_INT(tail.background_fade, 1);
    CHECK_EQ_INT(tail.shapes[0].position.x, 16);
    CHECK_EQ_INT(tail.shapes[0].position.y, 0);
    CHECK_EQ_INT(g_Random->cursor, 112);
    Background_End();
    CHECK(Result_Ignore(Background_Begin(
        STAGE_ONE, &m_Fixture.stage, &m_Fixture.map, &m_Fixture.tiles,
        nullptr)));
    Background_GetShotTail(&tail);
    CHECK_EQ_INT(tail.background_fade, 1);
    CHECK_EQ_INT(tail.shapes[0].position.x, 16);
    CHECK(Result_Ignore(
        Background_DrawYuuka6(2, 0, nullptr, patterns, &changed)));
    Background_GetShotTail(&tail);
    CHECK_EQ_INT(tail.background_fade, 2);
    CHECK_EQ_INT(tail.shapes[0].position.x, 32);
    Background_End();
    Background_ResetStageEffects();
    Background_GetShotTail(&tail);
    CHECK_EQ_INT(tail.background_fade, 0);
    CHECK_EQ_INT(tail.shapes[0].position.x, 0);
    M_End();
}

TEST(yuuka_background_reports_mask_and_angle_errors_after_the_draw_prefix)
{
    M_Begin();
    Video_WritePixel(16 * 640 + 32, 0, 9);
    bool changed = false;
    CHECK(!Result_Ignore(
        Background_DrawYuuka6(1, 64, nullptr, nullptr, &changed)));
    CHECK(M_Pixel(32, 16) != 9);
    CHECK(!changed);
    M_End();
    M_Begin();
    Palette_Bind(Video_SetDac);
    Palette_SetColor(0, 17, 29, 41);
    SHOT_TAIL_VALUES tail = {
        .background_state = 4,
        .background_fade = 253,
    };
    tail.shapes[0].position =
        (MATH16_VECTOR) { Math16_Wrap(3200 - 32768), 3072 };
    Background_SetShotTail(&tail);
    CHECK(!Result_Ignore(
        Background_DrawYuuka6(6, 0, nullptr, nullptr, &changed)));
    CHECK(changed);
    CHECK_EQ_INT(g_Palette->colors[0][0], 17);
    CHECK_EQ_INT(g_Palette->colors[0][1], 29);
    CHECK_EQ_INT(g_Palette->colors[0][2], 3);
    M_End();
}

TEST(yuuka_background_retains_unclipped_motion_and_rejects_missing_patterns)
{
    M_Begin();
    Random_Init(RANDOM_RING_END_CURSOR);
    Random_Reset();
    Random_Fill(RANDOM_FILL_BACKWARD);
    Random_Rewind();
    Palette_Bind(Video_SetDac);
    bool changed = false;
    CHECK(
        Result_Ignore(Background_DrawYuuka6(0, 2, nullptr, nullptr, &changed)));
    SHOT_TAIL_VALUES tail;
    Background_GetShotTail(&tail);
    tail.background_state = 4;
    tail.background_fade = 1;
    tail.shapes[0].position = (MATH16_VECTOR) { 6400, 6400 };
    tail.shapes[0].angle = 0;
    tail.shapes[0].speed = 32;
    Background_SetShotTail(&tail);
    const uint8_t bytes[960] = {};
    const BFNT_PATTERN_BANK bank = {
        .width = 32,
        .height = 48,
        .count = 1,
        .bytes = bytes,
    };
    BFNT_PATTERN_IMAGE patterns[256] = {};
    patterns[120].bank = &bank;
    CHECK(Result_Ignore(
        Background_DrawYuuka6(4, 0, nullptr, patterns, &changed)));
    CHECK(changed);
    Background_GetShotTail(&tail);
    CHECK_EQ_INT(tail.background_fade, 2);
    CHECK_EQ_INT(tail.shapes[0].position.x, 6432);
    CHECK_EQ_INT(tail.shapes[0].position.y, 6400);
    M_End();

    M_Begin();
    Random_Init(RANDOM_RING_END_CURSOR);
    Random_Reset();
    Random_Fill(RANDOM_FILL_BACKWARD);
    Random_Rewind();
    Palette_Bind(Video_SetDac);
    changed = false;
    CHECK(
        Result_Ignore(Background_DrawYuuka6(0, 2, nullptr, nullptr, &changed)));
    Background_GetShotTail(&tail);
    tail.shapes[0].position = (MATH16_VECTOR) { 0, 0 };
    tail.shapes[0].angle = 0;
    Background_SetShotTail(&tail);
    CHECK(!Result_Ignore(
        Background_DrawYuuka6(2, 0, nullptr, nullptr, &changed)));
    CHECK(changed);
    Background_GetShotTail(&tail);
    CHECK_EQ_INT(tail.background_fade, 1);
    CHECK_EQ_INT(tail.shapes[0].position.x, 16);
    CHECK_EQ_INT(g_Random->cursor, 112);
    M_End();
}

TEST(yuuka_background_without_initialization_uses_first_32_hero_packet_bytes)
{
    M_Begin();
    Palette_Bind(Video_SetDac);
    uint8_t bytes[2 * 960] = {};
    memset(bytes + 960, 255, 32);
    const BFNT_PATTERN_BANK bank = {
        .width = 32,
        .height = 48,
        .count = 2,
        .bytes = bytes,
    };
    BFNT_PATTERN_IMAGE patterns[256] = {};
    patterns[0] = (BFNT_PATTERN_IMAGE) { &bank, 1 };
    bool changed = false;
    CHECK(Result_Ignore(
        Background_DrawYuuka6(2, 0, nullptr, patterns, &changed)));
    CHECK(changed);
    CHECK_EQ_INT(M_Pixel(24, 8), 8);
    CHECK_EQ_INT(M_Pixel(39, 8), 8);
    CHECK_EQ_INT(M_Pixel(40, 8), 0);
    SHOT_TAIL_VALUES tail;
    Background_GetShotTail(&tail);
    CHECK_EQ_INT(tail.background_fade, 1);
    CHECK_EQ_INT(tail.shapes[0].position.x, 0);
    M_End();
}
