#include "tests/test.h"
#include "tests/thcrap/anm_builder.h"
#include "thcrap/anm_image.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/image.h"

#include <string.h>

#define M_BGRA8 1
#define M_A1R5G5B5 2
#define M_R5G6B5 3
#define M_A4R4G4B4 5
#define M_MAX_IMAGES 4

static const ANM_BUILDER_SPRITE m_Halves[] = {
    { 0.0f, 0.0f, 2.0f, 1.0f },
    { 2.0f, 0.0f, 2.0f, 1.0f },
};

typedef struct {
    THCRAP_ANM_IMAGE images[M_MAX_IMAGES];
    int32_t count;
} M_IMAGES;

static RESULT M_Collect(void *const user, const THCRAP_ANM_IMAGE *const image)
{
    M_IMAGES *const images = user;
    CHECK(images->count < M_MAX_IMAGES);
    images->images[images->count++] = *image;
    return OK;
}

// Lays the layer of width x height pixels, given as RGBA bytes, over the
// image of entry, and checks that the image's pixels then are expected.
static void M_CheckLaid(
    const ANM_BUILDER_ENTRY *const entry, const int32_t width,
    const int32_t height, const uint8_t *const rgba,
    const uint8_t *const expected)
{
    size_t size = 0;
    uint8_t *const anm = AnmBuilder_Build(entry, 1, &size);
    M_IMAGES images = {};
    CHECK(Result_Log(
        ThcrapAnmImage_Visit(anm, size, M_Collect, &images), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(images.count, 1);
    IMAGE layer = Image_Create(width, height, &g_HeapAllocator);
    memcpy(layer.pixels, rgba, (size_t)width * (size_t)height * 4);
    CHECK(Result_Log(
        ThcrapAnmImage_Lay(&images.images[0], &layer), LOG_LEVEL_ERROR));
    Image_Free(&layer);
    const uint8_t *const pixels = anm + AnmBuilder_GetPixelsOffset(entry);
    for (size_t i = 0; i < entry->pixels_size; i++) {
        CHECK_EQ_INT(pixels[i], expected[i]);
    }
    Mem_Free(anm);
}

TEST(a_sprite_takes_the_layer_whole_unless_the_layer_is_clear_there)
{
    static const uint8_t pixels[] = {
        10, 20, 30, 128, 10, 20, 30, 128, 10, 20, 30, 128, 10, 20, 30, 128,
    };
    const ANM_BUILDER_ENTRY entry = {
        m_Halves, 2, "a.png", M_BGRA8, 4, 1, pixels, sizeof(pixels),
    };
    // Clear over the first sprite; clear, then opaque, over the second.
    static const uint8_t layer[] = {
        1, 2, 3, 0, 4, 5, 6, 0, 7, 8, 9, 0, 40, 50, 60, 255,
    };
    static const uint8_t expected[] = {
        10, 20, 30, 128, 10, 20, 30, 128, 9, 8, 7, 0, 60, 50, 40, 255,
    };
    M_CheckLaid(&entry, 4, 1, layer, expected);
}

TEST(an_opaque_sprite_takes_the_layer_blended)
{
    static const uint8_t pixels[] = { 0, 100, 200, 255, 0, 100, 200, 255 };
    const ANM_BUILDER_ENTRY entry = {
        nullptr, 0, "a.png", M_BGRA8, 2, 1, pixels, sizeof(pixels),
    };
    static const uint8_t layer[] = { 255, 0, 0, 128, 9, 9, 9, 0 };
    // thcrap divides by 256, so a pixel under a clear one darkens.
    static const uint8_t expected[] = { 0, 49, 226, 255, 0, 99, 199, 255 };
    M_CheckLaid(&entry, 2, 1, layer, expected);
}

TEST(an_a4r4g4b4_image_takes_the_high_bits_of_the_layer)
{
    static const uint8_t pixels[] = { 0x00, 0x00, 0x00, 0x00 };
    const ANM_BUILDER_ENTRY entry = {
        nullptr, 0, "a.png", M_A4R4G4B4, 2, 1, pixels, sizeof(pixels),
    };
    static const uint8_t layer[] = {
        0xff, 0x7f, 0x10, 0x8f, 0x12, 0x34, 0x56, 0x00,
    };
    static const uint8_t expected[] = { 0x71, 0x8f, 0x35, 0x01 };
    M_CheckLaid(&entry, 2, 1, layer, expected);
}

TEST(an_opaque_a4r4g4b4_sprite_blends_in_four_bits)
{
    static const uint8_t pixels[] = { 0x8c, 0xf4, 0x00, 0xf0 };
    const ANM_BUILDER_ENTRY entry = {
        nullptr, 0, "a.png", M_A4R4G4B4, 2, 1, pixels, sizeof(pixels),
    };
    static const uint8_t layer[] = { 0xff, 0x7f, 0x10, 0x8f, 0, 0, 0, 0 };
    static const uint8_t expected[] = { 0x75, 0xf9, 0x00, 0xf0 };
    M_CheckLaid(&entry, 2, 1, layer, expected);
}

TEST(an_r5g6b5_image_takes_even_a_clear_layer)
{
    static const uint8_t pixels[] = { 0xff, 0xff, 0xff, 0xff };
    const ANM_BUILDER_ENTRY entry = {
        nullptr, 0, "a.png", M_R5G6B5, 2, 1, pixels, sizeof(pixels),
    };
    static const uint8_t layer[] = { 8, 4, 8, 0, 255, 0, 0, 255 };
    static const uint8_t expected[] = { 0x21, 0x08, 0x00, 0xf8 };
    M_CheckLaid(&entry, 2, 1, layer, expected);
}

TEST(an_image_in_another_format_stays_as_it_is)
{
    static const uint8_t pixels[] = { 0x34, 0x12 };
    const ANM_BUILDER_ENTRY entry = {
        nullptr, 0, "a.png", M_A1R5G5B5, 1, 1, pixels, sizeof(pixels),
    };
    static const uint8_t layer[] = { 255, 255, 255, 255 };
    M_CheckLaid(&entry, 1, 1, layer, pixels);
}

TEST(an_entry_of_one_sprite_is_one_sprite_of_the_whole_image)
{
    static const uint8_t pixels[] = { 9, 9, 9, 9, 9, 9, 9, 9 };
    static const ANM_BUILDER_SPRITE sprite = { 0.0f, 0.0f, 1.0f, 1.0f };
    const ANM_BUILDER_ENTRY entry = {
        &sprite, 1, "a.png", M_BGRA8, 2, 1, pixels, sizeof(pixels),
    };
    static const uint8_t layer[] = { 1, 2, 3, 0, 4, 5, 6, 255 };
    static const uint8_t expected[] = { 3, 2, 1, 0, 6, 5, 4, 255 };
    M_CheckLaid(&entry, 2, 1, layer, expected);
}

TEST(a_sprite_past_an_edge_goes_on_from_the_opposite_edge)
{
    static const uint8_t pixels[] = {
        9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9,
    };
    static const ANM_BUILDER_SPRITE sprites[] = {
        { 3.0f, 0.0f, 2.0f, 1.0f },
        { 1.0f, 0.0f, 1.0f, 1.0f },
    };
    const ANM_BUILDER_ENTRY entry = {
        sprites, 2, "a.png", M_BGRA8, 4, 1, pixels, sizeof(pixels),
    };
    // The first sprite is the last pixel and the first: the layer is
    // clear in the one part and not in the other, and each part is laid
    // on its own. No sprite holds the third pixel.
    static const uint8_t layer[] = {
        1, 1, 1, 255, 5, 5, 5, 0, 2, 2, 2, 255, 7, 7, 7, 0,
    };
    static const uint8_t expected[] = {
        1, 1, 1, 255, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9,
    };
    M_CheckLaid(&entry, 4, 1, layer, expected);
}

TEST(the_part_of_a_sprite_outside_the_layer_keeps_its_pixels)
{
    static const uint8_t pixels[] = {
        0, 0, 0, 255, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9,
    };
    const ANM_BUILDER_ENTRY entry = {
        nullptr, 0, "a.png", M_BGRA8, 2, 2, pixels, sizeof(pixels),
    };
    // Only the pixel under the layer tells whether the sprite is opaque.
    static const uint8_t layer[] = { 255, 255, 255, 255 };
    static const uint8_t expected[] = {
        254, 254, 254, 255, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9,
    };
    M_CheckLaid(&entry, 1, 1, layer, expected);
}

TEST(every_embedded_image_is_visited_in_the_order_of_the_entries)
{
    static const uint8_t pixels[] = { 1, 2, 3, 4 };
    const ANM_BUILDER_ENTRY entries[] = {
        { m_Halves, 2, "a.png", M_BGRA8, 1, 1, pixels, sizeof(pixels) },
        { nullptr, 0, "none.png", M_BGRA8, 1, 1, nullptr, 0 },
        { nullptr, 0, "b.png", M_A4R4G4B4, 2, 1, pixels, sizeof(pixels) },
    };
    size_t size = 0;
    uint8_t *const anm = AnmBuilder_Build(entries, ARRAY_SIZE(entries), &size);
    M_IMAGES images = {};
    CHECK(Result_Log(
        ThcrapAnmImage_Visit(anm, size, M_Collect, &images), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(images.count, 2);
    CHECK_EQ_STR(images.images[0].name, "a.png");
    CHECK_EQ_INT(images.images[0].format, M_BGRA8);
    CHECK_EQ_INT(images.images[0].width, 1);
    CHECK_EQ_INT(images.images[0].height, 1);
    CHECK(images.images[0].entry == anm);
    CHECK(
        images.images[0].pixels
        == anm + AnmBuilder_GetPixelsOffset(&entries[0]));
    CHECK_EQ_STR(images.images[1].name, "b.png");
    CHECK_EQ_INT(images.images[1].format, M_A4R4G4B4);
    CHECK_EQ_INT(images.images[1].width, 2);
    CHECK(memcmp(images.images[1].pixels, pixels, sizeof(pixels)) == 0);
    Mem_Free(anm);
}

TEST(a_file_cut_short_fails)
{
    static const uint8_t pixels[] = { 1, 2, 3, 4 };
    const ANM_BUILDER_ENTRY entry = {
        nullptr, 0, "a.png", M_BGRA8, 1, 1, pixels, sizeof(pixels),
    };
    size_t size = 0;
    uint8_t *const anm = AnmBuilder_Build(&entry, 1, &size);
    M_IMAGES images = {};
    CHECK(!Result_Ignore(
        ThcrapAnmImage_Visit(anm, size - 1, M_Collect, &images)));
    CHECK(!Result_Ignore(ThcrapAnmImage_Visit(anm, 4, M_Collect, &images)));
    CHECK_EQ_INT(images.count, 0);
    Mem_Free(anm);
}

TEST(a_sprite_outside_the_file_fails)
{
    static const uint8_t pixels[] = { 1, 2, 3, 4, 5, 6, 7, 8 };
    const ANM_BUILDER_ENTRY entry = {
        m_Halves, 2, "a.png", M_BGRA8, 2, 1, pixels, sizeof(pixels),
    };
    size_t size = 0;
    uint8_t *const anm = AnmBuilder_Build(&entry, 1, &size);
    const uint32_t outside = (uint32_t)size;
    memcpy(anm + ANM_BUILDER_HEADER_SIZE + 4, &outside, sizeof(outside));
    M_IMAGES images = {};
    CHECK(Result_Log(
        ThcrapAnmImage_Visit(anm, size, M_Collect, &images), LOG_LEVEL_ERROR));
    IMAGE layer = Image_Create(2, 1, &g_HeapAllocator);
    memset(layer.pixels, 0, 2 * 4);
    CHECK(!Result_Ignore(ThcrapAnmImage_Lay(&images.images[0], &layer)));
    Image_Free(&layer);
    Mem_Free(anm);
}
