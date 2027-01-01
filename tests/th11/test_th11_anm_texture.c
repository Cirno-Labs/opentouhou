#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "th11/anm.h"
#include "th11/settings.h"

#include "core/base/memory.h"

#include <string.h>

static const uint8_t m_Colors[12] = {
    255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255,
};

TEST(screen_copies_queue_four_and_take_the_floor_pixel_this_frame)
{
    GfxRecorder_Start();
    Settings_Reset();
    CHECK(Result_Ignore(Anm_CreateTexture(0, 2, 1, ANM_TEXTURE_RGBA8)));
    IMAGE screen = Image_Create(640, 480, &g_HeapAllocator);
    memcpy(screen.pixels, m_Colors, sizeof(m_Colors));
    GfxRecorder_SetScreen(&screen);
    Gfx_BeginTick((GFX_COLOR) {});
    for (int32_t i = 0; i < 4; i++) {
        CHECK(Anm_RequestScreenCopy(
            0, (GFX_RECT) { 0, 0, 3, 1 }, (GFX_RECT) { 0, 0, 2, 1 }));
    }
    CHECK(!Anm_RequestScreenCopy(
        0, (GFX_RECT) { 0, 0, 3, 1 }, (GFX_RECT) { 0, 0, 2, 1 }));
    CHECK(Anm_HasScreenCopy());
    CHECK(Result_Ignore(Anm_FlushScreenCopies()));
    CHECK(!Anm_HasScreenCopy());
    CHECK_EQ_INT(GfxRecorder_ReadCount(), 4);
    const uint8_t *const pixels = GfxRecorder_TexturePixels(Anm_GetTexture(0));
    CHECK(memcmp(pixels, m_Colors, 4) == 0);
    CHECK(memcmp(&pixels[4], &m_Colors[4], 4) == 0);
    Gfx_EndTick();
    Image_Free(&screen);
    Anm_FreeTexture(0);
    GfxRecorder_Stop();
}

TEST(a_screen_copy_from_four_to_three_pixels_takes_the_floor_pixels)
{
    static const uint8_t colors[16] = {
        10, 0, 0, 255, 20, 0, 0, 255, 30, 0, 0, 255, 40, 0, 0, 255,
    };
    GfxRecorder_Start();
    Settings_Reset();
    CHECK(Result_Ignore(Anm_CreateTexture(0, 3, 1, ANM_TEXTURE_RGBA8)));
    IMAGE screen = Image_Create(640, 480, &g_HeapAllocator);
    memcpy(screen.pixels, colors, sizeof(colors));
    GfxRecorder_SetScreen(&screen);
    Gfx_BeginTick((GFX_COLOR) {});
    CHECK(Anm_RequestScreenCopy(
        0, (GFX_RECT) { 0, 0, 4, 1 }, (GFX_RECT) { 0, 0, 3, 1 }));
    CHECK(Result_Ignore(Anm_FlushScreenCopies()));
    const uint8_t *const pixels = GfxRecorder_TexturePixels(Anm_GetTexture(0));
    CHECK_EQ_INT(pixels[0], 10);
    CHECK_EQ_INT(pixels[4], 20);
    CHECK_EQ_INT(pixels[8], 30);
    Gfx_EndTick();
    Image_Free(&screen);
    Anm_FreeTexture(0);
    GfxRecorder_Stop();
}

TEST(default_texture_copy_uses_the_wrapped_triangle_upscale)
{
    GfxRecorder_Start();
    Settings_Reset();
    CHECK(Result_Ignore(Anm_CreateTexture(0, 4, 4, ANM_TEXTURE_RGBA8)));
    CHECK(Result_Ignore(Anm_CreateTexture(1, 12, 12, ANM_TEXTURE_RGBA8)));
    IMAGE input = Image_Create(4, 4, &g_HeapAllocator);
    for (int32_t i = 0; i < 16; i++) {
        input.pixels[i * 4] = (uint8_t)(i * 37 + 11);
        input.pixels[i * 4 + 1] = (uint8_t)(i * 53 + 7);
        input.pixels[i * 4 + 2] = (uint8_t)(i * 13 + 3);
        input.pixels[i * 4 + 3] = 255;
    }
    CHECK(
        Result_Ignore(Anm_UpdateTexture(0, (GFX_RECT) { 0, 0, 4, 4 }, &input)));
    CHECK(Result_Ignore(Anm_CopyTextureRect(
        1, (GFX_RECT) { 0, 0, 12, 12 }, 0, (GFX_RECT) { 0, 0, 4, 4 })));
    const uint8_t *const first = GfxRecorder_TexturePixels(Anm_GetTexture(1));
    CHECK_EQ_INT(first[0], 0x53);
    CHECK_EQ_INT(first[1], 0x49);
    CHECK_EQ_INT(first[2], 0x44);
    CHECK_EQ_INT(first[3], 255);
    CHECK_EQ_INT(first[12 * 4], 0x37);
    CHECK_EQ_INT(first[12 * 4 + 1], 0x43);
    CHECK_EQ_INT(first[12 * 4 + 2], 0x19);
    CHECK_EQ_INT(first[36 * 4], 0x5a);
    CHECK_EQ_INT(first[36 * 4 + 1], 0x91);
    CHECK_EQ_INT(first[36 * 4 + 2], 0x33);
    Image_Free(&input);
    Anm_FreeTexture(1);
    Anm_FreeTexture(0);
    GfxRecorder_Stop();
}

TEST(failed_screen_copies_are_consumed_and_later_commands_still_run)
{
    GfxRecorder_Start();
    Settings_Reset();
    CHECK(Result_Ignore(Anm_CreateTexture(0, 1, 1, ANM_TEXTURE_RGBA8)));
    IMAGE screen = Image_Create(640, 480, &g_HeapAllocator);
    memset(screen.pixels, 255, (size_t)screen.width * screen.height * 4);
    GfxRecorder_SetScreen(&screen);
    CHECK(Anm_RequestScreenCopy(
        0, (GFX_RECT) { -1, 0, 1, 1 }, (GFX_RECT) { 0, 0, 1, 1 }));
    CHECK(Anm_RequestScreenCopy(
        0, (GFX_RECT) { 0, 0, 1, 1 }, (GFX_RECT) { 0, 0, 1, 1 }));
    CHECK(!Result_Ignore(Anm_FlushScreenCopies()));
    CHECK(!Anm_HasScreenCopy());
    CHECK_EQ_INT(GfxRecorder_TexturePixels(Anm_GetTexture(0))[0], 255);
    Image_Free(&screen);
    Anm_FreeTexture(0);
    GfxRecorder_Stop();
}

TEST(same_size_rgb565_surface_copies_keep_low_packed_bits)
{
    GfxRecorder_Start();
    Settings_Reset();
    CHECK(Result_Ignore(Anm_CreateTexture(0, 4, 4, ANM_TEXTURE_R5G6B5)));
    CHECK(Result_Ignore(Anm_CreateTexture(1, 4, 4, ANM_TEXTURE_R5G6B5)));
    IMAGE input = Image_Create(4, 4, &g_HeapAllocator);
    for (int32_t i = 0; i < 16; i++) {
        memcpy(&input.pixels[i * 4], &(GFX_COLOR) { 24, 0, 0, 255 }, 4);
    }
    CHECK(
        Result_Ignore(Anm_UpdateTexture(0, (GFX_RECT) { 0, 0, 4, 4 }, &input)));
    CHECK(Result_Ignore(Anm_CopyTextureRect(
        1, (GFX_RECT) { 0, 0, 4, 4 }, 0, (GFX_RECT) { 0, 0, 4, 4 })));
    const uint8_t *const copied = GfxRecorder_TexturePixels(Anm_GetTexture(1));
    CHECK(memcmp(copied, input.pixels, 4 * 4 * 4) == 0);
    Image_Free(&input);
    Anm_FreeTexture(1);
    Anm_FreeTexture(0);
    GfxRecorder_Stop();
}

TEST(texture_copy_rejects_empty_and_out_of_bounds_rectangles_before_resizing)
{
    GfxRecorder_Start();
    Settings_Reset();
    CHECK(Result_Ignore(Anm_CreateTexture(0, 1, 1, ANM_TEXTURE_RGBA8)));
    IMAGE input = Image_Create(1, 1, &g_HeapAllocator);
    memcpy(input.pixels, m_Colors, 4);
    CHECK(
        Result_Ignore(Anm_UpdateTexture(0, (GFX_RECT) { 0, 0, 1, 1 }, &input)));
    const GFX_RECT valid = { 0, 0, 1, 1 };
    const GFX_RECT invalid[] = {
        { 0, 0, 0, 1 },         { -1, 0, 1, 1 }, { 0, 0, INT32_MAX, 1 },
        { INT32_MAX, 0, 1, 1 }, { 0, 1, 1, 1 },
    };
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
        CHECK(!Result_Ignore(Anm_CopyTextureRect(0, valid, 0, invalid[i])));
        CHECK(!Result_Ignore(Anm_CopyTextureRect(0, invalid[i], 0, valid)));
        CHECK(
            memcmp(GfxRecorder_TexturePixels(Anm_GetTexture(0)), m_Colors, 4)
            == 0);
    }
    Image_Free(&input);
    Anm_FreeTexture(0);
    GfxRecorder_Stop();
}
