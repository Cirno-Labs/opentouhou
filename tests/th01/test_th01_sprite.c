#include "tests/test.h"
#include "tests/th01/th01_video.h"
#include "th01/display/shape.h"
#include "th01/display/sprite.h"

#include "core/base/memory.h"

#include <string.h>

static uint8_t m_Expected[VIDEO_PAGE_SIZE];

static void M_Video(void)
{
    Mem_Free(g_Video->pages[0]);
    Video_Init(&g_HeapAllocator);
    for (int32_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
        g_Video->pages[0][i] = 7;
        g_Video->pages[1][i] = i % 16;
        m_Expected[i] = 7;
    }
}

TEST(ptn_quarters_restore_and_row_wrapping)
{
    uint8_t pixels[1024];
    for (int32_t i = 0; i < 1024; i++) {
        pixels[i] = i % 17 == 0 ? 15 : (i / 16) % 15;
    }
    const PTN sprites = { .count = 1, .pixels = pixels };
    const int16_t positions[] = { -8, -4, 0, 4, 608, 612, 616, 636 };
    for (int32_t q = -1; q < 4; q++) {
        for (size_t p = 0; p < ARRAY_SIZE(positions); p++) {
            M_Video();
            const int32_t width = q < 0 ? 32 : 16;
            const int32_t x0 = q < 0 ? 0 : (q % 2) * 16;
            const int32_t y0 = q < 0 ? 0 : (q / 2) * 16;
            const int32_t byte_x =
                positions[p] >= 0 ? positions[p] / 8 : (positions[p] - 7) / 8;
            for (int32_t y = 0; y < width; y++) {
                for (int32_t x = 0; x < width; x++) {
                    const uint8_t pixel = pixels[(y + y0) * 32 + x + x0];
                    const int32_t offset = (384 + y) * 640 + byte_x * 8 + x;
                    if (offset >= 0 && offset < VIDEO_PAGE_SIZE
                        && pixel != 15) {
                        m_Expected[offset] = pixel;
                    }
                }
            }
            Sprite_PtnPut(&sprites, 0, q, positions[p], 384);
            CHECK(memcmp(g_Video->pages[0], m_Expected, VIDEO_PAGE_SIZE) == 0);
            Sprite_PtnErase(&sprites, 0, q, positions[p], 384);
            for (int32_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
                if (m_Expected[i] != 7) {
                    CHECK_EQ_INT(g_Video->pages[0][i], g_Video->pages[1][i]);
                }
            }
        }
    }
}

TEST(rect_restore_covers_extra_word_and_wraps_rows)
{
    M_Video();
    Sprite_Restore16(636, 398, 16, 16);
    for (int32_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
        bool restored = false;
        for (int32_t y = 398; y < 414; y++) {
            for (int32_t x = 624; x < 656; x++) {
                if ((((uint32_t)(y * 640 + x)) & 0x3ffffu) == (uint32_t)i) {
                    restored = true;
                }
            }
        }
        CHECK_EQ_INT(g_Video->pages[0][i], restored ? g_Video->pages[1][i] : 7);
    }
    CHECK_EQ_INT(g_Video->drawing_page, 0);
}

TEST(player_masks_raw_color_and_retains_clipping_quirk)
{
    uint8_t pixels[48 * 2];
    uint8_t coverage[48 * 2];
    memset(pixels, 14, sizeof(pixels));
    memset(coverage, 1, sizeof(coverage));
    coverage[8] = 0;
    const BOS sprites = { 48, 2, 1, pixels, coverage };
    M_Video();
    Sprite_PlayerPut(&sprites, 0, -4, 1);
    CHECK_EQ_INT(g_Video->pages[0][632], 7);
    CHECK_EQ_INT(g_Video->pages[0][640], 7);
    CHECK_EQ_INT(g_Video->pages[0][641], 14);
    Sprite_PlayerErase(&sprites, 0, -4, 1);
    CHECK_EQ_INT(g_Video->pages[0][641], g_Video->pages[1][641]);
    M_Video();
    Sprite_PlayerPut(&sprites, 0, 636, 1);
    CHECK_EQ_INT(g_Video->pages[0][1279], 14);
    CHECK_EQ_INT(g_Video->pages[0][1280], 7);
}

TEST(player_overlap_preserves_uncovered_old_pixels_only)
{
    uint8_t pixels[48 * 2];
    uint8_t coverage[48 * 2];
    memset(pixels, 3, sizeof(pixels));
    memset(coverage, 1, 48);
    memset(coverage + 48, 0, 48);
    coverage[48 + 8] = 1;
    const BOS sprites = { 48, 1, 2, pixels, coverage };
    for (int16_t delta = -8; delta <= 8; delta += 8) {
        M_Video();
        Sprite_PlayerPut(&sprites, 0, 16, 2);
        Sprite_PlayerOverlap(&sprites, 1, 0, 16 + delta, 2, 16, 2);
        for (int32_t x = 16; x < 64; x++) {
            CHECK_EQ_INT(
                g_Video->pages[0][1280 + x],
                x == 24 + delta ? 3 : g_Video->pages[1][1280 + x]);
        }
    }
}

TEST(egc_hidden_rows_and_plane_boundary_are_distinct)
{
    M_Video();
    Sprite_Restore16(0, 400, 8, 1);
    CHECK(memcmp(g_Video->pages[0], m_Expected, VIDEO_PAGE_SIZE) == 0);
    Sprite_Restore16(384, 409, 8, 1);
    for (int32_t i = 0; i < 16; i++) {
        CHECK_EQ_INT(g_Video->pages[0][i], g_Video->pages[1][i]);
    }
    CHECK_EQ_INT(g_Video->pages[0][16], 7);
}

TEST(bottom_card_splash_restores_wrapped_top_row)
{
    M_Video();
    Shape_EllipseArcErase(16, 368, 44, 44, 8, 0, 255);
    // The quarter-turn sample is (16, 412), planar byte offset 32962.
    CHECK_EQ_INT(g_Video->pages[0][1552], g_Video->pages[1][1552]);
    CHECK_EQ_INT(g_Video->pages[0][1567], g_Video->pages[1][1567]);
}

TEST(quarter_cycle_rows_and_zero_height)
{
    Mem_Free(g_Video->pages[0]);
    Video_Init(&g_HeapAllocator);
    memset(g_Video->pages[1], 3, VIDEO_PAGE_SIZE);
    Video_SelectDrawingPage(1);
    Sprite_RestoreWave(32, 100, 4, 16, 0, 8, 0);
    CHECK_EQ_INT(g_Video->drawing_page, 1);
    CHECK_EQ_INT(Th01Test_Pixel(0, 32, 100), 0);
    Sprite_RestoreWave(32, 100, 4, 16, 0, 8, 4);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(Th01Test_Pixel(0, 32, 100), 3);
    CHECK_EQ_INT(Th01Test_Pixel(0, 48, 101), 3);
    CHECK_EQ_INT(Th01Test_Pixel(0, 32, 102), 3);
    CHECK_EQ_INT(Th01Test_Pixel(0, 16, 103), 3);
    CHECK_EQ_INT(Th01Test_Pixel(0, 31, 100), 0);
    CHECK_EQ_INT(Th01Test_Pixel(0, 32, 101), 0);
}

TEST(negative_phase_step_and_truncated_displacement)
{
    Mem_Free(g_Video->pages[0]);
    Video_Init(&g_HeapAllocator);
    memset(g_Video->pages[1], 7, VIDEO_PAGE_SIZE);
    Sprite_RestoreWave(16, 100, -4, -1, 1, 1, 2);
    CHECK_EQ_INT(Th01Test_Pixel(0, 16, 100), 7);
    CHECK_EQ_INT(Th01Test_Pixel(0, 0, 100), 0);
    CHECK_EQ_INT(Th01Test_Pixel(0, 16, 101), 7);
}

TEST(wrapped_coordinates_restore_at_planar_boundary)
{
    Mem_Free(g_Video->pages[0]);
    Video_Init(&g_HeapAllocator);
    memset(g_Video->pages[1], 10, VIDEO_PAGE_SIZE);
    Sprite_RestoreWave(16, 410, 257, 0, 32767, 8, 1);
    CHECK_EQ_INT(Th01Test_Pixel(0, 272, 0), 10);
    CHECK_EQ_INT(Th01Test_Pixel(0, 287, 0), 10);
    CHECK_EQ_INT(Th01Test_Pixel(0, 288, 0), 0);
}

TEST(shifted_masks_preserve_byte_order_and_row_overflow)
{
    Mem_Free(g_Video->pages[0]);
    Video_Init(&g_HeapAllocator);
    PELLET_ASSETS assets = {};
    assets.pellets[1][7][0][0] = 1;
    assets.pellets[1][7][0][1] = 0x80;
    Sprite_PelletPut(&assets, 631, 100, 1);
    CHECK_EQ_INT(g_Video->pages[0][100 * 640 + 631], 7);
    CHECK_EQ_INT(g_Video->pages[0][100 * 640 + 632], 7);
    CHECK_EQ_INT(g_Video->pages[0][100 * 640 + 630], 0);
    assets.clouds[0][0][1] = 0x80;
    Sprite_PelletCloud(&assets, 639, 100, 0, false);
    CHECK_EQ_INT(g_Video->pages[0][101 * 640], 7);
    g_Video->pages[1][101 * 640] = 3;
    Sprite_PelletCloud(&assets, 639, 100, 0, true);
    CHECK_EQ_INT(g_Video->pages[0][101 * 640], 3);
}

TEST(clouds_wrap_planar_addresses_at_bottom)
{
    Mem_Free(g_Video->pages[0]);
    Video_Init(&g_HeapAllocator);
    PELLET_ASSETS assets = {};
    assets.clouds[1][10][0] = 0x80;
    Sprite_PelletCloud(&assets, 0, 400, 1, false);
    CHECK_EQ_INT(g_Video->pages[0][32 * 8], 7);
    g_Video->pages[1][32 * 8] = 15;
    Sprite_PelletCloud(&assets, 0, 400, 1, true);
    CHECK_EQ_INT(g_Video->pages[0][32 * 8], 6);
}

TEST(cloud_restore_clears_current_page_then_ors_and_keeps_empty_selector)
{
    Mem_Free(g_Video->pages[0]);
    Video_Init(&g_HeapAllocator);
    PELLET_ASSETS assets = {};
    Video_SelectDrawingPage(1);
    Sprite_PelletCloud(&assets, 100, 100, 0, true);
    CHECK_EQ_INT(g_Video->drawing_page, 1);
    assets.clouds[0][0][0] = 0x80;
    const int32_t pixel = 100 * 640 + 96;
    g_Video->pages[0][pixel] = 9;
    g_Video->pages[1][pixel] = 15;
    Sprite_PelletCloud(&assets, 100, 100, 0, true);
    CHECK_EQ_INT(g_Video->pages[1][pixel], 0);
    CHECK_EQ_INT(g_Video->pages[0][pixel], 9);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    g_Video->pages[0][pixel] = 8;
    Sprite_PelletCloud(&assets, 100, 100, 0, false);
    CHECK_EQ_INT(g_Video->pages[0][pixel], 7);
}
