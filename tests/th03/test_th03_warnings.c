#include "tests/test.h"
#include "tests/th03/fakes/audio.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/gauge.h"
#include "th03/hud.h"

#include "core/base/arena.h"
#include "pc98/zun/palette.h"

#include <string.h>

typedef struct {
    ARENA arena;
    TEXT_GLYPH gaiji[256];
    GFX_COLOR palette[16];
    SPRITE_BANK portraits[2];
    const SPRITE_BANK *banks[2];
} FIXTURE;

static void M_Init(FIXTURE *const fixture)
{
    memset(fixture, 0, sizeof(*fixture));
    Arena_Create(&fixture->arena, "TH03 warning test", 4 * 1024 * 1024);
    Video_Init(Arena_Allocator(&fixture->arena));
    Video_SetMode(VIDEO_200_LINES);
    Palette_Bind(Video_SetDac);
    for (uint8_t i = 0; i < 16; i++) {
        fixture->palette[i] = (GFX_COLOR) { 32 + i, 64 + i, 96 + i, 255 };
    }
    Palette_Import(fixture->palette);
    Text_InitRam();
    Text_Clear(TEXT_GREEN);
    for (size_t i = 0; i < 256; i++) {
        fixture->gaiji[i].advance = 16;
        for (size_t row = 0; row < 16; row++) {
            fixture->gaiji[i].rows[row] = (uint16_t)((i << 8) | (255 - i));
        }
    }
    for (uint8_t p = 0; p < 2; p++) {
        SPRITE_PIXEL *const pixels =
            Arena_AllocZ(&fixture->arena, 288 * 184 * sizeof(*pixels));
        for (size_t i = 0; i < 288 * 184; i++) {
            pixels[i] = (SPRITE_PIXEL) {
                .color = i % 288 < 16 ? 3 : 5 + p,
                .clear = true,
                .active = true,
            };
        }
        fixture->portraits[p] = (SPRITE_BANK) { 288, 184, 1, pixels };
        fixture->banks[p] = &fixture->portraits[p];
    }
    const uint8_t characters[2] = { 0, 1 };
    const uint8_t levels[2] = { 7, 11 };
    Gauge_Init(characters);
    Gauge_BeginRound(levels, 15);
    Hud_Init();
    Hud_BeginRound(SESSION_STORY, 0);
    FakeAudio_Reset();
}

static void M_Flash(FIXTURE *const fixture)
{
    Hud_DrawWarnings(fixture->banks);
    CHECK(Hud_BeginWarningFlash(fixture->gaiji));
    for (uint8_t frame = 0; frame < 27; frame++) {
        CHECK_EQ_INT(Hud_UpdateWarningFlash(), frame < 26);
        CHECK_EQ_INT(g_Palette->tone, 100 + (frame & 1) * 50);
    }
    CHECK(!Hud_UpdateWarningFlash());
    CHECK_EQ_INT(g_Palette->tone, 100);
}

TEST(simultaneous_portraits_require_actual_draws_and_one_shared_flash)
{
    FIXTURE fixture;
    M_Init(&fixture);
    Gauge_ReleaseCharge(0, 2048, 4080);
    Gauge_ReleaseCharge(1, 3072, 4080);
    CHECK(!Hud_BeginWarningFlash(fixture.gaiji));
    CHECK(g_Gauges->players[0].fresh_portrait);
    M_Flash(&fixture);
    CHECK(!g_Gauges->players[0].fresh_portrait);
    CHECK(!g_Gauges->players[1].fresh_portrait);
    CHECK_EQ_INT(g_Video->pages[0][16 * 640 + 16], 3);
    CHECK_EQ_INT(g_Video->pages[0][16 * 640 + 303], 5);
    CHECK_EQ_INT(g_Video->pages[0][16 * 640 + 336], 6);
    CHECK_EQ_INT(g_Video->pages[0][16 * 640 + 623], 3);
    CHECK_EQ_INT(fake_Audio.count, 3);
    CHECK_EQ_INT(fake_Audio.calls[0].kind, FAKE_AUDIO_RESET_EFFECTS);
    CHECK_EQ_INT(fake_Audio.calls[1].kind, FAKE_AUDIO_PLAY_EFFECT);
    CHECK_EQ_INT(fake_Audio.calls[1].value, AUDIO_EFFECT_WARNING);
    CHECK_EQ_INT(fake_Audio.calls[2].kind, FAKE_AUDIO_UPDATE_EFFECTS);
    CHECK_EQ_INT(g_Text->cells[11][44].rows[0], 80);
    CHECK_EQ_INT(g_Text->cells[11][4].rows[0], 80);
    CHECK(g_Gauges->players[0].current == 0);
    CHECK(g_Gauges->players[1].current == 0);
    Video_Clear();
    Hud_DrawWarnings(fixture.banks);
    CHECK_EQ_INT(g_Video->pages[0][16 * 640 + 16], 0);
    CHECK(!Hud_BeginWarningFlash(fixture.gaiji));
    Arena_Free(&fixture.arena);
}

TEST(
    all_attack_kinds_fade_thirty_updates_then_activate_and_pulse_in_the_same_call)
{
    static const uint16_t charges[] = { 2048, 3072, 4080 };
    static const uint8_t attributes[] = { TEXT_CYAN, TEXT_MAGENTA, TEXT_RED };
    for (uint8_t kind = 0; kind < 3; kind++) {
        for (uint8_t p = 0; p < 2; p++) {
            FIXTURE fixture;
            M_Init(&fixture);
            Gauge_ReleaseCharge(p, charges[kind], 4080);
            M_Flash(&fixture);
            const uint8_t other = p ^ 1;
            const uint8_t x = p == 0 ? 44 : 4;
            for (uint8_t frame = 0; frame < 30; frame++) {
                Hud_UpdateWarning(p, fixture.gaiji, fixture.palette);
                CHECK(g_Gauges->players[p].current == 0);
                CHECK_EQ_INT(
                    g_Text->cells[11][x].attribute,
                    (frame & 1) != 0 ? attributes[kind] : TEXT_BLACK);
                CHECK_EQ_INT(g_Text->cells[15][x + 23].attribute, TEXT_WHITE);
                CHECK_EQ_INT(
                    g_Palette->colors[other][0],
                    (frame & 1) == 0 && kind != 0 //
                        ? 120
                        : fixture.palette[other].red);
                CHECK_EQ_INT(
                    g_Palette->colors[other][2],
                    (frame & 1) == 0 && kind != 2
                        ? 120
                        : fixture.palette[other].blue);
            }
            Hud_UpdateWarning(p, fixture.gaiji, fixture.palette);
            CHECK(g_Gauges->players[p].current != 0);
            CHECK_EQ_INT(g_Palette->colors[other][0], 4);
            CHECK_EQ_INT(
                g_Palette->colors[other][1], fixture.palette[other].green);
            CHECK_EQ_INT(
                g_Palette->colors[other][2], fixture.palette[other].blue);
            for (uint8_t row = 11; row <= 16; row++) {
                for (uint8_t column = x; column < x + 32; column++) {
                    CHECK_EQ_INT(
                        g_Text->cells[row][column].attribute, TEXT_WHITE);
                    CHECK_EQ_INT(g_Text->cells[row][column].rows[0], 0);
                }
            }
            for (uint8_t frame = 1; frame < 36; frame++) {
                Hud_UpdateWarning(p, fixture.gaiji, fixture.palette);
            }
            CHECK_EQ_INT(g_Palette->colors[other][0], 144);
            for (uint8_t frame = 0; frame < 36; frame++) {
                Hud_UpdateWarning(p, fixture.gaiji, fixture.palette);
            }
            CHECK_EQ_INT(g_Palette->colors[other][0], 0);
            Hud_UpdateWarning(p, fixture.gaiji, fixture.palette);
            CHECK_EQ_INT(g_Palette->colors[other][0], 4);
            Arena_Free(&fixture.arena);
        }
    }
}

TEST(a_new_request_interrupts_the_old_fade_until_another_portrait_is_drawn)
{
    FIXTURE fixture;
    M_Init(&fixture);
    Gauge_ReleaseCharge(0, 2048, 4080);
    M_Flash(&fixture);
    Hud_UpdateWarning(0, fixture.gaiji, fixture.palette);
    const TEXT_CELL before = g_Text->cells[11][44];
    Gauge_ReleaseCharge(0, 4080, 4080);
    for (uint8_t frame = 0; frame < 40; frame++) {
        Hud_UpdateWarning(0, fixture.gaiji, fixture.palette);
    }
    CHECK(memcmp(&before, &g_Text->cells[11][44], sizeof(before)) == 0);
    CHECK(g_Gauges->players[0].current == 0);
    CHECK(!Hud_BeginWarningFlash(fixture.gaiji));
    Hud_DrawWarnings(fixture.banks);
    Gauge_ReleaseCharge(0, 3072, 4080);
    CHECK(!Hud_BeginWarningFlash(fixture.gaiji));
    M_Flash(&fixture);
    CHECK_EQ_INT(g_Text->cells[15][50].rows[0], 199);
    CHECK_EQ_INT(g_Text->cells[15][67].rows[0], 40);
    Hud_UpdateWarning(0, fixture.gaiji, fixture.palette);
    CHECK_EQ_INT(g_Palette->colors[1][0], 120);
    CHECK_EQ_INT(g_Palette->colors[1][2], 120);
    Arena_Free(&fixture.arena);
}

TEST(boss_warning_reads_the_shared_level_on_each_fade_write)
{
    FIXTURE fixture;
    M_Init(&fixture);
    const uint8_t levels[2] = { 7, 11 };
    Gauge_BeginRound(levels, 4);
    Gauge_ReleaseCharge(0, 4080, 4080);
    M_Flash(&fixture);
    CHECK_EQ_INT(g_Text->cells[15][50].rows[0], 208);
    CHECK_EQ_INT(g_Text->cells[15][67].rows[0], 36);
    Gauge_ReleaseCharge(1, 4080, 4080);
    Hud_UpdateWarning(0, fixture.gaiji, fixture.palette);
    CHECK_EQ_INT(g_Text->cells[15][67].rows[0], 37);
    Hud_DrawLevels(fixture.gaiji);
    CHECK_EQ_INT(g_Text->cells[24][2].rows[0], 38);
    CHECK_EQ_INT(g_Text->cells[24][42].rows[0], 42);
    CHECK_EQ_INT(g_Text->cells[24][36].rows[0], 38);
    Gauge_BeginRound(levels, 16);
    Hud_BeginRound(SESSION_TWO_PLAYER, 1);
    CHECK(!Hud_BeginWarningFlash(fixture.gaiji));
    Hud_DrawLevels(fixture.gaiji);
    CHECK_EQ_INT(g_Text->cells[24][36].rows[0], 47);
    CHECK_EQ_INT(g_Text->cells[24][76].rows[0], 47);
    Arena_Free(&fixture.arena);
}

TEST(restarting_a_warning_retains_the_old_active_pulse_direction)
{
    FIXTURE fixture;
    M_Init(&fixture);
    Gauge_ReleaseCharge(0, 2048, 4080);
    M_Flash(&fixture);
    for (uint8_t frame = 0; frame < 66; frame++) {
        Hud_UpdateWarning(0, fixture.gaiji, fixture.palette);
    }
    CHECK_EQ_INT(g_Palette->colors[1][0], 144);
    Gauge_ReleaseCharge(0, 4080, 4080);
    Hud_UpdateWarning(0, fixture.gaiji, fixture.palette);
    CHECK_EQ_INT(g_Palette->colors[1][0], 140);
    M_Flash(&fixture);
    Hud_UpdateWarning(0, fixture.gaiji, fixture.palette);
    CHECK_EQ_INT(g_Palette->colors[1][0], 9);
    Arena_Free(&fixture.arena);
}
