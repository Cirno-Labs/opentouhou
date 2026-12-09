#include "tests/test.h"

#include "pc98/zun/palette.h"

#include <string.h>

static uint8_t m_Dac[16][3];

static void M_SetDac(
    const uint8_t index, const uint8_t red, const uint8_t green,
    const uint8_t blue)
{
    m_Dac[index][0] = red;
    m_Dac[index][1] = green;
    m_Dac[index][2] = blue;
}

static void M_Bind(void)
{
    memset(m_Dac, 0xff, sizeof(m_Dac));
    Palette_Bind(M_SetDac);
}

TEST(bind_sets_the_stock_colors_without_showing_them)
{
    M_Bind();
    CHECK_EQ_INT(g_Palette->tone, 100);
    CHECK_EQ_INT(g_Palette->output, PALETTE_ANALOG);
    CHECK_EQ_INT(g_Palette->colors[7][0], 255);
    CHECK_EQ_INT(g_Palette->colors[8][1], 119);
    CHECK_EQ_INT(m_Dac[7][0], 0xff);
    Palette_Show();
    CHECK_EQ_INT(m_Dac[0][0], 0);
    CHECK_EQ_INT(m_Dac[7][2], 15);
    CHECK_EQ_INT(m_Dac[8][1], 7);
}

TEST(tone_scales_toward_black_and_white)
{
    M_Bind();
    Palette_SetToneQuiet(0);
    CHECK_EQ_INT(m_Dac[7][0], 0xff);
    Palette_Show();
    CHECK_EQ_INT(m_Dac[7][0], 0);
    Palette_SetTone(150);
    CHECK_EQ_INT(m_Dac[0][0], 8);
    CHECK_EQ_INT(m_Dac[7][0], 15);
    Palette_SetTone(250);
    CHECK_EQ_INT(m_Dac[0][0], 15);
}

TEST(set_color_shows_its_high_nibbles_on_the_next_show)
{
    M_Bind();
    Palette_SetColor(3, 0x10, 0x20, 0x3f);
    CHECK_EQ_INT(g_Palette->colors[3][2], 0x3f);
    CHECK_EQ_INT(m_Dac[3][0], 0xff);
    Palette_Show();
    CHECK_EQ_INT(m_Dac[3][0], 1);
    CHECK_EQ_INT(m_Dac[3][1], 2);
    CHECK_EQ_INT(m_Dac[3][2], 3);
}

TEST(fade_shows_eighteen_tones_one_per_speed_edges)
{
    M_Bind();
    PALETTE_FADE fade = {};
    Palette_BeginFade(&fade, PALETTE_FADE_FROM_BLACK, 2);
    int32_t edges = 1;
    while (!Palette_FadeVSync(&fade)) {
        edges++;
    }
    CHECK_EQ_INT(edges, 1 + 17 * 2);
    CHECK_EQ_INT(g_Palette->tone, 100);
    CHECK_EQ_INT(m_Dac[7][0], 15);
    CHECK(Palette_FadeVSync(&fade));
}

TEST(fade_without_speed_finishes_at_once)
{
    M_Bind();
    PALETTE_FADE fade = {};
    Palette_BeginFade(&fade, PALETTE_FADE_TO_WHITE, 0);
    CHECK(Palette_FadeVSync(&fade));
    CHECK_EQ_INT(g_Palette->tone, 200);
    CHECK_EQ_INT(m_Dac[0][0], 15);
}
