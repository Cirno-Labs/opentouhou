#include "th04/display/present.h"

#include "th04/display/video.h"

#include "core/gfx/draw.h"
#include "core/gfx/texture.h"

static GFX_TEXTURE *m_Graphics;
static uint8_t *m_Pixels;
static const GFX_VERTEX m_Vertices[4] = {
    { { 0, 0, 0 }, { 255, 255, 255, 255 }, { 0, 0 } },
    { { VIDEO_WIDTH, 0, 0 }, { 255, 255, 255, 255 }, { 1, 0 } },
    { { VIDEO_WIDTH, VIDEO_HEIGHT, 0 }, { 255, 255, 255, 255 }, { 1, 1 } },
    { { 0, VIDEO_HEIGHT, 0 }, { 255, 255, 255, 255 }, { 0, 1 } },
};

RESULT Present_Init(void)
{
    MUST(GfxTexture_CreateIndexed(VIDEO_WIDTH, VIDEO_HEIGHT, &m_Graphics));
    m_Pixels = Mem_Alloc(VIDEO_VISIBLE_SIZE);
    return OK;
}

void Present_Shutdown(void)
{
    GfxTexture_Free(m_Graphics);
    Mem_Free(m_Pixels);
    m_Graphics = nullptr;
    m_Pixels = nullptr;
}

void Present_Draw(void)
{
    const GFX_VIEW view = GfxView_GetScreen();
    Gfx_SetView(&view);
    Video_Scanout(m_Pixels, VIDEO_WIDTH);
    const GFX_RECT screen = { 0, 0, VIDEO_WIDTH, VIDEO_HEIGHT };
    GfxTexture_UploadIndices(m_Graphics, screen, m_Pixels);
    GfxTexture_UploadPalette(m_Graphics, 0, 16, g_Video->palette);
    const GFX_STATE graphics = {};
    Gfx_DrawQuad(&graphics, m_Graphics, m_Vertices, 0);
}
