#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_engine_file.h"
#include "tests/test_fonts.h"
#include "th095/anm.h"
#include "th095/engine_config.h"

#include "core/base/memory.h"

#include <stdint.h>
#include <string.h>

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

// Returns the last column with an opaque pixel, or -1.
static int32_t M_LastColumn(const IMAGE *const image)
{
    for (int32_t x = image->width - 1; x >= 0; x--) {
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

// A sprite of 128 by 15 pixels from row 16 of a 256 pixel wide texture.
static ANM_SPRITE M_Sprite(void)
{
    return (ANM_SPRITE) {
        .texture = M_TEXTURE,
        .y0 = 16.0f,
        .x1 = 128.0f,
        .y1 = 31.0f,
        .texture_width = 256.0f,
        .texture_height = 64.0f,
        .width = 128.0f,
        .height = 15.0f,
        .scale_x = 1.0f,
        .scale_y = 1.0f,
    };
}

static void M_Setup(void)
{
    TestFonts_UseBuiltin();
    GfxRecorder_Start();
    CHECK(IS_OK(Anm_InitText(nullptr)));
    CHECK(IS_OK(Anm_CreateTexture(M_TEXTURE, 256, 64, ANM_TEXTURE_A4R4G4B4)));
}

static void M_Teardown(void)
{
    Anm_FreeTexture(M_TEXTURE);
    Anm_ShutdownText();
    GfxRecorder_Stop();
}

// The original draws into the whole width of the texture's rows.
TEST(text_fills_only_the_sprite_rows)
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
            if (y < 16 || y >= 31) {
                CHECK_EQ_INT(M_Pixel(image, x, y)[3], 0);
            }
        }
    }
    CHECK(M_CountDark(image, 100) > 0);
    M_Teardown();
}

// The original draws the shadow in black whatever the text's color, so
// white text leaves only grey pixels.
TEST(text_shadow_is_black)
{
    M_Setup();
    const ANM_SPRITE sprite = M_Sprite();
    ANM_VM vm = { .sprite_data = &sprite };
    CHECK(IS_OK(Anm_RenderText(&vm, ANM_TEXT_LEFT, 0xffffff, "■")));
    const IMAGE *const image = M_Image();
    int32_t black = 0;
    for (int32_t y = 0; y < image->height; y++) {
        for (int32_t x = 0; x < image->width; x++) {
            const uint8_t *const pixel = M_Pixel(image, x, y);
            if (pixel[3] == 0) {
                continue;
            }
            CHECK_EQ_INT(pixel[1], pixel[0]);
            CHECK_EQ_INT(pixel[2], pixel[0]);
            black += pixel[3] > 200 && pixel[0] == 0;
        }
    }
    CHECK(black > 0);
    M_Teardown();
}

// "■A■" is 5 bytes in CP932, so right aligned text starts 128 - 5 * 15 / 2
// pixels in, and centered text 64 - 5 * 15 / 4.
TEST(aligned_text_moves_by_its_byte_count)
{
    M_Setup();
    const ANM_SPRITE sprite = M_Sprite();
    ANM_VM vm = { .sprite_data = &sprite };
    CHECK(IS_OK(Anm_RenderText(&vm, ANM_TEXT_LEFT, 0xffffff, "■A■")));
    const int32_t left = M_FirstColumn(M_Image());
    CHECK(IS_OK(Anm_RenderText(&vm, ANM_TEXT_RIGHT, 0xffffff, "■A■")));
    const int32_t right = M_FirstColumn(M_Image());
    CHECK(right - left >= 88 && right - left <= 92);
    CHECK(IS_OK(Anm_RenderText(&vm, ANM_TEXT_CENTER, 0xffffff, "■A■")));
    const int32_t center = M_FirstColumn(M_Image());
    CHECK(center - left >= 43 && center - left <= 47);
    M_Teardown();
}

// With align_by_width, right aligned text ends 4 pixels left of the
// sprite's right edge, and centered text sits on the sprite's center.
TEST(text_aligned_by_width_ends_at_the_right_edge)
{
    TestEngineFile_Load(
        EngineConfig_Load, "{text_layout: {align_by_width: true}}");
    M_Setup();
    const ANM_SPRITE sprite = M_Sprite();
    ANM_VM vm = { .sprite_data = &sprite };
    CHECK(IS_OK(Anm_RenderText(&vm, ANM_TEXT_LEFT, 0xffffff, "WWWW")));
    const int32_t left = M_FirstColumn(M_Image());
    CHECK(IS_OK(Anm_RenderText(&vm, ANM_TEXT_RIGHT, 0xffffff, "WWWW")));
    const int32_t right = M_FirstColumn(M_Image()) - left;
    // The last lit column falls within the pad of the 128 pixel sprite.
    const int32_t end = M_LastColumn(M_Image());
    CHECK(end >= 120 && end <= 127);
    CHECK(IS_OK(Anm_RenderText(&vm, ANM_TEXT_CENTER, 0xffffff, "WWWW")));
    const int32_t center = M_FirstColumn(M_Image()) - left;
    CHECK(right > 0);
    CHECK(right - center * 2 >= -6 && right - center * 2 <= -2);
    M_Teardown();
    EngineConfig_Free();
}

TEST(narrow_text_is_not_drawn)
{
    M_Setup();
    const ANM_SPRITE sprite = M_Sprite();
    ANM_VM vm = { .sprite_data = &sprite, .font_width = 8 };
    CHECK(IS_OK(Anm_RenderText(&vm, ANM_TEXT_LEFT, 0xffffff, "■")));
    CHECK(vm.visible);
    CHECK_EQ_INT(M_FirstColumn(M_Image()), -1);
    M_Teardown();
}

TEST(a_texture_keeps_its_pixels_rounded_to_its_depth)
{
    M_Setup();
    IMAGE image = Image_Create(2, 1, &g_HeapAllocator);
    memset(image.pixels, 0x5a, 8);
    const GFX_RECT rectangle = { 3, 2, 2, 1 };
    CHECK(IS_OK(Anm_UpdateTexture(M_TEXTURE, rectangle, &image)));
    Image_Free(&image);
    const IMAGE *const kept = Anm_GetTextureImage(M_TEXTURE);
    CHECK(kept != nullptr);
    CHECK_EQ_INT(kept->width, 256);
    CHECK_EQ_INT(M_Pixel(kept, 4, 2)[0] >> 4, 0x5);
    CHECK_EQ_INT(M_Pixel(kept, 4, 2)[0], M_Pixel(kept, 4, 2)[3]);
    CHECK_EQ_INT(M_Pixel(kept, 5, 2)[3], 0);
    M_Teardown();
    CHECK(Anm_GetTextureImage(M_TEXTURE) == nullptr);
}
