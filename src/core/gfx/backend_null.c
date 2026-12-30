#include "core/gfx/backend.h"

static RESULT M_Init(
    SDL_Window *const window, const int32_t width, const int32_t height)
{
    return OK;
}

static void M_Shutdown(void)
{
}

static RESULT M_CreateTexture(
    const int32_t width, const int32_t height, const uint8_t *const pixels,
    void **const out)
{
    *out = nullptr;
    return OK;
}

static RESULT M_CreateTarget(
    const int32_t width, const int32_t height, const GFX_TARGET_FORMAT format,
    void **const out)
{
    *out = nullptr;
    return OK;
}

static void M_SetTarget(void *const handle)
{
}

static RESULT M_ReadTarget(
    void *const handle, const ALLOCATOR *const allocator, IMAGE *const out)
{
    Image_Free(out);
    return FAIL("The null renderer keeps no target pixels");
}

static RESULT M_CreateIndexed(
    const int32_t width, const int32_t height, void **const out)
{
    *out = nullptr;
    return OK;
}

static void M_UploadIndices(
    void *const handle, const GFX_RECT rect, const uint8_t *const indices)
{
}

static void M_UploadPalette(
    void *const handle, const int32_t first, const int32_t count,
    const GFX_COLOR *const colors)
{
}

static void M_UploadTexture(
    void *const handle, const GFX_RECT rect, const IMAGE *const image)
{
}

static void M_FreeTexture(void *const handle)
{
}

static void M_BeginPass(
    const GFX_PASS pass, const GFX_COLOR clear,
    const GFX_PASS_OUTPUT *const output, const GFX_KEEP keep)
{
}

static void M_Draw(
    const GFX_PASS_VIEW *const views, const GFX_BATCH *const batches,
    const int32_t batch_count, const GFX_VERTEX *const vertices,
    const GFX_PASS_OBJECTS *const objects)
{
}

static void M_Clear(
    const uint32_t flags, const GFX_COLOR color,
    const GFX_PASS_VIEW *const view)
{
}

static void M_EndPass(void)
{
}

static void M_BlitScreen(const GFX_PASS_OUTPUT *const output)
{
}

static RESULT M_ReadPixels(
    const GFX_PASS pass, const ALLOCATOR *const allocator, IMAGE *const out)
{
    Image_Free(out);
    return FAIL("The null renderer keeps no pixels");
}

const GFX_BACKEND g_GfxBackendNull = {
    .init = M_Init,
    .shutdown = M_Shutdown,
    .create_texture = M_CreateTexture,
    .create_target = M_CreateTarget,
    .set_target = M_SetTarget,
    .read_target = M_ReadTarget,
    .create_indexed = M_CreateIndexed,
    .upload_indices = M_UploadIndices,
    .upload_palette = M_UploadPalette,
    .upload_texture = M_UploadTexture,
    .free_texture = M_FreeTexture,
    .begin_pass = M_BeginPass,
    .draw = M_Draw,
    .clear = M_Clear,
    .end_pass = M_EndPass,
    .blit_screen = M_BlitScreen,
    .read_pixels = M_ReadPixels,
};
