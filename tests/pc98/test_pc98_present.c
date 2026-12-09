#include "tests/gfx_recorder.h"
#include "tests/test.h"

#include "core/base/log.h"
#include "core/gfx.h"
#include "pc98/present.h"

#include <string.h>

static void M_Graphics(
    uint8_t *const pixels, const size_t stride, GFX_COLOR palette[16])
{
    for (int32_t y = 0; y < PRESENT_HEIGHT; y++) {
        memset(&pixels[(size_t)y * stride], 3, PRESENT_WIDTH);
    }
    pixels[0] = 5;
    for (size_t i = 0; i < 16; i++) {
        palette[i] = (GFX_COLOR) { (uint8_t)(i * 16), 0, 0, 255 };
    }
}

static void M_Text(uint8_t *const pixels, const size_t stride)
{
    for (int32_t y = 0; y < PRESENT_HEIGHT; y++) {
        memset(&pixels[(size_t)y * stride], 0, PRESENT_WIDTH);
    }
    pixels[1] = 2;
}

static void M_Draw(const PRESENT_SCANOUT text)
{
    Gfx_BeginTick((GFX_COLOR) {});
    Present_Draw(M_Graphics, text);
    Gfx_EndTick();
}

static const uint8_t *M_Pixel(const int32_t quad, const size_t index)
{
    const GFX_TEXTURE *const texture = GfxRecorder_Quad(quad)->texture;
    return &GfxRecorder_TexturePixels(texture)[index * 4];
}

TEST(graphics_alone_draw_one_opaque_quad_through_their_palette)
{
    GfxRecorder_Start();
    CHECK(Result_Log(Present_Init(), LOG_LEVEL_ERROR));
    M_Draw(nullptr);
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    CHECK_EQ_INT(GfxRecorder_Quad(0)->state.blend, GFX_BLEND_NONE);
    CHECK_EQ_INT(M_Pixel(0, 0)[0], 80);
    CHECK_EQ_INT(M_Pixel(0, 1)[0], 48);
    CHECK_EQ_INT(M_Pixel(0, 1)[3], 255);
    Present_Shutdown();
    GfxRecorder_Stop();
}

TEST(text_blends_over_the_graphics_with_its_fixed_colors)
{
    GfxRecorder_Start();
    CHECK(Result_Log(Present_Init(), LOG_LEVEL_ERROR));
    M_Draw(M_Text);
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 2);
    CHECK_EQ_INT(GfxRecorder_Quad(1)->state.blend, GFX_BLEND_ALPHA);
    CHECK_EQ_INT(M_Pixel(1, 0)[3], 0);
    const uint8_t *const blue = M_Pixel(1, 1);
    CHECK_EQ_INT(blue[0], 0);
    CHECK_EQ_INT(blue[1], 0);
    CHECK_EQ_INT(blue[2], 255);
    CHECK_EQ_INT(blue[3], 255);
    Present_Shutdown();
    GfxRecorder_Stop();
}
