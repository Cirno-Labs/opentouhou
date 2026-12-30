#include "tests/gfx_recorder.h"

#include "core/base/array.h"
#include "core/base/log.h"
#include "core/base/memory.h"

#include <string.h>

typedef struct {
    uintptr_t handle;
    IMAGE *image;
    // The indices and palette of an indexed texture, which image shows
    // resolved; nullptr for a texture of colors.
    uint8_t *indices;
    GFX_COLOR palette[256];
} M_TEXTURE;

typedef ARRAY(GFX_RECORDED_QUAD) M_QUAD_ARRAY;
typedef ARRAY(GFX_RECORDED_EVENT) M_EVENT_ARRAY;
typedef ARRAY(GFX_VERTEX) M_VERTEX_ARRAY;
typedef ARRAY(GFX_PASS_VIEW) M_VIEW_ARRAY;
typedef ARRAY(M_TEXTURE) M_TEXTURE_ARRAY;

static M_QUAD_ARRAY m_Quads;
static M_EVENT_ARRAY m_Events;
static void *m_Target;
static M_VERTEX_ARRAY m_Window;
static M_VIEW_ARRAY m_WindowViews;
static M_TEXTURE_ARRAY m_Textures;
static GFX_PASS m_Pass;
static int32_t m_Copies;
static IMAGE m_Screen;
static int32_t m_Reads;
static bool m_ScreenPreserved;
static int32_t m_ClearCount;
static GFX_RECORDED_CLEAR m_LastClear;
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

static RESULT M_CreateTarget(
    const int32_t width, const int32_t height, const GFX_TARGET_FORMAT format,
    void **const out)
{
    IMAGE image = Image_Create(width, height, &g_HeapAllocator);
    Image_Quantize(&image, IMAGE_DEPTH_RGB8);
    const RESULT result = M_CreateTexture(width, height, image.pixels, out);
    Image_Free(&image);
    return result;
}

static void M_SetTarget(void *const handle)
{
    m_Target = handle;
    if (m_Pass == GFX_PASS_SCREEN) {
        Array_Append(
            &m_Events,
            ((GFX_RECORDED_EVENT) {
                .kind = GFX_RECORDED_EVENT_BIND,
                .target = handle,
                .first_quad = m_Quads.count,
            }));
    }
}

static RESULT M_ReadTarget(
    void *const handle, const ALLOCATOR *const allocator, IMAGE *const out)
{
    Image_Free(out);
    return FAIL("The recorder does not rasterize targets");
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

static RESULT M_CreateIndexed(
    const int32_t width, const int32_t height, void **const out)
{
    *out = (void *)++m_NextHandle;
    IMAGE *const image = Mem_Alloc(sizeof(*image));
    *image = Image_Create(width, height, &g_HeapAllocator);
    const size_t size = (size_t)width * (size_t)height;
    memset(image->pixels, 0, size * 4);
    M_TEXTURE texture = {
        .handle = m_NextHandle,
        .image = image,
        .indices = Mem_AllocZ(size),
    };
    Array_Append(&m_Textures, texture);
    return OK;
}

static M_TEXTURE *M_FindTexture(void *const handle)
{
    for (int32_t i = 0; i < m_Textures.count; i++) {
        if ((void *)m_Textures.items[i].handle == handle) {
            return &m_Textures.items[i];
        }
    }
    return nullptr;
}

static void M_Resolve(M_TEXTURE *const texture)
{
    const size_t size =
        (size_t)texture->image->width * (size_t)texture->image->height;
    for (size_t i = 0; i < size; i++) {
        const GFX_COLOR color = texture->palette[texture->indices[i]];
        uint8_t *const pixel = &texture->image->pixels[i * 4];
        pixel[0] = color.red;
        pixel[1] = color.green;
        pixel[2] = color.blue;
        pixel[3] = color.alpha;
    }
}

static void M_UploadIndices(
    void *const handle, const GFX_RECT rect, const uint8_t *const indices)
{
    M_TEXTURE *const texture = M_FindTexture(handle);
    const int32_t width = texture->image->width;
    for (int32_t y = 0; y < rect.height; y++) {
        const size_t row = (size_t)(rect.y + y) * (size_t)width + rect.x;
        const uint8_t *const source = &indices[(size_t)y * rect.width];
        memcpy(&texture->indices[row], source, (size_t)rect.width);
    }
    M_Resolve(texture);
}

static void M_UploadPalette(
    void *const handle, const int32_t first, const int32_t count,
    const GFX_COLOR *const colors)
{
    M_TEXTURE *const texture = M_FindTexture(handle);
    memcpy(&texture->palette[first], colors, (size_t)count * sizeof(*colors));
    M_Resolve(texture);
}

static void M_FreeTexture(void *const handle)
{
}

static void M_BeginPass(
    const GFX_PASS pass, const GFX_COLOR clear,
    const GFX_PASS_OUTPUT *const output, const GFX_KEEP keep)
{
    m_Pass = pass;
    m_Target = nullptr;
    if (pass == GFX_PASS_SCREEN) {
        Array_Clear(&m_Quads);
        Array_Clear(&m_Events);
        m_ScreenPreserved = keep != GFX_KEEP_NOTHING;
        m_ClearCount = 0;
    } else {
        Array_Clear(&m_Window);
        Array_Clear(&m_WindowViews);
    }
}

static void M_Draw(
    const GFX_PASS_VIEW *const views, const GFX_BATCH *const batches,
    const int32_t batch_count, const GFX_VERTEX *const vertices,
    const GFX_PASS_OBJECTS *const objects)
{
    const int32_t first_quad = m_Quads.count;
    for (int32_t i = 0; i < batch_count; i++) {
        const GFX_BATCH *const batch = &batches[i];
        for (int32_t first = batch->first; first < batch->first + batch->count;
             first += 4) {
            if (m_Pass == GFX_PASS_WINDOW) {
                Array_AppendSlice(&m_Window, &vertices[first], 4);
                Array_Append(&m_WindowViews, views[batch->view]);
                continue;
            }
            const GFX_QUAD_DRAW drawn = Gfx_GetQuadDraw(first / 4);
            GFX_RECORDED_QUAD quad = {
                .state = batch->state,
                .texture = batch->texture,
                .target = m_Target,
                .view = views[batch->view],
                .has_world = drawn.has_world,
                .world = drawn.world,
            };
            memcpy(quad.vertices, &vertices[first], sizeof(quad.vertices));
            Array_Append(&m_Quads, quad);
        }
    }
    if (m_Pass == GFX_PASS_SCREEN) {
        Array_Append(
            &m_Events,
            ((GFX_RECORDED_EVENT) {
                .kind = GFX_RECORDED_EVENT_DRAW,
                .target = m_Target,
                .first_quad = first_quad,
                .quad_count = m_Quads.count - first_quad,
            }));
    }
}

static void M_Clear(
    const uint32_t flags, const GFX_COLOR color,
    const GFX_PASS_VIEW *const view)
{
    if (m_Pass != GFX_PASS_SCREEN) {
        return;
    }
    m_ClearCount++;
    m_LastClear.flags = flags;
    m_LastClear.view = *view;
    Array_Append(
        &m_Events,
        ((GFX_RECORDED_EVENT) {
            .kind = GFX_RECORDED_EVENT_CLEAR,
            .target = m_Target,
            .first_quad = m_Quads.count,
            .flags = flags,
            .color = color,
            .view = *view,
        }));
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

void GfxRecorder_Start(void)
{
    Array_Create(&m_Quads, &g_HeapAllocator);
    Array_Create(&m_Events, &g_HeapAllocator);
    m_Target = nullptr;
    Array_Create(&m_Window, &g_HeapAllocator);
    Array_Create(&m_WindowViews, &g_HeapAllocator);
    Array_Create(&m_Textures, &g_HeapAllocator);
    m_Copies = 0;
    m_Reads = 0;
    m_ScreenPreserved = false;
    m_ClearCount = 0;
    if (!Result_Log(
            Gfx_InitBackend(&m_Backend, nullptr, 640, 480), LOG_LEVEL_ERROR)) {
        LOG_FATAL("Cannot start the graphics recorder");
    }
}

void GfxRecorder_Stop(void)
{
    Gfx_Shutdown();
    Array_Free(&m_Quads);
    Array_Free(&m_Events);
    Array_Free(&m_Window);
    Array_Free(&m_WindowViews);
    for (int32_t i = 0; i < m_Textures.count; i++) {
        Image_Free(m_Textures.items[i].image);
        Mem_Free(m_Textures.items[i].image);
        Mem_Free(m_Textures.items[i].indices);
    }
    Array_Free(&m_Textures);
    if (m_Screen.pixels != nullptr) {
        Image_Free(&m_Screen);
    }
}

const IMAGE *GfxRecorder_TextureImage(const GFX_TEXTURE *const texture)
{
    for (int32_t i = 0; i < m_Textures.count; i++) {
        if ((void *)m_Textures.items[i].handle
            == GfxTexture_GetHandle(texture)) {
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
    return Gfx_GetQuadId(index);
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

int32_t GfxRecorder_ClearCount(void)
{
    return m_ClearCount;
}

const GFX_RECORDED_CLEAR *GfxRecorder_LastClear(void)
{
    return m_ClearCount > 0 ? &m_LastClear : nullptr;
}

bool GfxRecorder_ScreenPreserved(void)
{
    return m_ScreenPreserved;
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

int32_t GfxRecorder_EventCount(void)
{
    return m_Events.count;
}

const GFX_RECORDED_EVENT *GfxRecorder_Event(const int32_t index)
{
    return Array_Get(&m_Events, index);
}
