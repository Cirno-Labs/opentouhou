#include "tests/test.h"

#include "core/base/memory.h"
#include "core/image.h"

#include <string.h>

static const uint8_t m_SurfaceRanks[4][4] = {
    { 0, 8, 2, 10 },
    { 12, 4, 14, 6 },
    { 3, 11, 1, 9 },
    { 15, 7, 13, 5 },
};

static const uint32_t m_D3dx37_0_12x12[] = {
    0xff534944u, 0xff4c3639u, 0xff56423cu, 0xff625440u, 0xff6c6644u,
    0xff5f7748u, 0xff4f894du, 0xff429751u, 0xff4b9056u, 0xff57855au,
    0xff61795cu, 0xff5b6151u, 0xff374319u, 0xff1e1c0du, 0xff262310u,
    0xff313114u, 0xff3e4019u, 0xff46511du, 0xff506322u, 0xff587425u,
    0xff61832au, 0xff69902eu, 0xff6e9731u, 0xff547025u, 0xff456722u,
    0xff3f4f16u, 0xff494319u, 0xff55381du, 0xff623122u, 0xff6d3f25u,
    0xff7a512au, 0xff83622eu, 0xff777433u, 0xff668537u, 0xff57923au,
    0xff4d7f2eu, 0xff5a9133u, 0xff6c8f27u, 0xff7a6d2au, 0xff86452eu,
    0xff932633u, 0xff9f3037u, 0xffab423bu, 0xffb0533fu, 0xff8b6544u,
    0xff5e7748u, 0xff3a874bu, 0xff458c3fu, 0xff6cb444u, 0xff91c539u,
    0xffa1943cu, 0xffad5740u, 0xffba2444u, 0xffc62948u, 0xffd2374du,
    0xffd44551u, 0xff9d5756u, 0xff5b685au, 0xff267c5cu, 0xff429751u,
    0xff67ac55u, 0xff7ac34au, 0xff88a54du, 0xff937e51u, 0xffa05a55u,
    0xffac4b59u, 0xffb9415eu, 0xffbe3a62u, 0xff994867u, 0xff6b596bu,
    0xff486d6du, 0xff538b62u, 0xff609e67u, 0xff59b85cu, 0xff64b35eu,
    0xff70a862u, 0xff7c9a67u, 0xff88766bu, 0xff954f70u, 0xff9d2f74u,
    0xff913a78u, 0xff814b7cu, 0xff725f7fu, 0xff687d74u, 0xff5c8f78u,
    0xff43ac6du, 0xff4abd6fu, 0xff56cb73u, 0xff62d078u, 0xff6b9c7cu,
    0xff746081u, 0xff7d2d85u, 0xff863289u, 0xff8e408du, 0xff935090u,
    0xff796e85u, 0xff6d808au, 0xff679e7eu, 0xff71b281u, 0xff7dc485u,
    0xff86cf8au, 0xff79ae8eu, 0xff698792u, 0xff5c6396u, 0xff66559bu,
    0xff724a9fu, 0xff7c45a2u, 0xff756096u, 0xff82719bu, 0xff948f8fu,
    0xffa2a492u, 0xffaeb596u, 0xffb4c39bu, 0xff8ebb9fu, 0xff62b1a4u,
    0xff3ca2a7u, 0xff417facu, 0xff4d57b0u, 0xff5b3ab3u, 0xff6e51a7u,
    0xff9063a4u, 0xffb57e98u, 0xffc6929bu, 0xffd2a39fu, 0xffd5b5a4u,
    0xff9cc3a7u, 0xff5bd1acu, 0xff22d6b0u, 0xff25a3b5u, 0xff3166b9u,
    0xff4135bcu, 0xff6646b0u, 0xff755678u, 0xff875b6du, 0xff956b6fu,
    0xffa17d73u, 0xffa68f78u, 0xff80a07cu, 0xff54b281u, 0xff2ebc85u,
    0xff349d89u, 0xff40758du, 0xff4e5390u, 0xff605185u,
};

static const uint32_t m_D3dx37_0_8x8[] = {
    0xff463e34u, 0xff43332du, 0xff564e34u, 0xff58683au, 0xff4b8341u,
    0xff4d8d47u, 0xff60884eu, 0xff5d6d47u, 0xff3c541au, 0xff393913u,
    0xff4c341au, 0xff5e3e20u, 0xff715927u, 0xff73732du, 0xff668e34u,
    0xff53832du, 0xff669e34u, 0xff83832du, 0xff963e34u, 0xffa8283au,
    0xffbb4341u, 0xff9d5d47u, 0xff50784eu, 0xff3d8d47u, 0xff70b84eu,
    0xff8dad47u, 0xffa0684eu, 0xffb24254u, 0xffc53d5bu, 0xffa74761u,
    0xff5a6268u, 0xff478761u, 0xff5aa268u, 0xff57b761u, 0xff6ab268u,
    0xff7c8c6eu, 0xff8f4775u, 0xff91317bu, 0xff844c82u, 0xff71717bu,
    0xff648c82u, 0xff61b17bu, 0xff74cc82u, 0xff76b688u, 0xff69718fu,
    0xff6b4b95u, 0xff7e469cu, 0xff7b5b95u, 0xff8e769cu, 0xffab9b95u,
    0xffbeb69cu, 0xffa0c0a2u, 0xff53bba9u, 0xff3595afu, 0xff4850b6u,
    0xff6545afu, 0xff845c82u, 0xffa1717bu, 0xffb48c82u, 0xff96a688u,
    0xff49c18fu, 0xff2bab95u, 0xff3e669cu, 0xff5b4b95u,
};

static const uint32_t m_D3dx37_0_2x8[] = {
    0xff4e4a34u, 0xff558147u, 0xff48401au, 0xff67772du,
    0xff8a6234u, 0xff796947u, 0xff94844eu, 0xff835b61u,
    0xff66a668u, 0xff854d7bu, 0xff6cb082u, 0xff735795u,
    0xffa6a29cu, 0xff4d79afu, 0xff9c8082u, 0xff438795u,
};

static const uint32_t m_D3dx37_1_12x12[] = {
    0x5249u, 0x49a7u, 0x5a28u, 0x62a8u, 0x6b49u, 0x5ba9u, 0x544au, 0x44aau,
    0x548bu, 0x5c2bu, 0x63ccu, 0x5b0au, 0x3a23u, 0x18e1u, 0x2922u, 0x3182u,
    0x4203u, 0x4283u, 0x5324u, 0x5384u, 0x6405u, 0x6465u, 0x74c6u, 0x5384u,
    0x4b44u, 0x3a63u, 0x4a23u, 0x51c3u, 0x6184u, 0x69e4u, 0x7a86u, 0x8306u,
    0x7ba6u, 0x6426u, 0x5c87u, 0x4be6u, 0x5c86u, 0x6c64u, 0x7b65u, 0x8225u,
    0x9126u, 0x9986u, 0xaa07u, 0xaa87u, 0x8b28u, 0x5ba8u, 0x3c29u, 0x4447u,
    0x6da9u, 0x9627u, 0xa4a8u, 0xaaa8u, 0xb929u, 0xc149u, 0xd1cau, 0xd22au,
    0x9acbu, 0x5b4bu, 0x2becu, 0x44aau, 0x6d6au, 0x7609u, 0x8d2au, 0x93eau,
    0xa2cau, 0xaa4au, 0xba0cu, 0xb9ccu, 0x9a4du, 0x6acdu, 0x4b6du, 0x544cu,
    0x64edu, 0x5dabu, 0x65acu, 0x6d2cu, 0x7ccdu, 0x83adu, 0x928eu, 0x996eu,
    0x91cfu, 0x7a4fu, 0x7310u, 0x6beeu, 0x5c6fu, 0x454du, 0x4deeu, 0x564eu,
    0x668fu, 0x6ccfu, 0x7310u, 0x7970u, 0x8191u, 0x89f1u, 0x9292u, 0x7370u,
    0x7411u, 0x64efu, 0x7590u, 0x7e10u, 0x8e71u, 0x7d71u, 0x6c52u, 0x5b12u,
    0x6ab3u, 0x7253u, 0x7a34u, 0x72f2u, 0x8393u, 0x9471u, 0xa532u, 0xad92u,
    0xb613u, 0x8dd3u, 0x6594u, 0x3d14u, 0x43f5u, 0x4ab5u, 0x59d6u, 0x6a94u,
    0x9334u, 0xb3f2u, 0xc493u, 0xcd13u, 0xd5b4u, 0x9e14u, 0x5e95u, 0x26b5u,
    0x2d16u, 0x3336u, 0x41b7u, 0x6235u, 0x72afu, 0x82cdu, 0x936eu, 0x9bceu,
    0xa46fu, 0x7cefu, 0x5590u, 0x2dd0u, 0x34f1u, 0x3bb1u, 0x4ab2u, 0x5a90u,
};

static const uint32_t m_D3dx37_1_8x8[] = {
    0x4a07u, 0x41a5u, 0x5a87u, 0x5b47u, 0x5428u, 0x4c69u, 0x644au, 0x5b69u,
    0x3aa3u, 0x39c2u, 0x49a3u, 0x59e4u, 0x72c5u, 0x7385u, 0x6c67u, 0x5405u,
    0x6ce7u, 0x8405u, 0x9a07u, 0xa147u, 0xba28u, 0x9ae8u, 0x53cau, 0x3c69u,
    0x75cau, 0x8d48u, 0x9b49u, 0xaa0au, 0xc1ebu, 0xa22bu, 0x5b0du, 0x442bu,
    0x5d0du, 0x5dacu, 0x6d8du, 0x7c4du, 0x924fu, 0x918fu, 0x8270u, 0x738fu,
    0x6470u, 0x5d6fu, 0x7670u, 0x75b0u, 0x6b91u, 0x6a52u, 0x8233u, 0x7ad2u,
    0x93b3u, 0xacd2u, 0xbdb3u, 0x9df4u, 0x55d5u, 0x34b5u, 0x4a97u, 0x6235u,
    0x82f0u, 0x9b8fu, 0xb470u, 0x9530u, 0x4e12u, 0x2d52u, 0x4333u, 0x5a52u,
};

static const uint32_t m_D3dx37_1_2x8[] = {
    0x5267u, 0x5409u, 0x4a03u, 0x63a5u, 0x8b07u, 0x7b48u, 0x9429u, 0x7acbu,
    0x6d2du, 0x826fu, 0x6d90u, 0x72b2u, 0xa513u, 0x4bd5u, 0x9c10u, 0x4432u,
};

static IMAGE M_Make2x2(
    const uint8_t p0[4], const uint8_t p1[4], const uint8_t p2[4],
    const uint8_t p3[4])
{
    IMAGE image = Image_Create(2, 2, &g_HeapAllocator);
    for (int i = 0; i < 4; i++) {
        image.pixels[0 * 4 + i] = p0[i];
        image.pixels[1 * 4 + i] = p1[i];
        image.pixels[2 * 4 + i] = p2[i];
        image.pixels[3 * 4 + i] = p3[i];
    }
    return image;
}

TEST(create_is_zeroed)
{
    IMAGE image = Image_Create(3, 2, &g_HeapAllocator);
    CHECK_EQ_INT(image.width, 3);
    CHECK_EQ_INT(image.height, 2);
    for (int i = 0; i < 3 * 2 * 4; i++) {
        CHECK_EQ_INT(image.pixels[i], 0);
    }
    Image_Free(&image);
}

// Fills each pixel with its position, as R = x, G = y, B = tag, A = 255.
static IMAGE M_MakeNumbered(
    const int32_t width, const int32_t height, const uint8_t tag)
{
    IMAGE image = Image_Create(width, height, &g_HeapAllocator);
    for (int32_t y = 0; y < height; y++) {
        for (int32_t x = 0; x < width; x++) {
            uint8_t *const pixel = &image.pixels[(y * width + x) * 4];
            pixel[0] = (uint8_t)x;
            pixel[1] = (uint8_t)y;
            pixel[2] = tag;
            pixel[3] = 255;
        }
    }
    return image;
}

static bool M_PixelIs(
    const IMAGE *const image, const int32_t x, const int32_t y, const uint8_t r,
    const uint8_t g, const uint8_t b)
{
    const uint8_t *const pixel = &image->pixels[(y * image->width + x) * 4];
    return pixel[0] == r && pixel[1] == g && pixel[2] == b && pixel[3] == 255;
}

static bool M_IsNumbered(const IMAGE *const image, const uint8_t tag)
{
    for (int32_t y = 0; y < image->height; y++) {
        for (int32_t x = 0; x < image->width; x++) {
            if (!M_PixelIs(image, x, y, (uint8_t)x, (uint8_t)y, tag)) {
                return false;
            }
        }
    }
    return true;
}

TEST(crop_copies_the_rectangle)
{
    IMAGE image = M_MakeNumbered(4, 3, 7);
    IMAGE out;
    CHECK(IS_OK(Image_Crop(&image, 1, 1, 2, 2, &g_HeapAllocator, &out)));
    CHECK_EQ_INT(out.width, 2);
    CHECK_EQ_INT(out.height, 2);
    CHECK(M_PixelIs(&out, 0, 0, 1, 1, 7));
    CHECK(M_PixelIs(&out, 1, 0, 2, 1, 7));
    CHECK(M_PixelIs(&out, 0, 1, 1, 2, 7));
    CHECK(M_PixelIs(&out, 1, 1, 2, 2, 7));
    Image_Free(&out);
    Image_Free(&image);
}

TEST(crop_reaches_the_edges)
{
    IMAGE image = M_MakeNumbered(4, 3, 7);
    IMAGE out;
    CHECK(IS_OK(Image_Crop(&image, 0, 0, 4, 3, &g_HeapAllocator, &out)));
    CHECK(M_IsNumbered(&out, 7));
    Image_Free(&out);
    CHECK(IS_OK(Image_Crop(&image, 3, 2, 1, 1, &g_HeapAllocator, &out)));
    CHECK(M_PixelIs(&out, 0, 0, 3, 2, 7));
    Image_Free(&out);
    Image_Free(&image);
}

TEST(crop_rejects_rectangles_outside_the_image)
{
    IMAGE image = M_MakeNumbered(4, 3, 7);
    const int32_t rects[][4] = {
        { -1, 0, 2, 2 },        { 0, -1, 2, 2 }, { 3, 0, 2, 1 },
        { 0, 2, 1, 2 },         { 0, 0, -1, 1 }, { 0, 0, 1, -1 },
        { 5, 0, 0, 0 },         { 0, 0, 5, 3 },  { INT32_MAX, 0, 1, 1 },
        { 1, 0, INT32_MAX, 1 },
    };
    for (size_t i = 0; i < sizeof(rects) / sizeof(rects[0]); i++) {
        IMAGE out = {};
        const RESULT result = Image_Crop(
            &image, rects[i][0], rects[i][1], rects[i][2], rects[i][3],
            &g_HeapAllocator, &out);
        CHECK(!IS_OK(result));
        Result_Ignore(result);
        CHECK(out.pixels == nullptr);
    }
    CHECK(M_IsNumbered(&image, 7));
    Image_Free(&image);
}

TEST(crop_of_an_empty_rectangle_is_empty)
{
    IMAGE image = M_MakeNumbered(4, 3, 7);
    IMAGE out;
    CHECK(IS_OK(Image_Crop(&image, 4, 3, 0, 0, &g_HeapAllocator, &out)));
    CHECK_EQ_INT(out.width, 0);
    CHECK_EQ_INT(out.height, 0);
    CHECK(out.pixels == nullptr);
    Image_Free(&out);
    CHECK(IS_OK(Image_Crop(&image, 1, 1, 0, 2, &g_HeapAllocator, &out)));
    CHECK_EQ_INT(out.width, 0);
    CHECK_EQ_INT(out.height, 2);
    Image_Free(&out);
    Image_Free(&image);
}

TEST(paste_copies_into_the_rectangle)
{
    IMAGE image = M_MakeNumbered(4, 3, 7);
    IMAGE source = M_MakeNumbered(2, 2, 9);
    CHECK(IS_OK(Image_Paste(&image, 1, 1, &source)));
    for (int32_t y = 0; y < 3; y++) {
        for (int32_t x = 0; x < 4; x++) {
            const bool inside = x >= 1 && x < 3 && y >= 1;
            CHECK(
                inside
                    ? M_PixelIs(
                          &image, x, y, (uint8_t)(x - 1), (uint8_t)(y - 1), 9)
                    : M_PixelIs(&image, x, y, (uint8_t)x, (uint8_t)y, 7));
        }
    }
    Image_Free(&source);
    Image_Free(&image);
}

TEST(paste_reaches_the_edges)
{
    IMAGE image = M_MakeNumbered(4, 3, 7);
    IMAGE whole = M_MakeNumbered(4, 3, 9);
    CHECK(IS_OK(Image_Paste(&image, 0, 0, &whole)));
    CHECK(M_IsNumbered(&image, 9));
    IMAGE corner = M_MakeNumbered(1, 1, 5);
    CHECK(IS_OK(Image_Paste(&image, 3, 2, &corner)));
    CHECK(M_PixelIs(&image, 3, 2, 0, 0, 5));
    CHECK(M_PixelIs(&image, 2, 2, 2, 2, 9));
    Image_Free(&corner);
    Image_Free(&whole);
    Image_Free(&image);
}

TEST(paste_rejects_sources_outside_the_image)
{
    IMAGE image = M_MakeNumbered(4, 3, 7);
    IMAGE source = M_MakeNumbered(2, 2, 9);
    const int32_t positions[][2] = {
        { -1, 0 }, { 0, -1 }, { 3, 0 }, { 0, 2 }, { INT32_MAX, 0 },
    };
    for (size_t i = 0; i < sizeof(positions) / sizeof(positions[0]); i++) {
        const RESULT result =
            Image_Paste(&image, positions[i][0], positions[i][1], &source);
        CHECK(!IS_OK(result));
        Result_Ignore(result);
    }
    IMAGE large = M_MakeNumbered(5, 1, 9);
    const RESULT result = Image_Paste(&image, 0, 0, &large);
    CHECK(!IS_OK(result));
    Result_Ignore(result);
    CHECK(M_IsNumbered(&image, 7));
    Image_Free(&large);
    Image_Free(&source);
    Image_Free(&image);
}

TEST(paste_of_an_empty_image_changes_nothing)
{
    IMAGE image = M_MakeNumbered(4, 3, 7);
    IMAGE empty = Image_Create(0, 0, &g_HeapAllocator);
    CHECK(IS_OK(Image_Paste(&image, 4, 3, &empty)));
    IMAGE column = Image_Create(0, 3, &g_HeapAllocator);
    CHECK(IS_OK(Image_Paste(&image, 2, 0, &column)));
    CHECK(M_IsNumbered(&image, 7));
    const RESULT result = Image_Paste(&image, 5, 0, &empty);
    CHECK(!IS_OK(result));
    Result_Ignore(result);
    Image_Free(&column);
    Image_Free(&empty);
    Image_Free(&image);
}

TEST(color_key_clears_matching_alpha)
{
    const uint8_t black[4] = { 0, 0, 0, 255 };
    const uint8_t white[4] = { 255, 255, 255, 255 };
    IMAGE image = M_Make2x2(black, white, black, white);
    Image_ColorKey(&image, 0x000000);
    CHECK_EQ_INT(image.pixels[0 * 4 + 3], 0);
    CHECK_EQ_INT(image.pixels[1 * 4 + 3], 255);
    CHECK_EQ_INT(image.pixels[2 * 4 + 3], 0);
    CHECK_EQ_INT(image.pixels[3 * 4 + 3], 255);
    Image_Free(&image);
}

TEST(alpha_from_copies_blue_channel)
{
    const uint8_t a[4] = { 10, 20, 30, 255 };
    IMAGE image = M_Make2x2(a, a, a, a);
    const uint8_t m0[4] = { 0, 0, 1, 0 };
    const uint8_t m1[4] = { 0, 0, 254, 0 };
    IMAGE mask = M_Make2x2(m0, m1, m0, m1);
    CHECK(IS_OK(Image_AlphaFrom(&image, &mask)));
    CHECK_EQ_INT(image.pixels[0 * 4 + 3], 1);
    CHECK_EQ_INT(image.pixels[1 * 4 + 3], 254);
    Image_Free(&image);
    Image_Free(&mask);
}

TEST(alpha_from_rejects_size_mismatch)
{
    const uint8_t a[4] = { 0, 0, 0, 0 };
    IMAGE image = M_Make2x2(a, a, a, a);
    IMAGE mask = Image_Create(1, 1, &g_HeapAllocator);
    RESULT result = Image_AlphaFrom(&image, &mask);
    CHECK(!IS_OK(result));
    Result_Ignore(result);
    Image_Free(&image);
    Image_Free(&mask);
}

TEST(quantize_r5g6b5_forces_opaque)
{
    const uint8_t p[4] = { 255, 128, 16, 0 };
    IMAGE image = M_Make2x2(p, p, p, p);
    Image_Quantize(&image, IMAGE_DEPTH_R5G6B5);
    CHECK_EQ_INT(image.pixels[0], 255);
    CHECK_EQ_INT(image.pixels[1], 130);
    CHECK_EQ_INT(image.pixels[2], 16);
    CHECK_EQ_INT(image.pixels[3], 255);
    Image_Free(&image);
}

TEST(quantize_a1r5g5b5_rounds_alpha_to_one_bit)
{
    const uint8_t low[4] = { 0, 0, 0, 1 };
    const uint8_t high[4] = { 0, 0, 0, 200 };
    IMAGE image = M_Make2x2(low, high, low, high);
    Image_Quantize(&image, IMAGE_DEPTH_A1R5G5B5);
    CHECK_EQ_INT(image.pixels[0 * 4 + 3], 0);
    CHECK_EQ_INT(image.pixels[1 * 4 + 3], 255);
    Image_Free(&image);
}

TEST(quantize_a4r4g4b4_replicates_nibble)
{
    const uint8_t p[4] = { 0x3f, 0x3f, 0x3f, 0x3f };
    IMAGE image = M_Make2x2(p, p, p, p);
    Image_Quantize(&image, IMAGE_DEPTH_A4R4G4B4);
    CHECK_EQ_INT(image.pixels[0], 0x44);
    Image_Free(&image);
}

TEST(quantize_rounds_channels_up_and_down)
{
    const uint8_t low[4] = { 15, 15, 15, 15 };
    const uint8_t high[4] = { 240, 240, 240, 240 };
    IMAGE image = M_Make2x2(low, high, low, high);
    Image_Quantize(&image, IMAGE_DEPTH_A4R4G4B4);
    for (int32_t channel = 0; channel < 4; channel++) {
        CHECK_EQ_INT(image.pixels[channel], 17);
        CHECK_EQ_INT(image.pixels[4 + channel], 238);
    }
    Image_Free(&image);
    const uint8_t rgb[4] = { 5, 3, 250, 0 };
    image = M_Make2x2(rgb, rgb, rgb, rgb);
    Image_Quantize(&image, IMAGE_DEPTH_R5G6B5);
    CHECK_EQ_INT(image.pixels[0], 8);
    CHECK_EQ_INT(image.pixels[1], 4);
    CHECK_EQ_INT(image.pixels[2], 247);
    Image_Free(&image);
}

TEST(resize_keeps_a_flat_color)
{
    IMAGE image = Image_Create(4, 4, &g_HeapAllocator);
    for (int i = 0; i < 4 * 4; i++) {
        image.pixels[i * 4 + 0] = 100;
        image.pixels[i * 4 + 1] = 150;
        image.pixels[i * 4 + 2] = 200;
        image.pixels[i * 4 + 3] = 255;
    }
    Image_Resize(&image, 2, 2);
    CHECK_EQ_INT(image.width, 2);
    CHECK_EQ_INT(image.height, 2);
    for (int i = 0; i < 2 * 2; i++) {
        CHECK_EQ_INT(image.pixels[i * 4 + 0], 100);
        CHECK_EQ_INT(image.pixels[i * 4 + 1], 150);
        CHECK_EQ_INT(image.pixels[i * 4 + 2], 200);
        CHECK_EQ_INT(image.pixels[i * 4 + 3], 255);
    }
    Image_Free(&image);
}

TEST(resize_interpolates_a_gradient)
{
    IMAGE image = Image_Create(2, 1, &g_HeapAllocator);
    image.pixels[0] = 0;
    image.pixels[4] = 100;
    Image_Resize(&image, 4, 1);
    CHECK_EQ_INT(image.pixels[0 * 4], 0);
    CHECK_EQ_INT(image.pixels[3 * 4], 100);
    Image_Free(&image);
}

TEST(triangle_downsampling_wraps_the_source_edges)
{
    IMAGE image = Image_Create(4, 4, &g_HeapAllocator);
    memset(image.pixels, 255, 4);
    Image_DownsampleTriangle(
        &image, 2, 2, IMAGE_DEPTH_A1R5G5B5, IMAGE_DEPTH_RGBA8);
    const uint8_t expected[] = { 49, 7, 7, 1 };
    for (int32_t i = 0; i < 4; i++) {
        for (int32_t c = 0; c < 4; c++) {
            CHECK_EQ_INT(image.pixels[i * 4 + c], expected[i]);
        }
    }
    Image_Free(&image);
}

TEST(triangle_downsampling_keeps_source_channel_precision)
{
    IMAGE image = Image_Create(4, 4, &g_HeapAllocator);
    for (int32_t i = 0; i < 16; i++) {
        image.pixels[i * 4] = 24;
        image.pixels[i * 4 + 3] = 255;
    }
    Image_DownsampleTriangle(
        &image, 2, 2, IMAGE_DEPTH_A1R5G5B5, IMAGE_DEPTH_RGBA8);
    for (int32_t i = 0; i < 4; i++) {
        CHECK_EQ_INT(image.pixels[i * 4], 25);
        CHECK_EQ_INT(image.pixels[i * 4 + 1], 0);
        CHECK_EQ_INT(image.pixels[i * 4 + 2], 0);
        CHECK_EQ_INT(image.pixels[i * 4 + 3], 255);
    }
    Image_Free(&image);
}

TEST(triangle_filter_keeps_both_axes_when_one_size_changes)
{
    IMAGE image = Image_Create(4, 4, &g_HeapAllocator);
    memset(image.pixels, 255, 4);
    Image_DownsampleTriangle(
        &image, 4, 2, IMAGE_DEPTH_A1R5G5B5, IMAGE_DEPTH_RGBA8);
    const uint8_t expected[] = { 84, 14, 0, 14, 12, 2, 0, 2 };
    for (int32_t i = 0; i < 8; i++) {
        for (int32_t c = 0; c < 4; c++) {
            CHECK_EQ_INT(image.pixels[i * 4 + c], expected[i]);
        }
    }
    Image_Free(&image);
}

TEST(triangle_downsampling_rounds_as_d3dx_does)
{
    // Reds of an 8x4 A1R5G5B5 surface and the 4x2 one D3DX 8 makes from
    // it; the last pixel takes D3DX's own single-precision sums.
    static const uint8_t reds[32] = {
        4,  4,  25, 15, 18, 19, 22, 0,  15, 4,  12, 29, 17, 2, 17, 4,
        24, 30, 31, 19, 27, 11, 4,  16, 14, 21, 31, 8,  27, 4, 11, 25,
    };
    static const uint8_t expected[8] = { 9, 20, 15, 11, 21, 22, 16, 14 };
    IMAGE image = Image_Create(8, 4, &g_HeapAllocator);
    for (int32_t i = 0; i < 32; i++) {
        image.pixels[i * 4] = (uint8_t)(reds[i] << 3 | reds[i] >> 2);
        image.pixels[i * 4 + 3] = 255;
    }
    Image_DownsampleTriangle(
        &image, 4, 2, IMAGE_DEPTH_A1R5G5B5, IMAGE_DEPTH_A1R5G5B5);
    for (int32_t i = 0; i < 8; i++) {
        CHECK_EQ_INT(image.pixels[i * 4] >> 3, expected[i]);
        CHECK_EQ_INT(image.pixels[i * 4 + 3], 255);
    }
    Image_Free(&image);
}

TEST(dithered_triangle_downsampling_dithers_the_unrounded_average)
{
    IMAGE image = Image_Create(2, 2, &g_HeapAllocator);
    const uint8_t reds[] = { 16, 17, 16, 17 };
    for (int32_t i = 0; i < 4; i++) {
        image.pixels[i * 4] = reds[i];
        image.pixels[i * 4 + 1] = 0;
        image.pixels[i * 4 + 2] = 0;
        image.pixels[i * 4 + 3] = 255;
    }
    Image_DownsampleTriangleDithered(
        &image, 1, 1, IMAGE_DEPTH_RGB8, IMAGE_DEPTH_R5G6B5);
    CHECK_EQ_INT(image.pixels[0], 16);
    CHECK_EQ_INT(image.pixels[1], 0);
    CHECK_EQ_INT(image.pixels[3], 255);
    Image_Free(&image);
}

TEST(dithered_surface_copies_keep_the_ordered_packed_colors)
{
    static const struct {
        IMAGE_DEPTH depth;
        uint16_t pixels[16];
    } cases[] = {
        {
            IMAGE_DEPTH_R5G6B5,
            {
                0x8410,
                0x8410,
                0x8410,
                0x7bef,
                0x7bef,
                0x8410,
                0x7bef,
                0x8410,
                0x8410,
                0x7bef,
                0x8410,
                0x7c0f,
                0x7bef,
                0x8410,
                0x7bef,
                0x8410,
            },
        },
        {
            IMAGE_DEPTH_A1R5G5B5,
            {
                0xc210,
                0x4210,
                0xc210,
                0x3def,
                0x3def,
                0xc210,
                0x3def,
                0xc210,
                0xc210,
                0x3def,
                0xc210,
                0x3def,
                0x3def,
                0xc210,
                0x3def,
                0xc210,
            },
        },
        {
            IMAGE_DEPTH_A4R4G4B4,
            {
                0x8888,
                0x7777,
                0x8888,
                0x7777,
                0x7777,
                0x8888,
                0x7777,
                0x8888,
                0x8888,
                0x7777,
                0x8888,
                0x7777,
                0x7777,
                0x8888,
                0x7777,
                0x8888,
            },
        },
    };
    for (size_t c = 0; c < sizeof(cases) / sizeof(cases[0]); c++) {
        IMAGE image = Image_Create(8, 8, &g_HeapAllocator);
        memset(image.pixels, 128, 8 * 8 * 4);
        Image_QuantizeDithered(&image, cases[c].depth);
        for (int32_t y = 0; y < 8; y++) {
            for (int32_t x = 0; x < 8; x++) {
                const uint8_t *const pixel = image.pixels + (y * 8 + x) * 4;
                uint16_t packed;
                if (cases[c].depth == IMAGE_DEPTH_R5G6B5) {
                    packed = (pixel[0] >> 3) << 11 | (pixel[1] >> 2) << 5
                        | pixel[2] >> 3;
                    CHECK_EQ_INT(pixel[3], 255);
                } else if (cases[c].depth == IMAGE_DEPTH_A1R5G5B5) {
                    packed = (pixel[3] >> 7) << 15 | (pixel[0] >> 3) << 10
                        | (pixel[1] >> 3) << 5 | pixel[2] >> 3;
                } else {
                    packed = (pixel[3] >> 4) << 12 | (pixel[0] >> 4) << 8
                        | (pixel[1] >> 4) << 4 | pixel[2] >> 4;
                }
                CHECK_EQ_INT(packed, cases[c].pixels[y % 4 * 4 + x % 4]);
            }
        }
        Image_Free(&image);
    }
}

TEST(dithering_preserves_full_precision_and_extreme_channels)
{
    static const IMAGE_DEPTH depths[] = {
        IMAGE_DEPTH_R5G6B5, IMAGE_DEPTH_A1R5G5B5, IMAGE_DEPTH_A4R4G4B4,
        IMAGE_DEPTH_RGBA8,  IMAGE_DEPTH_RGB8,
    };
    const uint8_t black[4] = { 0, 0, 0, 0 };
    const uint8_t white[4] = { 255, 255, 255, 255 };
    for (size_t i = 0; i < sizeof(depths) / sizeof(depths[0]); i++) {
        IMAGE image = M_Make2x2(black, white, white, black);
        Image_QuantizeDithered(&image, depths[i]);
        for (int32_t channel = 0; channel < 3; channel++) {
            CHECK_EQ_INT(image.pixels[channel], 0);
            CHECK_EQ_INT(image.pixels[4 + channel], 255);
        }
        Image_Free(&image);
    }
    const uint8_t color[4] = { 13, 47, 139, 221 };
    IMAGE image = M_Make2x2(color, color, color, color);
    Image_QuantizeDithered(&image, IMAGE_DEPTH_RGBA8);
    for (int32_t i = 0; i < 4; i++) {
        CHECK(memcmp(image.pixels + i * 4, color, 4) == 0);
    }
    Image_QuantizeDithered(&image, IMAGE_DEPTH_RGB8);
    CHECK_EQ_INT(image.pixels[3], 255);
    Image_Free(&image);
}

// Checks generated surface-copy references from the native D3DX9 triangle
// filter.
static void M_CheckNativeTriangle(
    const int32_t width, const int32_t height, const IMAGE_DEPTH depth,
    const uint32_t *const expected)
{
    IMAGE image = Image_Create(4, 4, &g_HeapAllocator);
    for (int32_t i = 0; i < 16; i++) {
        image.pixels[i * 4] = (uint8_t)(i * 37 + 11);
        image.pixels[i * 4 + 1] = (uint8_t)(i * 53 + 7);
        image.pixels[i * 4 + 2] = (uint8_t)(i * 13 + 3);
        image.pixels[i * 4 + 3] = 255;
    }
    Image_ResizeTriangleDithered(
        &image, width, height, IMAGE_DEPTH_RGBA8, depth, m_SurfaceRanks);
    for (int32_t i = 0; i < width * height; i++) {
        const uint8_t *const p = &image.pixels[i * 4];
        uint32_t packed;
        if (depth == IMAGE_DEPTH_R5G6B5) {
            packed = (uint32_t)(p[0] >> 3) << 11 | (uint32_t)(p[1] >> 2) << 5
                | (uint32_t)(p[2] >> 3);
        } else {
            packed = (uint32_t)p[3] << 24 | (uint32_t)p[0] << 16
                | (uint32_t)p[1] << 8 | (uint32_t)p[2];
        }
        CHECK_EQ_INT(packed, expected[i]);
    }
    Image_Free(&image);
}

TEST(native_triangle_0_12x12)
{
    M_CheckNativeTriangle(12, 12, IMAGE_DEPTH_RGBA8, m_D3dx37_0_12x12);
}

TEST(native_triangle_0_8x8)
{
    M_CheckNativeTriangle(8, 8, IMAGE_DEPTH_RGBA8, m_D3dx37_0_8x8);
}

TEST(native_triangle_0_2x8)
{
    M_CheckNativeTriangle(2, 8, IMAGE_DEPTH_RGBA8, m_D3dx37_0_2x8);
}

TEST(native_triangle_1_12x12)
{
    M_CheckNativeTriangle(12, 12, IMAGE_DEPTH_R5G6B5, m_D3dx37_1_12x12);
}

TEST(native_triangle_1_8x8)
{
    M_CheckNativeTriangle(8, 8, IMAGE_DEPTH_R5G6B5, m_D3dx37_1_8x8);
}

TEST(native_triangle_1_2x8)
{
    M_CheckNativeTriangle(2, 8, IMAGE_DEPTH_R5G6B5, m_D3dx37_1_2x8);
}

TEST(same_size_conversion_applies_the_supplied_surface_dither_ranks)
{
    IMAGE image = Image_Create(4, 4, &g_HeapAllocator);
    for (int32_t i = 0; i < 16; i++) {
        memcpy(
            &image.pixels[i * 4], (const uint8_t[4]) { 100, 140, 200, 255 }, 4);
    }
    Image_ResizeTriangleDithered(
        &image, 4, 4, IMAGE_DEPTH_RGBA8, IMAGE_DEPTH_R5G6B5, m_SurfaceRanks);
    CHECK_EQ_INT(image.pixels[0], 107);
    CHECK_EQ_INT(image.pixels[2], 206);
    CHECK_EQ_INT(image.pixels[4], 99);
    CHECK_EQ_INT(image.pixels[6], 198);
    CHECK_EQ_INT(image.pixels[4 * 4 + 1], 142);
    CHECK_EQ_INT(image.pixels[4 * 4 + 2], 198);
    Image_Free(&image);
}

TEST(point_resize_takes_the_pixel_at_the_floor_of_each_position)
{
    IMAGE image = Image_Create(3, 1, &g_HeapAllocator);
    for (int32_t i = 0; i < 3; i++) {
        image.pixels[i * 4] = (uint8_t)(10 + i);
    }
    Image_ResizePoint(&image, 2, 1);
    CHECK_EQ_INT(image.width, 2);
    CHECK_EQ_INT(image.pixels[0], 10);
    CHECK_EQ_INT(image.pixels[4], 11);
    Image_Free(&image);
}
