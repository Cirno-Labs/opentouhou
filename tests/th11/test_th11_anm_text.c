#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_engine_file.h"
#include "tests/test_fonts.h"
#include "tests/th11/th11_anm_builder.h"
#include "th11/anm.h"
#include "th11/engine_config.h"
#include "th11/random.h"
#include "th11/settings.h"

#include "core/base/utils.h"
#include "core/io/reader.h"
#include "core/text/font_registry.h"

#include <SDL3/SDL.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define M_TEXTURE 100

static ANM_SPRITE M_Sprite(void)
{
    return (ANM_SPRITE) {
        .texture = M_TEXTURE,
        .y0 = 16,
        .x1 = 128,
        .y1 = 33,
        .width = 128,
        .height = 17,
        .texture_width = 256,
        .texture_height = 64,
        .scale_x = 1,
        .scale_y = 1,
    };
}

static const IMAGE *M_Image(void)
{
    return GfxRecorder_TextureImage(Anm_GetTexture(M_TEXTURE));
}

static void M_Setup(void)
{
    TestFonts_UseBuiltin();
    GfxRecorder_Start();
    CHECK(Result_Ignore(Anm_InitText("IPAGothic")));
    CHECK(Result_Ignore(
        Anm_CreateTexture(M_TEXTURE, 256, 64, ANM_TEXTURE_RGBA8)));
}

static void M_Teardown(void)
{
    Anm_FreeTexture(M_TEXTURE);
    Anm_ShutdownText();
    GfxRecorder_Stop();
    FontRegistry_Reset(false);
}

static RESULT M_Render(
    ANM_VM *const vm, const ANM_TEXT_ALIGN align, const char *const text)
{
    return Anm_RenderText(vm, align, 0, 0xffffff, 0, ANM_TEXT_GOTHIC, 0, text);
}

static IMAGE M_Copy(void)
{
    const IMAGE *const image = M_Image();
    IMAGE copy;
    CHECK(Result_Ignore(Image_Crop(
        image, 0, 0, image->width, image->height, &g_HeapAllocator, &copy)));
    return copy;
}

static bool M_Same(const IMAGE *const first, const IMAGE *const second)
{
    return first->width == second->width && first->height == second->height
        && memcmp(
               first->pixels, second->pixels,
               (size_t)first->width * first->height * 4)
        == 0;
}

static int32_t M_FirstColumn(const IMAGE *const image)
{
    for (int32_t x = 0; x < image->width; x++) {
        for (int32_t y = 0; y < image->height; y++) {
            if (image->pixels[((size_t)y * image->width + x) * 4 + 3] > 32) {
                return x;
            }
        }
    }
    return -1;
}

static int32_t M_InkHeight(const IMAGE *const image)
{
    int32_t top = image->height;
    int32_t bottom = -1;
    for (int32_t y = 0; y < image->height; y++) {
        for (int32_t x = 0; x < image->width; x++) {
            if (image->pixels[((size_t)y * image->width + x) * 4 + 3] != 0) {
                top = top < y ? top : y;
                bottom = bottom > y ? bottom : y;
            }
        }
    }
    return bottom >= top ? bottom - top + 1 : 0;
}

static int32_t M_InkWidth(const IMAGE *const image)
{
    int32_t left = image->width;
    int32_t right = -1;
    for (int32_t y = 0; y < image->height; y++) {
        for (int32_t x = 0; x < image->width; x++) {
            if (image->pixels[((size_t)y * image->width + x) * 4 + 3] != 0) {
                left = left < x ? left : x;
                right = right > x ? right : x;
            }
        }
    }
    return right >= left ? right - left + 1 : 0;
}

// Returns how much wider the ANM text draws "iiiiii" than "i" in font,
// which is five advances whatever the outline adds.
static int32_t M_AnmSpan(const ANM_TEXT_FONT font)
{
    const ANM_SPRITE sprite = M_Sprite();
    ANM_VM vm = { .sprite_data = &sprite };
    CHECK(Result_Ignore(
        Anm_RenderText(&vm, ANM_TEXT_LEFT, 0, 0xffffff, 0, font, 0, "i")));
    const int32_t one = M_InkWidth(M_Image());
    CHECK(Result_Ignore(
        Anm_RenderText(&vm, ANM_TEXT_LEFT, 0, 0xffffff, 0, font, 0, "iiiiii")));
    return M_InkWidth(M_Image()) - one;
}

TEST(text_updates_only_the_sprite_rectangle_and_makes_it_visible)
{
    M_Setup();
    const ANM_SPRITE sprite = M_Sprite();
    ANM_VM vm = { .sprite_data = &sprite };
    CHECK(Result_Ignore(M_Render(&vm, ANM_TEXT_LEFT, "東方 A")));
    CHECK(vm.visible);
    const IMAGE *const image = M_Image();
    CHECK(M_FirstColumn(image) >= 0);
    for (int32_t y = 0; y < image->height; y++) {
        for (int32_t x = 0; x < image->width; x++) {
            if (y < 16 || y >= 33 || x >= 128) {
                CHECK_EQ_INT(
                    image->pixels[((size_t)y * image->width + x) * 4 + 3], 0);
            }
        }
    }
    M_Teardown();
}

TEST(byte_alignment_uses_cp932_counts_and_width_alignment_measures_glyphs)
{
    M_Setup();
    const ANM_SPRITE sprite = M_Sprite();
    ANM_VM vm = { .sprite_data = &sprite };
    CHECK(Result_Ignore(M_Render(&vm, ANM_TEXT_LEFT, "■A■")));
    const int32_t left = M_FirstColumn(M_Image());
    CHECK(Result_Ignore(M_Render(&vm, ANM_TEXT_RIGHT, "■A■")));
    const int32_t right = M_FirstColumn(M_Image());
    CHECK(right - left >= 78 && right - left <= 84);
    CHECK(Result_Ignore(M_Render(&vm, ANM_TEXT_CENTER, "■A■")));
    const int32_t center = M_FirstColumn(M_Image());
    CHECK(center - left >= 38 && center - left <= 43);
    CHECK(Result_Ignore(M_Render(&vm, ANM_TEXT_RIGHT, "ééé")));
    const int32_t bytes = M_FirstColumn(M_Image());
    CHECK(Result_Ignore(M_Render(&vm, ANM_TEXT_RIGHT_BY_WIDTH, "ééé")));
    CHECK(M_FirstColumn(M_Image()) > bytes);
    M_Teardown();
}

TEST(width_alignment_leaves_four_pixels_after_the_text)
{
    M_Setup();
    const ANM_SPRITE sprite = M_Sprite();
    ANM_VM vm = { .sprite_data = &sprite };
    CHECK(Result_Ignore(M_Render(&vm, ANM_TEXT_RIGHT_BY_WIDTH, "ABC")));
    const IMAGE *const image = M_Image();
    const int32_t right = M_FirstColumn(image) + M_InkWidth(image) - 1;
    // Aligned flush, IPAGothic's "ABC" would end at column 120.
    CHECK_EQ_INT(right, 116);
    M_Teardown();
}

TEST(left_offsets_and_small_font_resources_change_the_pixels)
{
    M_Setup();
    const ANM_SPRITE sprite = M_Sprite();
    ANM_VM vm = { .sprite_data = &sprite };
    CHECK(Result_Ignore(M_Render(&vm, ANM_TEXT_LEFT, "■")));
    const int32_t large = M_InkHeight(M_Image());
    const int32_t first = M_FirstColumn(M_Image());
    CHECK(Result_Ignore(Anm_RenderText(
        &vm, ANM_TEXT_LEFT, 12, 0xffffff, 0, ANM_TEXT_GOTHIC, 0, "■")));
    CHECK(M_FirstColumn(M_Image()) > first + 8);
    CHECK(Result_Ignore(Anm_RenderText(
        &vm, ANM_TEXT_LEFT, 0, 0xffffff, 0, ANM_TEXT_SMALL_GOTHIC, 0, "■")));
    CHECK(M_InkHeight(M_Image()) < large);
    for (int32_t font = ANM_TEXT_GOTHIC; font <= ANM_TEXT_SMALL_MINCHO;
         font++) {
        CHECK(Result_Ignore(Anm_RenderText(
            &vm, ANM_TEXT_LEFT, 0, 0xffffff, 0, font, 0, "東方 A")));
        CHECK(M_InkHeight(M_Image()) > 0);
    }
    M_Teardown();
}

// Returns the ink height of a square in the small Gothic font.
static int32_t M_SmallHeight(void)
{
    const ANM_SPRITE sprite = M_Sprite();
    ANM_VM vm = { .sprite_data = &sprite };
    CHECK(Result_Ignore(Anm_RenderText(
        &vm, ANM_TEXT_LEFT, 0, 0xffffff, 0, ANM_TEXT_SMALL_GOTHIC, 0, "■")));
    return M_InkHeight(M_Image());
}

TEST(latin_small_fonts_draw_larger)
{
    M_Setup();
    const int32_t bold = M_SmallHeight();
    Anm_ShutdownText();
    TestEngineFile_Load(
        EngineConfig_Load, "{text_layout: {latin_small_fonts: true}}");
    CHECK(Result_Ignore(Anm_InitText("IPAGothic")));
    const int32_t latin = M_SmallHeight();
    EngineConfig_Free();
    M_Teardown();
    CHECK(latin > bold);
}

TEST(a_family_replaces_the_mincho_faces_too)
{
    M_Setup();
    const int32_t mono_span = M_AnmSpan(ANM_TEXT_MINCHO);
    Anm_ShutdownText();
    CHECK(Result_Ignore(Anm_InitText("IPAPGothic")));
    const int32_t span = M_AnmSpan(ANM_TEXT_MINCHO);
    CHECK(span > 0);
    CHECK(span < mono_span);
    M_Teardown();
}

TEST(plain_text_ignores_outlines_and_spacing)
{
    M_Setup();
    const ANM_SPRITE sprite = M_Sprite();
    ANM_VM vm = { .sprite_data = &sprite, .plain_text = true };
    CHECK(Result_Ignore(Anm_RenderText(
        &vm, ANM_TEXT_LEFT, 0, 0x2040c0, 0, ANM_TEXT_GOTHIC, 0, "東方 A")));
    IMAGE plain = M_Copy();
    CHECK(Result_Ignore(Anm_RenderText(
        &vm, ANM_TEXT_LEFT, 0, 0x2040c0, 0xffffff, ANM_TEXT_GOTHIC, 9,
        "東方 A")));
    CHECK(M_Same(&plain, M_Image()));
    vm.plain_text = false;
    CHECK(Result_Ignore(Anm_RenderText(
        &vm, ANM_TEXT_LEFT, 0, 0x2040c0, 0xffffff, ANM_TEXT_GOTHIC, 0,
        "東方 A")));
    CHECK(!M_Same(&plain, M_Image()));
    Image_Free(&plain);
    M_Teardown();
}

TEST(spacing_groups_two_halfwidth_bytes_and_keeps_odd_trailing_ascii)
{
    M_Setup();
    const ANM_SPRITE sprite = M_Sprite();
    ANM_VM vm = { .sprite_data = &sprite };
    CHECK(Result_Ignore(M_Render(&vm, ANM_TEXT_LEFT, "A")));
    IMAGE single = M_Copy();
    CHECK(Result_Ignore(Anm_RenderText(
        &vm, ANM_TEXT_LEFT, 0, 0xffffff, 0, ANM_TEXT_GOTHIC, 8, "A")));
    CHECK(M_Same(&single, M_Image()));
    CHECK(Result_Ignore(Anm_RenderText(
        &vm, ANM_TEXT_LEFT, 0, 0xffffff, 0, ANM_TEXT_GOTHIC, 1, "ABCD")));
    IMAGE paired = M_Copy();
    CHECK(Result_Ignore(Anm_RenderText(
        &vm, ANM_TEXT_LEFT, 0, 0xffffff, 0, ANM_TEXT_GOTHIC, 8, "ABCD")));
    CHECK(!M_Same(&paired, M_Image()));
    CHECK(Result_Ignore(Anm_RenderText(
        &vm, ANM_TEXT_LEFT, 0, 0xffffff, 0, ANM_TEXT_SMALL_GOTHIC, 8, "Aあ")));
    CHECK(Result_Ignore(Anm_RenderText(
        &vm, ANM_TEXT_LEFT, 0, 0xffffff, 0, ANM_TEXT_SMALL_GOTHIC, 8, "é🙂")));
    Image_Free(&single);
    Image_Free(&paired);
    M_Teardown();
}

TEST(height_edges_and_empty_text_keep_the_visibility_contract)
{
    M_Setup();
    const ANM_SPRITE sprite = M_Sprite();
    ANM_VM vm = { .sprite_data = &sprite, .font_height = 8 };
    CHECK(Result_Ignore(M_Render(&vm, ANM_TEXT_LEFT, "東方")));
    CHECK(vm.visible);
    CHECK_EQ_INT(M_InkHeight(M_Image()), 0);
    vm.font_height = 0;
    CHECK(Result_Ignore(M_Render(&vm, ANM_TEXT_LEFT, "東方")));
    IMAGE normal = M_Copy();
    vm.font_height = 17;
    CHECK(Result_Ignore(M_Render(&vm, ANM_TEXT_LEFT, "東方")));
    CHECK(M_Same(&normal, M_Image()));
    vm.font_height = 255;
    CHECK(Result_Ignore(M_Render(&vm, ANM_TEXT_LEFT, "東方")));
    CHECK(M_InkHeight(M_Image()) > 0);
    CHECK(Result_Ignore(M_Render(&vm, ANM_TEXT_LEFT, nullptr)));
    CHECK_EQ_INT(M_InkHeight(M_Image()), 0);
    Image_Free(&normal);
    M_Teardown();
}

TEST(raw_and_formatted_percent_signs_take_separate_paths)
{
    M_Setup();
    const ANM_SPRITE sprite = M_Sprite();
    ANM_VM vm = { .sprite_data = &sprite };
    CHECK(Result_Ignore(M_Render(&vm, ANM_TEXT_LEFT, "50%")));
    IMAGE raw = M_Copy();
    CHECK(Result_Ignore(Anm_RenderTextFmt(
        &vm, ANM_TEXT_LEFT, 0, 0xffffff, 0, ANM_TEXT_GOTHIC, 0, "%d%%", 50)));
    CHECK(M_Same(&raw, M_Image()));
    CHECK(Result_Ignore(Anm_RenderTextFmt(
        &vm, ANM_TEXT_LEFT, 0, 0xffffff, 0, ANM_TEXT_GOTHIC, 0, "50%%")));
    CHECK(M_Same(&raw, M_Image()));
    Image_Free(&raw);
    M_Teardown();
}

TEST(invalid_vms_rectangles_and_placements_return_errors)
{
    M_Setup();
    ANM_SPRITE sprite = M_Sprite();
    ANM_VM vm = { .sprite_data = &sprite };
    CHECK(!Result_Ignore(M_Render(nullptr, ANM_TEXT_LEFT, "A")));
    CHECK(!Result_Ignore(M_Render(&(ANM_VM) {}, ANM_TEXT_LEFT, "A")));
    sprite.texture = -1;
    CHECK(!Result_Ignore(M_Render(&vm, ANM_TEXT_LEFT, "A")));
    sprite = M_Sprite();
    sprite.x0 = 1.0e30f;
    CHECK(!Result_Ignore(M_Render(&vm, ANM_TEXT_LEFT, "A")));
    sprite = M_Sprite();
    sprite.y0 = 1.0e30f;
    CHECK(!Result_Ignore(M_Render(&vm, ANM_TEXT_LEFT, "A")));
    sprite = M_Sprite();
    sprite.x0 = 200;
    CHECK(!Result_Ignore(M_Render(&vm, ANM_TEXT_LEFT, "A")));
    sprite = M_Sprite();
    sprite.x1 = NAN;
    CHECK(!Result_Ignore(M_Render(&vm, ANM_TEXT_LEFT, "A")));
    sprite = M_Sprite();
    sprite.x1 = 257;
    CHECK(!Result_Ignore(M_Render(&vm, ANM_TEXT_LEFT, "A")));
    sprite = M_Sprite();
    sprite.x1 = 0;
    CHECK(!Result_Ignore(M_Render(&vm, ANM_TEXT_LEFT, "A")));
    sprite = M_Sprite();
    CHECK(!Result_Ignore(Anm_RenderText(
        &vm, ANM_TEXT_LEFT, INT32_MAX, 0xffffff, 0, ANM_TEXT_GOTHIC, 0, "A")));
    CHECK(!Result_Ignore(
        Anm_RenderText(&vm, ANM_TEXT_LEFT, 0, 0xffffff, 0, 4, 0, "A")));
    CHECK(!Result_Ignore(
        Anm_RenderText(&vm, 4, 0, 0xffffff, 0, ANM_TEXT_GOTHIC, 0, "A")));
    M_Teardown();
}

TEST(texture_edges_are_truncated_before_rectangle_validation)
{
    M_Setup();
    ANM_SPRITE sprite = M_Sprite();
    sprite.y0 = 0;
    sprite.y1 = 17;
    ANM_VM vm = { .sprite_data = &sprite };
    CHECK(Result_Ignore(M_Render(&vm, ANM_TEXT_LEFT, "東方")));
    IMAGE reference = M_Copy();
    sprite.x0 = -0.5f;
    sprite.y0 = -0.5f;
    sprite.x1 = 128.75f;
    sprite.y1 = 17.75f;
    CHECK(Result_Ignore(M_Render(&vm, ANM_TEXT_LEFT, "東方")));
    CHECK(M_Same(&reference, M_Image()));
    Image_Free(&reference);
    M_Teardown();
}

TEST(text_updates_real_target_textures_in_command_order)
{
    M_Setup();
    Anm_FreeTexture(M_TEXTURE);
    Settings_Reset();
    ANM_BUILDER *const builder = Mem_Alloc(sizeof(*builder));
    AnmBuilder_Init(builder);
    AnmBuilder_Add(builder, 640, 480, "@R");
    size_t size;
    uint8_t *const bytes = AnmBuilder_Build(builder, &size);
    READER reader;
    Reader_OpenBuffer(&reader, bytes, size, "target fixture");
    CHECK(Result_Ignore(Anm_ReadTexture(&reader, M_TEXTURE)));
    Reader_Close(&reader);
    CHECK(GfxTexture_IsTarget(Anm_GetTexture(M_TEXTURE)));
    const ANM_SPRITE sprite = M_Sprite();
    ANM_VM vm = { .sprite_data = &sprite };
    Gfx_BeginTick((GFX_COLOR) {});
    CHECK(Result_Ignore(M_Render(&vm, ANM_TEXT_LEFT, "東方 A")));
    Gfx_EndTick();
    const IMAGE *const image = M_Image();
    int32_t colored = 0;
    for (int32_t y = 16; y < 33; y++) {
        for (int32_t x = 0; x < 128; x++) {
            const uint8_t *const pixel =
                &image->pixels[((size_t)y * image->width + x) * 4];
            colored += pixel[0] != 0 || pixel[1] != 0 || pixel[2] != 0;
        }
    }
    CHECK(colored > 0);
    Mem_Free(bytes);
    Mem_Free(builder);
    M_Teardown();
}

TEST(headless_fonts_skip_pixels_but_still_validate_storage)
{
    FontRegistry_Reset(false);
    GfxRecorder_Start();
    CHECK(Result_Ignore(Anm_InitText(nullptr)));
    CHECK(Result_Ignore(
        Anm_CreateTexture(M_TEXTURE, 256, 64, ANM_TEXTURE_RGBA8)));
    ANM_SPRITE sprite = M_Sprite();
    ANM_VM vm = { .sprite_data = &sprite };
    CHECK(Result_Ignore(M_Render(&vm, ANM_TEXT_LEFT, "東方")));
    CHECK(vm.visible);
    CHECK_EQ_INT(M_InkHeight(M_Image()), 0);
    sprite.texture = M_TEXTURE + 1;
    CHECK(!Result_Ignore(M_Render(&vm, ANM_TEXT_LEFT, "東方")));
    M_Teardown();
}

TEST(text_reset_consumes_only_gameplay_rng_and_font_io_consumes_none)
{
    Random_Seed(0x1234);
    Random_SeedEffects(0xabcd);
    M_Setup();
    CHECK_EQ_INT(g_Random->generated, 0);
    Anm_ResetText();
    CHECK_EQ_INT(g_Random->generated, 256);
    RANDOM_STATE expected;
    RandomState_Seed(&expected, 0x1234);
    for (int32_t i = 0; i < 256; i++) {
        RandomState_U16(&expected);
    }
    CHECK_EQ_INT(g_Random->seed, expected.seed);
    CHECK_EQ_INT(g_EffectRandom->generated, 0);
    CHECK_EQ_INT(g_EffectRandom->seed, 0xabcd);
    CHECK(Result_Ignore(Anm_InitText(nullptr)));
    CHECK_EQ_INT(g_Random->generated, 256);
    M_Teardown();
    CHECK_EQ_INT(g_Random->generated, 256);
    Anm_ShutdownText();
}

TEST(text_in_a_16_bit_texture_keeps_four_bits_a_channel)
{
    TestFonts_UseBuiltin();
    GfxRecorder_Start();
    CHECK(Result_Ignore(Anm_InitText("IPAGothic")));
    CHECK(Result_Ignore(
        Anm_CreateTexture(M_TEXTURE, 256, 64, ANM_TEXTURE_A4R4G4B4)));
    const ANM_SPRITE sprite = M_Sprite();
    ANM_VM vm = { .sprite_data = &sprite };
    CHECK(Result_Ignore(M_Render(&vm, ANM_TEXT_LEFT, "東方 A")));
    const IMAGE *const image = M_Image();
    int32_t ink = 0;
    for (size_t i = 0; i < (size_t)image->width * image->height * 4; i++) {
        CHECK_EQ_INT(image->pixels[i] % 17, 0);
        ink += i % 4 == 3 && image->pixels[i] != 0;
    }
    CHECK(ink > 0);
    M_Teardown();
}

TEST(text_blends_its_doubled_drawing_at_glyph_edges)
{
    M_Setup();
    const ANM_SPRITE sprite = M_Sprite();
    ANM_VM vm = { .sprite_data = &sprite };
    CHECK(Result_Ignore(M_Render(&vm, ANM_TEXT_LEFT, "東方 A")));
    const IMAGE *const image = M_Image();
    int32_t solid = 0;
    int32_t blended = 0;
    for (int32_t y = 16; y < 33; y++) {
        for (int32_t x = 0; x < 128; x++) {
            const uint8_t alpha =
                image->pixels[((size_t)y * image->width + x) * 4 + 3];
            solid += alpha == 255;
            blended += alpha != 0 && alpha != 255;
        }
    }
    CHECK(solid > 0);
    CHECK(blended > 0);
    M_Teardown();
}

// Returns the last column that holds ink, or -1.
static int32_t M_LastColumn(const IMAGE *const image)
{
    for (int32_t x = image->width - 1; x >= 0; x--) {
        for (int32_t y = 0; y < image->height; y++) {
            if (image->pixels[((size_t)y * image->width + x) * 4 + 3] > 32) {
                return x;
            }
        }
    }
    return -1;
}

// Returns twice the column at the middle of the sprite's ink.
static int32_t M_InkMiddle2(void)
{
    return M_FirstColumn(M_Image()) + M_LastColumn(M_Image());
}

TEST(ruby_centres_over_its_base)
{
    M_Setup();
    const ANM_SPRITE sprite = M_Sprite();
    ANM_VM vm = { .sprite_data = &sprite };
    CHECK(Result_Ignore(M_Render(&vm, ANM_TEXT_LEFT, "nnnn")));
    const int32_t base = M_InkMiddle2();
    CHECK(Result_Ignore(Anm_RenderRuby(&vm, 0xffffff, "", "nnnn", "ii")));
    // Shrinking to sprite pixels moves each ink edge by up to a pixel,
    // so the doubled middles can be 2 apart.
    CHECK(abs(M_InkMiddle2() - base) <= 2);
    CHECK(vm.visible);
    M_Teardown();
}

TEST(ruby_moves_right_by_the_width_of_the_text_before_it)
{
    M_Setup();
    const ANM_SPRITE sprite = M_Sprite();
    ANM_VM vm = { .sprite_data = &sprite };
    CHECK(Result_Ignore(M_Render(&vm, ANM_TEXT_LEFT, "nnnn")));
    const int32_t base_end = M_LastColumn(M_Image());
    CHECK(Result_Ignore(M_Render(&vm, ANM_TEXT_LEFT, "nnnnnn")));
    const int32_t before = M_LastColumn(M_Image()) - base_end;
    CHECK(Result_Ignore(Anm_RenderRuby(&vm, 0xffffff, "", "nnnn", "ii")));
    const int32_t alone = M_FirstColumn(M_Image());
    CHECK(Result_Ignore(Anm_RenderRuby(&vm, 0xffffff, "nn", "nnnn", "ii")));
    // Both shifts are the width of "nn", each rounded to a sprite
    // pixel.
    CHECK(abs(M_FirstColumn(M_Image()) - alone - before) <= 1);
    M_Teardown();
}
