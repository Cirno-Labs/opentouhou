#include "tests/test.h"
#include "tests/test_allocator.h"
#include "tests/test_image_edit.h"
#include "th03/assets/loaders/sprite_assets.h"

#include "core/text/translation.h"
#include "pc98/translator/image.h"

#include <string.h>

TEST(cdg_decodes_bottom_up_planes_and_zero_count_means_one_image)
{
    uint8_t bytes[56] = { 8, 0, 32, 0, 2, 0 };
    bytes[20] = 0x80;
    bytes[28] = 0x80;
    bytes[44] = 0x80;
    TEST_ALLOCATOR allocator;
    TestAllocator_Init(&allocator);
    READER reader;
    Reader_OpenBuffer(&reader, bytes, sizeof(bytes), nullptr);
    SPRITE_BANK bank;
    CHECK(Result_Ignore(
        SpriteAssets_LoadCdg(&reader, &allocator.allocator, &bank)));
    CHECK_EQ_INT(bank.count, 1);
    CHECK_EQ_INT(bank.width, 32);
    CHECK_EQ_INT(bank.height, 2);
    Reader_Close(&reader);
    SPRITE_PIXEL pixel;
    CHECK(Result_Ignore(SpriteAssets_GetPixel(&bank, 0, 0, 0, &pixel)));
    CHECK(pixel.clear && pixel.active);
    CHECK_EQ_INT(pixel.color, 5);
    CHECK(Result_Ignore(SpriteAssets_GetPixel(&bank, 0, 0, 1, &pixel)));
    CHECK_EQ_INT(pixel.color, 0);
    CHECK(!pixel.clear && pixel.active);
    CHECK(!Result_Ignore(SpriteAssets_GetPixel(&bank, 1, 0, 0, &pixel)));
    CHECK(!Result_Ignore(SpriteAssets_GetPixel(&bank, 0, -1, 0, &pixel)));
    SpriteAssets_Free(&bank, &allocator.allocator);
    SpriteAssets_Free(&bank, &allocator.allocator);
    CHECK_EQ_INT(allocator.live_blocks, 0);
    CHECK_EQ_INT(allocator.size_errors, 0);
}

TEST(cdg_paste_clears_magenta_pixels_and_sets_the_nearest_color)
{
    uint8_t bytes[56] = { 8, 0, 32, 0, 2, 0 };
    bytes[20] = 0x80;
    bytes[28] = 0x80;
    bytes[44] = 0x80;
    READER reader;
    Reader_OpenBuffer(&reader, bytes, sizeof(bytes), nullptr);
    SPRITE_BANK bank;
    CHECK(
        Result_Ignore(SpriteAssets_LoadCdg(&reader, &g_HeapAllocator, &bank)));
    Reader_Close(&reader);
    uint8_t rgba[32 * 2 * 4] = {};
    const uint8_t first[] = {
        255, 0,  255, 255, // magenta
        250, 10, 0,   255, // nearest to red
    };
    memcpy(rgba, first, sizeof(first));
    const IMAGE image = { .width = 32, .height = 2, .pixels = rgba };
    VFS *const files = TestImageEdit_Begin("cdg_paste", "A.CDG", &image);
    TranslatorImage_Use(files, TRANSLATION_PATH);
    GFX_COLOR palette[16] = {};
    palette[6] = (GFX_COLOR) { 255, 0, 0, 255 };
    SpriteAssets_PasteCdg("A.CDG", &bank, palette);
    SPRITE_PIXEL pixel;
    CHECK(Result_Ignore(SpriteAssets_GetPixel(&bank, 0, 0, 0, &pixel)));
    CHECK(!pixel.clear && pixel.active);
    CHECK_EQ_INT(pixel.color, 0);
    CHECK(Result_Ignore(SpriteAssets_GetPixel(&bank, 0, 1, 0, &pixel)));
    CHECK(pixel.clear && pixel.active);
    CHECK_EQ_INT(pixel.color, 6);
    SpriteAssets_Free(&bank, &g_HeapAllocator);
    TranslatorImage_Use(nullptr, nullptr);
    TestImageEdit_End(files);
}

TEST(mrs_retains_group_visibility_even_when_a_pixel_has_no_mask_bit)
{
    uint8_t bytes[33120] = {};
    const size_t row = 183 * 36;
    bytes[row] = 0x80;
    bytes[6624 + row + 1] = 0x80;
    bytes[6624 + row + 4] = 0x80;
    READER reader;
    Reader_OpenBuffer(&reader, bytes, sizeof(bytes), nullptr);
    SPRITE_BANK bank;
    CHECK(
        Result_Ignore(SpriteAssets_LoadMrs(&reader, &g_HeapAllocator, &bank)));
    Reader_Close(&reader);
    SPRITE_PIXEL pixel;
    CHECK(Result_Ignore(SpriteAssets_GetPixel(&bank, 0, 8, 0, &pixel)));
    CHECK(pixel.active);
    CHECK(!pixel.clear);
    CHECK_EQ_INT(pixel.color, 1);
    CHECK(Result_Ignore(SpriteAssets_GetPixel(&bank, 0, 32, 0, &pixel)));
    CHECK(!pixel.active);
    CHECK_EQ_INT(pixel.color, 1);
    SpriteAssets_Free(&bank, &g_HeapAllocator);
}

TEST(bad_headers_and_truncated_planes_allocate_nothing)
{
    for (size_t kind = 0; kind < 4; kind++) {
        uint8_t bytes[56] = { 8, 0, 32, 0, 2, 0 };
        size_t size = sizeof(bytes);
        if (kind == 0) {
            size--;
        } else if (kind == 1) {
            bytes[2] = 31;
        } else if (kind == 2) {
            bytes[11] = 1;
        } else {
            bytes[10] = 2;
        }
        TEST_ALLOCATOR allocator;
        TestAllocator_Init(&allocator);
        allocator.allocations_left = 0;
        READER reader;
        Reader_OpenBuffer(&reader, bytes, size, nullptr);
        SPRITE_BANK bank;
        CHECK(!Result_Ignore(
            SpriteAssets_LoadCdg(&reader, &allocator.allocator, &bank)));
        CHECK(bank.pixels == nullptr);
        CHECK_EQ_INT(allocator.live_blocks, 0);
        Reader_Close(&reader);
    }
    READER reader;
    Reader_OpenBuffer(&reader, nullptr, 0, nullptr);
    SPRITE_BANK bank;
    CHECK(
        !Result_Ignore(SpriteAssets_LoadMrs(&reader, &g_HeapAllocator, &bank)));
    CHECK(bank.pixels == nullptr);
}
