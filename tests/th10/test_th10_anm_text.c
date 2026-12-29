#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_fonts.h"
#include "th10/anm.h"

#include <stdint.h>

#define M_TEXTURE 100

static const uint8_t *M_Pixel(
    const IMAGE *const image, const int32_t x, const int32_t y)
{
    return image->pixels + ((size_t)y * (size_t)image->width + (size_t)x) * 4;
}

static const IMAGE *M_Image(void)
{
    return GfxRecorder_TextureImage(Anm_GetTexture(M_TEXTURE));
}

// Returns the first column with an opaque pixel, or -1.
static int32_t M_FirstColumn(const IMAGE *const image)
{
    for (int32_t x = 0; x < image->width; x++) {
        for (int32_t y = 0; y < image->height; y++) {
            if (M_Pixel(image, x, y)[3] > 32) {
                return x;
            }
        }
    }
    return -1;
}

// Counts the opaque pixels whose red is below red.
static int32_t M_CountDark(const IMAGE *const image, const int32_t red)
{
    int32_t count = 0;
    for (int32_t y = 0; y < image->height; y++) {
        for (int32_t x = 0; x < image->width; x++) {
            const uint8_t *const pixel = M_Pixel(image, x, y);
            if (pixel[3] > 200 && pixel[0] < red) {
                count++;
            }
        }
    }
    return count;
}

// A sprite of 128 by 17 pixels from row 16 of the texture.
static ANM_SPRITE M_Sprite(void)
{
    return (ANM_SPRITE) {
        .texture = M_TEXTURE,
        .y0 = 16.0f,
        .x1 = 128.0f,
        .y1 = 33.0f,
        .texture_width = 256.0f,
        .texture_height = 64.0f,
        .width = 128.0f,
        .height = 17.0f,
        .scale_x = 1.0f,
        .scale_y = 1.0f,
    };
}

static void M_Setup(void)
{
    TestFonts_UseBuiltin();
    GfxRecorder_Start();
    CHECK(IS_OK(Anm_InitText(nullptr)));
    CHECK(IS_OK(Anm_CreateTexture(M_TEXTURE, 256, 64, ANM_TEXTURE_RGBA8)));
}

static void M_Teardown(void)
{
    Anm_FreeTexture(M_TEXTURE);
    Anm_ShutdownText();
    GfxRecorder_Stop();
}

TEST(text_fills_only_the_sprite_rect)
{
    M_Setup();
    const ANM_SPRITE sprite = M_Sprite();
    ANM_VM vm = { .sprite_data = &sprite };
    CHECK(IS_OK(Anm_RenderText(&vm, ANM_TEXT_LEFT, 0xffffff, "■")));
    CHECK(vm.visible);
    const IMAGE *const image = M_Image();
    const int32_t left = M_FirstColumn(image);
    CHECK(left >= 0 && left < 4);
    for (int32_t y = 0; y < image->height; y++) {
        for (int32_t x = 0; x < image->width; x++) {
            if (y < 16 || y >= 33 || x >= 128) {
                CHECK_EQ_INT(M_Pixel(image, x, y)[3], 0);
            }
        }
    }
    M_Teardown();
}

// "■A■" is 5 bytes in CP932, each 8 pixels wide at height 17 on the
// surface, which the original then scales by 128 / (2 * 128 + 22) to fit.
TEST(aligned_text_moves_by_its_byte_count)
{
    M_Setup();
    const ANM_SPRITE sprite = M_Sprite();
    ANM_VM vm = { .sprite_data = &sprite };
    CHECK(IS_OK(Anm_RenderText(&vm, ANM_TEXT_LEFT, 0xffffff, "■A■")));
    const int32_t left = M_FirstColumn(M_Image());
    CHECK(IS_OK(Anm_RenderText(&vm, ANM_TEXT_RIGHT, 0xffffff, "■A■")));
    const int32_t right = M_FirstColumn(M_Image());
    CHECK(right - left >= 78 && right - left <= 84);
    CHECK(IS_OK(Anm_RenderText(&vm, ANM_TEXT_CENTER, 0xffffff, "■A■")));
    const int32_t center = M_FirstColumn(M_Image());
    CHECK(center - left >= 38 && center - left <= 43);
    M_Teardown();
}

// "ééé" has no CP932 form, so its byte count is that of its 6 UTF-8
// bytes, twice the width that its 3 half-width glyphs draw at.
TEST(text_aligned_by_width_ends_at_the_right_edge)
{
    M_Setup();
    const ANM_SPRITE sprite = M_Sprite();
    ANM_VM vm = { .sprite_data = &sprite };
    CHECK(IS_OK(Anm_RenderText(&vm, ANM_TEXT_RIGHT, 0xffffff, "ééé")));
    const int32_t by_bytes = M_FirstColumn(M_Image());
    CHECK(IS_OK(Anm_RenderText(&vm, ANM_TEXT_RIGHT_BY_WIDTH, 0xffffff, "ééé")));
    const int32_t by_width = M_FirstColumn(M_Image());
    CHECK(by_bytes >= 0 && by_width > by_bytes && by_width < 128);
    M_Teardown();
}

TEST(plain_text_has_no_shadow)
{
    M_Setup();
    const ANM_SPRITE sprite = M_Sprite();
    ANM_VM vm = { .sprite_data = &sprite };
    CHECK(IS_OK(Anm_RenderText(&vm, ANM_TEXT_LEFT, 0xffffff, "■")));
    CHECK(M_CountDark(M_Image(), 100) > 0);
    vm.plain_text = true;
    CHECK(IS_OK(Anm_RenderText(&vm, ANM_TEXT_LEFT, 0xffffff, "■")));
    CHECK_EQ_INT(M_CountDark(M_Image(), 100), 0);
    M_Teardown();
}

TEST(text_8_pixels_high_or_less_is_not_drawn)
{
    M_Setup();
    const ANM_SPRITE sprite = M_Sprite();
    ANM_VM vm = { .sprite_data = &sprite, .font_height = 8 };
    CHECK(IS_OK(Anm_RenderText(&vm, ANM_TEXT_LEFT, 0xffffff, "■")));
    CHECK(vm.visible);
    CHECK_EQ_INT(M_FirstColumn(M_Image()), -1);
    M_Teardown();
}
