#include "core/gfx/output.h"

#include "core/base/memory.h"
#include "core/gfx/backend.h"
#include "core/gfx/draw.h"
#include "core/gfx/texture.h"

#include <string.h>

RESULT Gfx_InitBackend(
    const GFX_BACKEND *const backend, SDL_Window *const window,
    const int32_t width, const int32_t height)
{
    FAIL_IF(Gfx_IsStarted(), "The renderer is already started");
    FAIL_IF(width <= 0 || height <= 0, "Invalid logical screen size");
    MUST(backend->init(window, width, height));
    Gfx_StartDraw(backend, width, height);
    return OK;
}

void Gfx_Shutdown(void)
{
    const GFX_BACKEND *const backend = Gfx_GetBackend();
    if (backend == nullptr) {
        return;
    }
    Gfx_StopDraw();
    GfxTexture_DestroyHandles(backend);
    backend->shutdown();
}

RESULT Gfx_ReadScreen(const ALLOCATOR *const allocator, IMAGE *const out)
{
    *out = (IMAGE) {};
    const GFX_BACKEND *const backend = Gfx_GetBackend();
    FAIL_IF(backend == nullptr, "The renderer is not started");
    return backend->read_pixels(GFX_PASS_SCREEN, allocator, out);
}

RESULT Gfx_ReadScreenInto(const ALLOCATOR *const allocator, IMAGE *const image)
{
    const GFX_BACKEND *const backend = Gfx_GetBackend();
    if (backend == nullptr) {
        Image_Free(image);
        return FAIL("The renderer is not started");
    }
    return backend->read_pixels(GFX_PASS_SCREEN, allocator, image);
}

RESULT Gfx_ReadOutput(const ALLOCATOR *const allocator, IMAGE *const out)
{
    *out = (IMAGE) {};
    const GFX_BACKEND *const backend = Gfx_GetBackend();
    FAIL_IF(backend == nullptr, "The renderer is not started");
    return backend->read_pixels(GFX_PASS_WINDOW, allocator, out);
}

RESULT Gfx_ReadScreenRect(
    const GFX_RECT source, const ALLOCATOR *const allocator, IMAGE *const out)
{
    *out = (IMAGE) {};
    const GFX_BACKEND *const backend = Gfx_GetBackend();
    FAIL_IF(backend == nullptr, "The renderer is not started");
    int32_t width;
    int32_t height;
    Gfx_GetScreenSize(&width, &height);
    FAIL_IF(
        source.x < 0 || source.y < 0 || source.width <= 0 || source.height <= 0
            || source.width > width - source.x
            || source.height > height - source.y,
        "The rectangle is outside the screen");
    Gfx_Flush();
    IMAGE screen = {};
    MUST(backend->read_pixels(GFX_PASS_SCREEN, &g_HeapAllocator, &screen));
    if (screen.width != width || screen.height != height) {
        Image_Free(&screen);
        return FAIL("The screen read back has the wrong size");
    }
    *out = Image_Create(source.width, source.height, allocator);
    const size_t row_size = (size_t)source.width * 4;
    const size_t stride = (size_t)screen.width * 4;
    for (int32_t row = 0; row < source.height; row++) {
        const size_t y = (size_t)(source.y + row);
        const uint8_t *const from =
            screen.pixels + y * stride + (size_t)source.x * 4;
        memcpy(out->pixels + (size_t)row * row_size, from, row_size);
    }
    Image_Free(&screen);
    return OK;
}
