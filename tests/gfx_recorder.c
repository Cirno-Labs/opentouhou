#include "tests/gfx_recorder.h"

#include "core/base/array.h"
#include "core/base/log.h"
#include "core/base/memory.h"

#include <string.h>

typedef struct {
    uintptr_t handle;
    IMAGE *image;
} M_TEXTURE;

typedef ARRAY(GFX_RECORDED_QUAD) M_QUAD_ARRAY;
typedef ARRAY(GFX_VERTEX) M_VERTEX_ARRAY;
typedef ARRAY(GFX_PASS_VIEW) M_VIEW_ARRAY;
typedef ARRAY(M_TEXTURE) M_TEXTURE_ARRAY;

static M_QUAD_ARRAY m_Quads;
static M_VERTEX_ARRAY m_Window;
static M_VIEW_ARRAY m_WindowViews;
static M_TEXTURE_ARRAY m_Textures;
static GFX_PASS m_Pass;
static int32_t m_Copies;
static IMAGE m_Screen;
static int32_t m_Reads;
static uintptr_t m_NextHandle;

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
    *out = (void *)++m_NextHandle;
    if (pixels != nullptr) {
        const size_t size = (size_t)width * (size_t)height * 4;
        IMAGE *const copy = Mem_Alloc(sizeof(*copy));
        *copy = Image_Create(width, height, &g_HeapAllocator);
        memcpy(copy->pixels, pixels, size);
        Array_Append(
            &m_Textures,
            ((M_TEXTURE) { .handle = m_NextHandle, .image = copy }));
    }
    return OK;
}

static void M_UploadTexture(
    void *const handle, const GFX_RECT rect, const IMAGE *const image)
{
    for (int32_t i = 0; i < m_Textures.count; i++) {
        IMAGE *const texture = m_Textures.items[i].image;
        if ((void *)m_Textures.items[i].handle != handle) {
            continue;
        }
        for (int32_t y = 0; y < rect.height; y++) {
            memcpy(
                &texture->pixels
                     [((size_t)(rect.y + y) * texture->width + rect.x) * 4],
                &image->pixels[(size_t)y * image->width * 4],
                (size_t)rect.width * 4);
        }
    }
}

static void M_CopyFromScreen(
    void *const handle, const GFX_RECT source, const int32_t x, const int32_t y)
{
    m_Copies++;
}

static void M_FreeTexture(void *const handle)
{
}

static void M_BeginPass(
    const GFX_PASS pass, const GFX_COLOR clear,
    const GFX_PASS_OUTPUT *const output, const bool preserve)
{
    m_Pass = pass;
    if (pass == GFX_PASS_SCREEN) {
        Array_Clear(&m_Quads);
    } else {
        Array_Clear(&m_Window);
        Array_Clear(&m_WindowViews);
    }
}

static void M_Draw(
    const GFX_PASS_VIEW *const views, const GFX_BATCH *const batches,
    const int32_t batch_count, const GFX_VERTEX *const vertices)
{
    for (int32_t i = 0; i < batch_count; i++) {
        const GFX_BATCH *const batch = &batches[i];
        for (int32_t first = batch->first; first < batch->first + batch->count;
             first += 4) {
            if (m_Pass == GFX_PASS_WINDOW) {
                Array_AppendSlice(&m_Window, &vertices[first], 4);
                Array_Append(&m_WindowViews, views[batch->view]);
                continue;
            }
            GFX_RECORDED_QUAD quad = {
                .state = batch->state,
                .texture = batch->texture,
                .view = views[batch->view],
            };
            memcpy(quad.vertices, &vertices[first], sizeof(quad.vertices));
            Array_Append(&m_Quads, quad);
        }
    }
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
    m_Reads++;
    FAIL_IF(m_Screen.pixels == nullptr, "The recorder keeps no pixels");
    *out = Image_Create(m_Screen.width, m_Screen.height, allocator);
    memcpy(
        out->pixels, m_Screen.pixels,
        (size_t)m_Screen.width * (size_t)m_Screen.height * 4);
    return OK;
}

static const GFX_BACKEND m_Backend = {
    .init = M_Init,
    .shutdown = M_Shutdown,
    .create_texture = M_CreateTexture,
    .upload_texture = M_UploadTexture,
    .copy_from_screen = M_CopyFromScreen,
    .free_texture = M_FreeTexture,
    .begin_pass = M_BeginPass,
    .draw = M_Draw,
    .clear = M_Clear,
    .end_pass = M_EndPass,
    .blit_screen = M_BlitScreen,
    .read_pixels = M_ReadPixels,
};

void GfxRecorder_Start(void)
{
    Array_Init(&m_Quads, &g_HeapAllocator);
    Array_Init(&m_Window, &g_HeapAllocator);
    Array_Init(&m_WindowViews, &g_HeapAllocator);
    Array_Init(&m_Textures, &g_HeapAllocator);
    m_Copies = 0;
    m_Reads = 0;
    if (!Result_Log(
            GfxFrontend_Start(&m_Backend, nullptr, 640, 480),
            LOG_LEVEL_ERROR)) {
        LOG_FATAL("Cannot start the graphics recorder");
    }
}

void GfxRecorder_Stop(void)
{
    GfxFrontend_Stop();
    Array_Free(&m_Quads);
    Array_Free(&m_Window);
    Array_Free(&m_WindowViews);
    for (int32_t i = 0; i < m_Textures.count; i++) {
        Image_Free(m_Textures.items[i].image);
        Mem_Free(m_Textures.items[i].image);
    }
    Array_Free(&m_Textures);
    if (m_Screen.pixels != nullptr) {
        Image_Free(&m_Screen);
    }
}

const IMAGE *GfxRecorder_TextureImage(const GFX_TEXTURE *const texture)
{
    for (int32_t i = 0; i < m_Textures.count; i++) {
        if ((void *)m_Textures.items[i].handle == texture->handle) {
            return m_Textures.items[i].image;
        }
    }
    return nullptr;
}

const uint8_t *GfxRecorder_TexturePixels(const GFX_TEXTURE *const texture)
{
    const IMAGE *const image = GfxRecorder_TextureImage(texture);
    return image == nullptr ? nullptr : image->pixels;
}

int32_t GfxRecorder_QuadCount(void)
{
    return m_Quads.count;
}

const GFX_RECORDED_QUAD *GfxRecorder_Quad(const int32_t index)
{
    return Array_Get(&m_Quads, index);
}

uint64_t GfxRecorder_QuadId(const int32_t index)
{
    return GfxFrontend_GetQuadId(index);
}

int32_t GfxRecorder_CopyCount(void)
{
    return m_Copies;
}

void GfxRecorder_SetScreen(const IMAGE *const image)
{
    if (m_Screen.pixels != nullptr) {
        Image_Free(&m_Screen);
    }
    m_Screen = Image_Create(image->width, image->height, &g_HeapAllocator);
    memcpy(
        m_Screen.pixels, image->pixels,
        (size_t)image->width * (size_t)image->height * 4);
}

int32_t GfxRecorder_ReadCount(void)
{
    return m_Reads;
}

const GFX_VERTEX *GfxRecorder_Blend(const float t, const int32_t index)
{
    const GFX_OUTPUT output = { .width = 640, .height = 480 };
    if (!Result_Log(Gfx_Present(true, t, &output), LOG_LEVEL_ERROR)) {
        LOG_FATAL("Cannot present the recorded tick");
    }
    return Array_Get(&m_Window, index * 4);
}

const GFX_PASS_VIEW *GfxRecorder_BlendView(const float t, const int32_t index)
{
    GfxRecorder_Blend(t, index);
    return Array_Get(&m_WindowViews, index);
}
