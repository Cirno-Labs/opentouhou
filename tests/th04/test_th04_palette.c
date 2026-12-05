#include "tests/test.h"
#include "th04/display/palette.h"

TEST(raw_palette_quiet_tone_and_shown_dac_are_independent)
{
    Video_Init(&g_HeapAllocator);
    Palette_Init();
    CHECK_EQ_INT(g_Palette->tone, 100);
    CHECK_EQ_INT(g_Palette->colors[8][0], 119);
    Palette_Show();
    CHECK_EQ_INT(g_Video->palette[8].red, 119);
    const GFX_COLOR before = g_Video->palette[1];
    Palette_SetColor(1, 0x7f, 0xff, 0);
    Palette_SetToneQuiet(50);
    CHECK(memcmp(&before, &g_Video->palette[1], sizeof(before)) == 0);
    Palette_Show();
    CHECK_EQ_INT(g_Video->palette[1].red, 51);
    CHECK_EQ_INT(g_Video->palette[1].green, 119);
    CHECK_EQ_INT(g_Video->palette[1].blue, 0);
    CHECK_EQ_INT(g_Palette->colors[1][0], 0x7f);
    Palette_SetTone(-32768);
    CHECK_EQ_INT(g_Palette->tone, -32768);
    CHECK_EQ_INT(g_Video->palette[1].red, 0);
    Palette_SetTone(32767);
    CHECK_EQ_INT(g_Palette->tone, 32767);
    CHECK_EQ_INT(g_Video->palette[1].red, 255);
    GFX_COLOR colors[16] = {};
    colors[0] = (GFX_COLOR) { 0x13, 0xa2, 0xef, 0 };
    Palette_Import(colors);
    Palette_SetTone(100);
    CHECK_EQ_INT(g_Palette->colors[0][0], 0x13);
    CHECK_EQ_INT(g_Video->palette[0].red, 17);
    CHECK_EQ_INT(g_Video->palette[0].green, 170);
    CHECK_EQ_INT(g_Video->palette[0].blue, 238);
    CHECK_EQ_INT(g_Video->palette[0].alpha, 255);
    Video_Shutdown();
}

TEST(lcd_positive_and_negative_have_resolved_polarity)
{
    Video_Init(&g_HeapAllocator);
    Palette_Init();
    Palette_SetColor(0, 255, 255, 255);
    Palette_SetOutput(PALETTE_LCD_POSITIVE);
    Palette_Show();
    CHECK_EQ_INT(g_Video->palette[0].red, 0);
    CHECK_EQ_INT(g_Video->palette[0].green, 255);
    CHECK_EQ_INT(g_Video->palette[0].blue, 0);
    Palette_SetOutput(PALETTE_LCD_NEGATIVE);
    Palette_Show();
    CHECK_EQ_INT(g_Video->palette[0].red, 255);
    CHECK_EQ_INT(g_Video->palette[0].green, 0);
    CHECK_EQ_INT(g_Video->palette[0].blue, 255);
    Palette_SetOutput(PALETTE_ANALOG);
    Palette_Show();
    CHECK_EQ_INT(g_Video->palette[0].green, 255);
    CHECK_EQ_INT(g_Video->palette[0].blue, 255);
    Video_Shutdown();
}

TEST(fades_admit_irq_waits_and_keep_their_local_tone)
{
    Video_Init(&g_HeapAllocator);
    Palette_Init();
    WAIT_CLOCK clock;
    Wait_Init(&clock);
    Wait_Begin(&clock, 0x8000);
    PALETTE_FADE fade;
    Palette_BeginFade(&fade, &clock, PALETTE_BLACK_IN, 1);
    CHECK(!Palette_UpdateFade(&fade, &clock));
    CHECK(Wait_VSync(&clock));
    CHECK(!Palette_UpdateFade(&fade, &clock));
    CHECK_EQ_INT(g_Palette->tone, 0);
    Palette_SetToneQuiet(199);
    CHECK(!Wait_VSync(&clock));
    CHECK(!Palette_UpdateFade(&fade, &clock));
    CHECK_EQ_INT(g_Palette->tone, 199);
    CHECK(Wait_VSync(&clock));
    CHECK(!Palette_UpdateFade(&fade, &clock));
    CHECK_EQ_INT(g_Palette->tone, 6);
    for (size_t edge = 0; edge < 32; edge++) {
        Wait_VSync(&clock);
        Palette_UpdateFade(&fade, &clock);
    }
    CHECK(!fade.active);
    CHECK_EQ_INT(g_Palette->tone, 100);
    CHECK(Palette_UpdateFade(&fade, &clock));
    Video_Shutdown();
}

TEST(fade_modes_speed_groups_and_gdc_fallback)
{
    static const int16_t speeds[] = { -32768, -1, 0, 1, 2, 4 };
    static const int16_t targets[] = { 100, 0, 100, 200 };
    Video_Init(&g_HeapAllocator);
    for (size_t kind = 0; kind < 4; kind++) {
        for (size_t speed = 0; speed < sizeof(speeds) / sizeof(*speeds);
             speed++) {
            Palette_Init();
            WAIT_CLOCK clock;
            Wait_Init(&clock);
            PALETTE_FADE fade;
            Palette_BeginFade(
                &fade, &clock, (PALETTE_FADE_KIND)kind, speeds[speed]);
            size_t edges = 0;
            while (fade.active && edges < 100) {
                CHECK(!Palette_UpdateFade(&fade, &clock));
                Wait_VSync(&clock);
                edges++;
                Palette_UpdateFade(&fade, &clock);
            }
            CHECK_EQ_INT(
                edges, 1 + 17 * (speeds[speed] > 0 ? speeds[speed] : 0));
            CHECK(!fade.active);
            CHECK_EQ_INT(g_Palette->tone, targets[kind]);
            CHECK_EQ_INT(clock.count1, 0);
        }
    }
    Video_Shutdown();
}
