#include "tests/pc98/fakes/zun/random.h"
#include "tests/test.h"
#include "tests/th02/fakes/playfield.h"
#include "tests/th02/th02_palette.h"
#include "tests/th02/th02_sound.h"
#include "tests/th02/th02_video.h"
#include "th02/background.h"
#include "th02/display/draw.h"
#include "th02/display/video.h"
#include "th02/effects.h"

#include "core/base/arena.h"
#include "core/base/memory.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

#include <string.h>

typedef struct {
    uint8_t slowdown;
} FIXTURE;

static void M_SetPages(const uint8_t back, const uint8_t front)
{
    fake_Playfield = (PLAYFIELD_PAGES) { .back = back, .front = front };
}

static void M_Init(FIXTURE *const f, const uint8_t stage)
{
    Effects_InitSparks();
    TestPalette_Zero();
    memset(f, 0, sizeof(*f));
    TestVideo_Init();
    Draw_ClipReset();
    Palette_Init(Video_SetDac);
    Draw_ChargerInit();
    f->slowdown = 1;
    Background_Init();
    Effects_InitWeather();
    Effects_BeginStage(stage, false);
    memset(&fake_Random, 0, sizeof(fake_Random));
}

static void M_Update(
    FIXTURE *const f, const uint8_t stage, const bool reduce_effects)
{
    Effects_UpdateWeather(stage, reduce_effects, &f->slowdown);
}

static void M_Free(void)
{
    TestVideo_Free();
}

TEST(weather_waits_for_activation)
{
    FIXTURE f;
    M_Init(&f, 0);
    M_SetPages(0, 1);
    M_Update(&f, 0, false);
    CHECK_EQ_INT(fake_Random.cursor, 0);
    M_Free();
}

TEST(weather_spawns_after_ring_draw_and_cleans_both_page_footprints)
{
    FIXTURE f;
    M_Init(&f, 1);
    fake_Random.ring[0] = 0;
    fake_Random.ring[1] = 1;
    M_SetPages(0, 1);
    M_Update(&f, 1, false);
    CHECK_EQ_INT(fake_Random.cursor, 0);
    M_SetPages(0, 1);
    M_Update(&f, 1, false);
    CHECK_EQ_INT(fake_Random.cursor, 2);
    CHECK_EQ_INT(g_Video->pages[0][20 * 640 + 300], 3);
    CHECK_EQ_INT(g_Video->pages[0][21 * 640 + 301], 3);
    CHECK_EQ_INT(g_DrawGrcg->mode, 0);
    M_SetPages(1, 0);
    Effects_InvalidateWeather();
    CHECK_EQ_INT(g_Background->cache.columns[17], 1);
    M_Free();
}

TEST(vortex_runs_sound_shake_palette_and_slowdown_at_original_boundaries)
{
    FIXTURE f;
    M_Init(&f, 2);
    TEST_SOUND sound;
    TestSound_Init(&sound);
    fake_Playfield = (PLAYFIELD_PAGES) { .back = 0, .front = 1, .scroll = 399 };
    for (unsigned frame = 1; frame <= 1000; frame++) {
        M_Update(&f, 2, false);
        Audio_UpdateEffects();
        TestSound_Check(&sound, frame == 168 ? 14 : -1);
        if (frame == 168) {
            CHECK_EQ_INT(f.slowdown, 1);
        } else if (frame == 169) {
            CHECK_EQ_INT(f.slowdown, 3);
            CHECK_EQ_INT(g_Palette->tone, 170);
            CHECK_EQ_INT(g_Video->first_lines, 1);
            CHECK_EQ_INT(g_Video->first_address, 15961);
            CHECK_EQ_INT(g_Video->second_address, 1);
        } else if (frame == 200) {
            CHECK_EQ_INT(f.slowdown, 1);
            CHECK_EQ_INT(g_Palette->colors[0][0], 100);
        } else if (frame == 600) {
            CHECK_EQ_INT(g_Palette->colors[0][2], 100);
        }
    }

    CHECK_EQ_INT(fake_Random.cursor, 0);
    CHECK_EQ_INT(g_DrawGrcg->mode, 0);
    TestSound_Free(&sound);
    M_Free();
}

TEST(portal_restores_and_ors_only_intensity_on_back_page_zero)
{
    static const int16_t lines[] = { 0, 152, 232, 248, 399 };
    for (unsigned mode = 0; mode < 2; mode++) {
        for (unsigned run = 0; run < ARRAY_SIZE(lines); run++) {
            FIXTURE f;
            M_Init(&f, 3);
            static uint8_t pixels[TILE_SOURCE_COUNT * 256];
            const MPN tiles = { .count = TILE_SOURCE_COUNT, .pixels = pixels };
            Background_BeginStage(nullptr, nullptr, 0, &tiles);
            for (int16_t row = 0; row < TILE_ROWS; row++) {
                for (int16_t column = 0; column < TILE_COLUMNS; column++) {
                    Background_SetTile(
                        0, 0, (int16_t)(32 + column * 16), (int16_t)(row * 16),
                        99);
                }
            }
            Background_SetMode(mode == 0 ? TILE_IMAGES : TILE_DISABLED);
            fake_Playfield = (PLAYFIELD_PAGES) {
                .back = 0,
                .front = 1,
                .scroll = lines[run],
            };
            for (unsigned page = 0; page < 2; page++) {
                for (unsigned i = 0; i < VIDEO_PAGE_SIZE; i++) {
                    TestVideo_Set(
                        (uint8_t)page, i,
                        (uint8_t)(((i * 3 + i / 640 + page) & 15) | 0xa0), 1);
                }
            }
            for (unsigned image = 0; image < 100; image++) {
                const unsigned x = 576 + image / 25 * 16;
                const unsigned y = image % 25 * 16;
                CHECK_EQ_INT(g_Background->sources[image], x / 8 + y * 80);
                for (unsigned row = 0; row < 16; row++) {
                    for (unsigned pixel = 0; pixel < 16; pixel++) {
                        TestVideo_Set(
                            0, (y + row) * 640 + x + pixel,
                            image == 99 ? 0 : ((image + row + pixel) & 1) * 8,
                            1);
                    }
                }
            }
            uint8_t *const expected = Mem_Alloc(VIDEO_PAGE_SIZE * 2);
            memcpy(expected, g_Video->pages[0], VIDEO_PAGE_SIZE * 2);
            M_Update(&f, 3, false);
            fake_Playfield.back = 1;
            Video_AccessPage(1);
            M_Update(&f, 3, false);
            CHECK(
                memcmp(
                    expected + VIDEO_PAGE_SIZE, g_Video->pages[1],
                    VIDEO_PAGE_SIZE)
                == 0);
            if (mode == 0) {
                const unsigned top = (156 + lines[run]) % 400;
                for (unsigned row = top / 16; row <= (top + 95) / 16; row++) {
                    for (unsigned y = 0; y < 16; y++) {
                        for (unsigned x = 176; x < 272; x++) {
                            expected[((row % 25) * 16 + y) * 640 + x] &= 7;
                        }
                    }
                }
            }
            const unsigned top = (152 + lines[run]) % 400;
            for (unsigned y = 0; y < 96; y++) {
                for (unsigned x = 0; x < 96; x++) {
                    const unsigned image = y / 16 * 16 + x / 16;
                    expected[((top + y) % 400) * 640 + 176 + x] |=
                        ((image + y % 16 + x % 16) & 1) * 8;
                }
            }
            CHECK(memcmp(expected, g_Video->pages[0], VIDEO_PAGE_SIZE) == 0);
            CHECK_EQ_INT(g_DrawGrcg->mode, 0);
            CHECK_EQ_INT(fake_Random.cursor, 0);
            for (unsigned x = 0; x < TILE_COLUMNS; x++) {
                CHECK_EQ_INT(g_Background->cache.columns[x], 0);
                for (unsigned y = 0; y < TILE_ROWS; y++) {
                    CHECK_EQ_INT(g_Background->cache.dirty[x][y], 0);
                }
            }
            Mem_Free(expected);
            M_Free();
        }
    }
}
