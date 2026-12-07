#include "pc98/present.h"

#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/gfx/draw.h"
#include "core/gfx/texture.h"

#include <string.h>

static GFX_TEXTURE *m_Layers[2];
static uint8_t *m_Pixels[2];

// clang-format off
static const GFX_COLOR m_TextPalette[9] = {
    { 0, 0, 0, 0 },         // Transparent
    { 0, 0, 0, 255 },       // Black
    { 0, 0, 255, 255 },     // Blue
    { 255, 0, 0, 255 },     // Red
    { 255, 0, 255, 255 },   // Magenta
    { 0, 255, 0, 255 },     // Green
    { 0, 255, 255, 255 },   // Cyan
    { 255, 255, 0, 255 },   // Yellow
    { 255, 255, 255, 255 }, // White
};

// clang-format on

static const GFX_VERTEX m_Vertices[4] = {
    { { 0, 0, 0 }, { 255, 255, 255, 255 }, { 0, 0 } },
    { { PRESENT_WIDTH, 0, 0 }, { 255, 255, 255, 255 }, { 1, 0 } },
    { { PRESENT_WIDTH, PRESENT_HEIGHT, 0 }, { 255, 255, 255, 255 }, { 1, 1 } },
    { { 0, PRESENT_HEIGHT, 0 }, { 255, 255, 255, 255 }, { 0, 1 } },
};

RESULT Present_Init(void)
{
    memset(m_Layers, 0, sizeof(m_Layers));
    memset(m_Pixels, 0, sizeof(m_Pixels));
    for (size_t i = 0; i < ARRAY_SIZE(m_Layers); i++) {
        const RESULT result = GfxTexture_CreateIndexed(
            PRESENT_WIDTH, PRESENT_HEIGHT, &m_Layers[i]);
        if (!IS_OK(result)) {
            Present_Shutdown();
            return result;
        }
        m_Pixels[i] = Mem_Alloc(PRESENT_WIDTH * PRESENT_HEIGHT);
    }
    GfxTexture_UploadPalette(m_Layers[1], 0, 9, m_TextPalette);
    return OK;
}

void Present_Shutdown(void)
{
    for (size_t i = 0; i < ARRAY_SIZE(m_Layers); i++) {
        GfxTexture_Destroy(m_Layers[i]);
        Mem_Free(m_Pixels[i]);
    }
    memset(m_Layers, 0, sizeof(m_Layers));
    memset(m_Pixels, 0, sizeof(m_Pixels));
}

void Present_Draw(const PRESENT_GRAPHICS graphics, const PRESENT_SCANOUT text)
{
    const GFX_RECT screen = { 0, 0, PRESENT_WIDTH, PRESENT_HEIGHT };
    const GFX_VIEW view = GfxView_GetScreen();
    Gfx_SetView(&view);
    GFX_COLOR palette[16];
    graphics(m_Pixels[0], PRESENT_WIDTH, palette);
    GfxTexture_UploadIndices(m_Layers[0], screen, m_Pixels[0]);
    GfxTexture_UploadPalette(m_Layers[0], 0, 16, palette);
    const GFX_STATE opaque = {};
    Gfx_DrawQuad(&opaque, m_Layers[0], m_Vertices, 0);
    if (text != nullptr) {
        text(m_Pixels[1], PRESENT_WIDTH);
        GfxTexture_UploadIndices(m_Layers[1], screen, m_Pixels[1]);
        const GFX_STATE alpha = { .blend = GFX_BLEND_ALPHA };
        Gfx_DrawQuad(&alpha, m_Layers[1], m_Vertices, 0);
    }
}
