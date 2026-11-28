#include "tests/test.h"
#include "tests/th02/fakes/random.h"
#include "tests/th02/th02_palette.h"
#include "tests/th02/th02_sound.h"
#include "tests/th02/th02_sprites.h"
#include "th02/background.h"
#include "th02/display/draw.h"
#include "th02/display/palette.h"
#include "th02/effects.h"
#include "th02/random.h"

#include "core/base/arena.h"
#include "core/base/memory.h"

#include <string.h>

TEST(loads_pre_shifted_mask_words_from_sparks_sheet)
{
    VFS *const vfs = Th02Test_Sprites();
    SPARK_IMAGES images;
    CHECK(IS_OK(Sprites_LoadSparks(vfs, &images)));
    CHECK_EQ_INT(images.rows[0][0][0], 0x0010);
    CHECK_EQ_INT(images.rows[7][7][7], 0x7800);
    Vfs_Destroy(vfs);
}

TEST(missing_sparks_sheet_leaves_images_empty)
{
    VFS *const vfs = Vfs_Create(&g_HeapAllocator);
    SPARK_IMAGES images;
    memset(&images, 0xa5, sizeof(images));
    CHECK(!Result_Ignore(Sprites_LoadSparks(vfs, &images)));
    for (size_t i = 0; i < sizeof(images); i++) {
        CHECK_EQ_INT(((uint8_t *)&images)[i], 0);
    }
    Vfs_Destroy(vfs);
}

TEST(sprite_burst_wraps_angle_numerator_and_nonpositive_counts_only_move_cursor)
{
    Effects_InitSparks();
    Effects_AddSparks(0, 0, 0, 0, 63, false);
    Effects_AddSparks(0, 100, 400, 256, 130, true);
    CHECK_EQ_INT(g_Sparks->next, 1);
    CHECK_EQ_INT(g_Sparks->slots[63].position[0].x, 1600);
    CHECK_EQ_INT(g_Sparks->slots[63].position[0].y, 0);
    CHECK_EQ_INT(g_Sparks->slots[63].drawing, 14);
    CHECK_EQ_INT(g_Sparks->slots[63].velocity.x, 255);
    CHECK_EQ_INT(g_Sparks->slots[63].velocity.y, 25);
    const SPARKS before = *g_Sparks;
    Effects_AddSparks(1, 0, 0, 0, 0, true);
    CHECK(memcmp(g_Sparks, &before, sizeof(*g_Sparks)) == 0);
    Effects_AddSparks(1, 0, 0, 0, -2, true);
    CHECK_EQ_INT(g_Sparks->next, 63);
    CHECK(memcmp(g_Sparks->slots, before.slots, sizeof(g_Sparks->slots)) == 0);
}

typedef struct {
    uint8_t slowdown;
} FIXTURE;

static PLAYFIELD_PAGES M_Pages(const uint8_t back, const uint8_t front)
{
    return (PLAYFIELD_PAGES) { .back = back, .front = front };
}

static void M_Init(FIXTURE *const f, const uint8_t stage)
{
    Effects_InitSparks();
    TestPalette_Zero();
    memset(&fake_Rng, 0, sizeof(fake_Rng));
    memset(f, 0, sizeof(*f));
    Video_Init(&g_HeapAllocator);
    Draw_ClipReset();
    Palette_Init();
    Draw_ChargerInit();
    f->slowdown = 1;
    Background_Init();
    Effects_InitWeather();
    Effects_ResetWeatherStage(stage);
}

static void M_Update(
    FIXTURE *const f, const uint8_t stage, const bool reduce_effects,
    const PLAYFIELD_PAGES pages)
{
    Effects_UpdateWeather(pages, stage, reduce_effects, &f->slowdown);
}

static void M_Free(void)
{
    Mem_Free(g_Video.pages[0]);
}

TEST(weather_waits_for_activation_and_keeps_persistent_state_between_stages)
{
    FIXTURE f;
    M_Init(&f, 0);
    const STAGE_EFFECTS before = *g_StageEffects;
    M_Update(&f, 0, false, M_Pages(0, 1));
    CHECK(memcmp(g_StageEffects, &before, sizeof(before)) == 0);
    CHECK_EQ_INT(fake_Rng.cursor, 0);
    Effects_StartStorm();
    Effects_StartLightning();
    CHECK_EQ_INT(g_StageEffects->storm_frame, 1);
    Effects_ResetWeatherStage(1);
    CHECK_EQ_INT(g_StageEffects->stage, 1);
    CHECK_EQ_INT(g_StageEffects->vortex_frame, 0);
    CHECK_EQ_INT(g_StageEffects->storm_frame, 1);
    CHECK_EQ_INT(g_StageEffects->lightning_frame, 1);
    M_Free();
}

TEST(weather_spawns_after_ring_draw_and_cleans_both_page_footprints)
{
    FIXTURE f;
    M_Init(&f, 1);
    fake_Rng.ring[0] = 0;
    fake_Rng.ring[1] = 1;
    M_Update(&f, 1, false, M_Pages(0, 1));
    CHECK_EQ_INT(fake_Rng.cursor, 0);
    CHECK_EQ_INT(g_Sparks->acceleration_x, -1);
    M_Update(&f, 1, false, M_Pages(0, 1));
    const STAGE_PARTICLE *p = &g_StageEffects->particles[0];
    CHECK_EQ_INT(fake_Rng.cursor, 2);
    CHECK_EQ_INT(p->speed, 4);
    CHECK_EQ_INT(p->position[0].x, 300);
    CHECK_EQ_INT(p->position[0].y, 20);
    CHECK_EQ_INT(p->position[1].x, 304);
    CHECK_EQ_INT(p->position[1].y, 16);
    CHECK_EQ_INT(g_Video.pages[0][20 * 640 + 300], 3);
    CHECK_EQ_INT(g_Video.pages[0][21 * 640 + 301], 3);
    CHECK_EQ_INT(g_Grcg->mode, 0);
    Effects_InvalidateWeather(M_Pages(1, 0));
    CHECK_EQ_INT(p->position[1].x, 300);
    CHECK_EQ_INT(p->position[1].y, 20);
    CHECK_EQ_INT(g_Background->cache.columns[17], 1);
    M_Free();
}

TEST(vortex_runs_sound_shake_palette_and_slowdown_at_original_boundaries)
{
    FIXTURE f;
    M_Init(&f, 2);
    TEST_SOUND sound;
    TestSound_Init(&sound);
    const PLAYFIELD_PAGES pages = { .back = 0, .front = 1, .scroll = 399 };
    for (unsigned frame = 1; frame <= 1000; frame++) {
        M_Update(&f, 2, false, pages);
        Audio_UpdateEffects();
        TestSound_Check(&sound, frame == 168 ? 14 : -1);
        if (frame == 168) {
            CHECK_EQ_INT(f.slowdown, 1);
        } else if (frame == 169) {
            CHECK_EQ_INT(f.slowdown, 3);
            CHECK_EQ_INT(g_Palette->tone, 170);
            CHECK_EQ_INT(g_Video.first_lines, 1);
            CHECK_EQ_INT(g_Video.first_address, 15961);
            CHECK_EQ_INT(g_Video.second_address, 1);
        } else if (frame == 200) {
            CHECK_EQ_INT(f.slowdown, 1);
            CHECK_EQ_INT(g_StageEffects->radius, 0);
            CHECK_EQ_INT(g_StageEffects->angle, 1);
            CHECK_EQ_INT(g_Palette->colors[0][0], 100);
        } else if (frame == 600) {
            CHECK_EQ_INT(g_Palette->colors[0][2], 100);
        }
    }
    CHECK_EQ_INT(g_StageEffects->vortex_frame, 200);

    CHECK_EQ_INT(fake_Rng.cursor, 0);
    CHECK_EQ_INT(g_Grcg->mode, 0);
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
            Background_SetSources(&tiles);
            for (int16_t row = 0; row < TILE_ROWS; row++) {
                for (int16_t column = 0; column < TILE_COLUMNS; column++) {
                    Background_SetTile(
                        0, 0, (int16_t)(32 + column * 16), (int16_t)(row * 16),
                        99);
                }
            }
            Background_SetMode(mode == 0 ? TILE_IMAGES : TILE_DISABLED);
            PLAYFIELD_PAGES pages = { .back = 0,
                                      .front = 1,
                                      .scroll = lines[run] };
            for (unsigned page = 0; page < 2; page++) {
                for (unsigned i = 0; i < VIDEO_PAGE_SIZE; i++) {
                    g_Video.pages[page][i] =
                        (uint8_t)(((i * 3 + i / 640 + page) & 15) | 0xa0);
                }
            }
            for (unsigned image = 0; image < 100; image++) {
                const unsigned x = 576 + image / 25 * 16;
                const unsigned y = image % 25 * 16;
                CHECK_EQ_INT(g_Background->sources[image], x / 8 + y * 80);
                for (unsigned row = 0; row < 16; row++) {
                    for (unsigned pixel = 0; pixel < 16; pixel++) {
                        g_Video.pages[0][(y + row) * 640 + x + pixel] =
                            image == 99 ? 0 : ((image + row + pixel) & 1) * 8;
                    }
                }
            }
            uint8_t *const expected = Mem_Alloc(VIDEO_PAGE_SIZE * 2);
            memcpy(expected, g_Video.pages[0], VIDEO_PAGE_SIZE * 2);
            M_Update(&f, 3, false, pages);
            const STAGE_EFFECTS state = *g_StageEffects;
            pages.back = 1;
            g_Video.drawing_page = 1;
            M_Update(&f, 3, false, pages);
            CHECK(memcmp(&state, g_StageEffects, sizeof(state)) == 0);
            CHECK(
                memcmp(
                    expected + VIDEO_PAGE_SIZE, g_Video.pages[1],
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
            CHECK(memcmp(expected, g_Video.pages[0], VIDEO_PAGE_SIZE) == 0);
            CHECK_EQ_INT(g_StageEffects->portal_top, top);
            CHECK_EQ_INT(g_Grcg->mode, 0);
            CHECK_EQ_INT(fake_Rng.cursor, 0);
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
