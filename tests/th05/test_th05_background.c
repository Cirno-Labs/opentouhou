#include "tests/test.h"
#include "th05/background.h"
#include "th05/display/video.h"

#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

#include <string.h>

typedef struct {
    MAP_SECTION sections[8];
    uint8_t order[64];
    uint8_t speeds[65];
    uint8_t pixels[40 * 256];
    STAGE_SCRIPT stage;
    STAGE_MAP map;
    TILE_IMAGES tiles;
    uint8_t pattern_bytes[4 * 160];
    BFNT_PATTERN_BANK bank;
    BFNT_PATTERN_IMAGE patterns[256];
} FIXTURE;

static FIXTURE m_Fixture;

static void M_Begin(const STAGE stage)
{
    memset(&m_Fixture, 0, sizeof(m_Fixture));
    for (size_t section = 0; section < 8; section++) {
        m_Fixture.order[section] = (uint8_t)(section * 2);
        m_Fixture.speeds[section] = 16;
        for (size_t row = 0; row < 5; row++) {
            memset(
                m_Fixture.sections[section].tiles[row], section * 5 + row, 24);
        }
    }
    for (size_t i = 0; i < sizeof(m_Fixture.pixels); i++) {
        m_Fixture.pixels[i] = 5;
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
    memset(m_Fixture.pattern_bytes, 0xff, sizeof(m_Fixture.pattern_bytes));
    m_Fixture.bank = (BFNT_PATTERN_BANK) {
        .width = 16,
        .height = 16,
        .count = 4,
        .bytes = m_Fixture.pattern_bytes,
    };
    for (size_t i = 0; i < 4; i++) {
        m_Fixture.patterns[172 + i].bank = &m_Fixture.bank;
        m_Fixture.patterns[172 + i].image = (uint16_t)i;
    }
    Video_Init(&g_HeapAllocator);
    Palette_Reset();
    Random_Reset();
    Background_ResetStageEffects();
    CHECK(Result_Ignore(Background_Begin(
        stage, &m_Fixture.stage, &m_Fixture.map, &m_Fixture.tiles)));
}

static void M_End(void)
{
    Background_End();
    Video_Shutdown();
}

static RESULT M_Draw(
    const uint16_t frame, bool *const scroll_active, bool *const changed)
{
    *changed = false;
    return Background_DrawStage(
        frame, 0, 0, m_Fixture.patterns, scroll_active, changed);
}

TEST(begin_halves_the_doubled_section_ids)
{
    M_Begin(STAGE_ONE);
    CHECK_EQ_INT(g_Background->ring[24][0], 4);
    CHECK_EQ_INT(g_Background->ring[20][0], 0);
    CHECK_EQ_INT(g_Background->ring[19][0], 9);
    CHECK_EQ_INT(g_Background->ring[0][0], 20);
    CHECK_EQ_INT(g_Background->speed, 9);
    M_End();
}

TEST(begin_rejects_odd_section_ids)
{
    M_Begin(STAGE_ONE);
    Background_End();
    m_Fixture.order[3] = 3;
    CHECK(!Result_Ignore(Background_Begin(
        STAGE_ONE, &m_Fixture.stage, &m_Fixture.map, &m_Fixture.tiles)));
    Video_Shutdown();
}

TEST(other_stages_draw_nothing)
{
    M_Begin(STAGE_THREE);
    bool scroll_active = true;
    bool changed = false;
    CHECK(Result_Ignore(M_Draw(256, &scroll_active, &changed)));
    CHECK(scroll_active);
    CHECK(!changed);
    M_End();
}

TEST(stage_two_holds_scrolling_then_wipes_from_the_center)
{
    M_Begin(STAGE_TWO);
    bool scroll_active = true;
    bool changed = false;
    CHECK(Result_Ignore(M_Draw(255, &scroll_active, &changed)));
    CHECK(!scroll_active);
    CHECK(!changed);
    CHECK_EQ_INT(g_Background->ring[0][11], 20);
    CHECK(Result_Ignore(M_Draw(256, &scroll_active, &changed)));
    CHECK(changed);
    CHECK_EQ_INT(g_Palette->colors[0][0], 47);
    CHECK_EQ_INT(g_Palette->colors[0][1], 47);
    CHECK_EQ_INT(g_Palette->colors[0][2], 235);
    CHECK_EQ_INT(g_Palette->tone, 100);
    for (size_t row = 0; row < 25; row++) {
        CHECK_EQ_INT(g_Background->ring[row][11], 16);
        CHECK_EQ_INT(g_Background->ring[row][12], 16);
    }
    CHECK(g_Background->ring[0][10] != 16);
    CHECK(Result_Ignore(M_Draw(257, &scroll_active, &changed)));
    CHECK_EQ_INT(g_Palette->tone, 102);
    CHECK(g_Background->ring[0][10] != 16);
    CHECK(Result_Ignore(M_Draw(260, &scroll_active, &changed)));
    CHECK_EQ_INT(g_Background->ring[0][10], 16);
    CHECK_EQ_INT(g_Background->ring[24][13], 16);
    M_End();
}

TEST(stage_two_resumes_scrolling_over_tile_zero_and_decays_the_flash)
{
    M_Begin(STAGE_TWO);
    bool scroll_active = false;
    bool changed = false;
    for (uint16_t frame = 256; frame < 304; frame++) {
        CHECK(Result_Ignore(M_Draw(frame, &scroll_active, &changed)));
    }
    CHECK_EQ_INT(g_Palette->tone, 194);
    CHECK(Result_Ignore(M_Draw(304, &scroll_active, &changed)));
    CHECK(scroll_active);
    for (size_t row = 0; row < 25; row++) {
        for (size_t column = 0; column < 24; column++) {
            CHECK_EQ_INT(g_Background->ring[row][column], 0);
        }
    }
    CHECK(Result_Ignore(M_Draw(305, &scroll_active, &changed)));
    CHECK(Result_Ignore(M_Draw(306, &scroll_active, &changed)));
    CHECK(changed);
    CHECK_EQ_INT(g_Palette->tone, 192);
    uint16_t frame = 307;
    while (g_Palette->tone > 100) {
        CHECK(Result_Ignore(M_Draw(frame++, &scroll_active, &changed)));
    }
    CHECK_EQ_INT(frame, 330);
    M_End();
}

static void M_RunToParticles(bool *const scroll_active, bool *const changed)
{
    for (uint16_t frame = 256; frame < 330; frame++) {
        CHECK(Result_Ignore(M_Draw(frame, scroll_active, changed)));
    }
}

TEST(stage_two_particles_fall_and_paint_color_zero)
{
    M_Begin(STAGE_TWO);
    bool scroll_active = false;
    bool changed = false;
    M_RunToParticles(&scroll_active, &changed);
    Background_DrawAll();
    for (uint16_t frame = 330; frame < 340; frame++) {
        CHECK(Result_Ignore(M_Draw(frame, &scroll_active, &changed)));
    }
    size_t painted = 0;
    for (size_t y = 0; y < 400; y++) {
        for (size_t x = 32; x < 416; x++) {
            painted += g_Video->pages[g_Video->drawing_page][y * 640 + x] == 0;
        }
    }
    CHECK(painted > 0);
    Background_InvalidateStage();
    Background_DrawInvalidated();
    size_t restored = 0;
    for (size_t y = 0; y < 400; y++) {
        for (size_t x = 32; x < 416; x++) {
            restored += g_Video->pages[g_Video->drawing_page][y * 640 + x] == 0;
        }
    }
    CHECK(restored < painted);
    M_End();
}

TEST(stage_two_pulses_color_zero_every_fourth_frame)
{
    M_Begin(STAGE_TWO);
    bool scroll_active = false;
    bool changed = false;
    M_RunToParticles(&scroll_active, &changed);
    CHECK(Result_Ignore(M_Draw(330, &scroll_active, &changed)));
    CHECK_EQ_INT(g_Palette->colors[0][0], 0);
    CHECK(Result_Ignore(M_Draw(331, &scroll_active, &changed)));
    CHECK(!changed);
    CHECK(Result_Ignore(M_Draw(332, &scroll_active, &changed)));
    CHECK(changed);
    CHECK_EQ_INT(g_Palette->colors[0][0], 2);
    CHECK_EQ_INT(g_Palette->colors[0][2], 4);
    M_End();
}

TEST(stage_two_rests_during_the_boss_fight)
{
    M_Begin(STAGE_TWO);
    bool scroll_active = true;
    bool changed = false;
    CHECK(Result_Ignore(Background_DrawStage(
        256, 2, 0, m_Fixture.patterns, &scroll_active, &changed)));
    CHECK(scroll_active);
    CHECK(Result_Ignore(Background_DrawStage(
        256, 1, 32, m_Fixture.patterns, &scroll_active, &changed)));
    CHECK(scroll_active);
    CHECK(Result_Ignore(Background_DrawStage(
        256, 1, 31, m_Fixture.patterns, &scroll_active, &changed)));
    CHECK(!scroll_active);
    scroll_active = true;
    CHECK(Result_Ignore(Background_DrawStage(
        256, 254, 0, m_Fixture.patterns, &scroll_active, &changed)));
    CHECK(!scroll_active);
    M_End();
}

TEST(stage_two_reports_missing_particle_patterns)
{
    M_Begin(STAGE_TWO);
    bool scroll_active = false;
    bool changed = false;
    M_RunToParticles(&scroll_active, &changed);
    m_Fixture.patterns[172].bank = nullptr;
    CHECK(!Result_Ignore(M_Draw(330, &scroll_active, &changed)));
    M_End();
}

TEST(stage_six_never_scrolls)
{
    M_Begin(STAGE_SIX);
    bool scroll_active = true;
    Background_Update(&scroll_active);
    CHECK(!scroll_active);
    Background_Update(&scroll_active);
    CHECK_EQ_INT(g_Background->display_line, 0);
    CHECK(g_Background->scroll_line != 0);
    M_End();
}

TEST(other_stages_scroll_while_active)
{
    M_Begin(STAGE_ONE);
    bool scroll_active = true;
    Background_Update(&scroll_active);
    Background_Update(&scroll_active);
    CHECK(scroll_active);
    CHECK(g_Background->scroll_line != 0);
    M_End();
}
