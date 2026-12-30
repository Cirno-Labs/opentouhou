#include "core/gfx/texture.h"

#include "core/base/assert.h"
#include "core/base/memory.h"
#include "core/gfx/backend.h"
#include "core/gfx/draw.h"

struct GFX_TEXTURE {
    int32_t width;
    int32_t height;
    bool indexed;
    bool target;
    void *handle; // the backend's, nullptr without a backend
    GFX_TEXTURE *next;
};

static GFX_TEXTURE *m_Textures;

static void M_Unlink(GFX_TEXTURE *const texture)
{
    GFX_TEXTURE **link = &m_Textures;
    while (*link != nullptr && *link != texture) {
        link = &(*link)->next;
    }
    if (*link != nullptr) {
        *link = texture->next;
    }
}

RESULT GfxTexture_Create(const IMAGE *const image, GFX_TEXTURE **const out)
{
    const GFX_BACKEND *const backend = Gfx_GetBackend();
    *out = nullptr;
    FAIL_IF(
        image == nullptr || image->pixels == nullptr || image->width <= 0
            || image->height <= 0,
        "Invalid texture image");
    GFX_TEXTURE *const texture = Mem_AllocZ(sizeof(*texture));
    texture->width = image->width;
    texture->height = image->height;
    if (backend != nullptr) {
        const RESULT result = backend->create_texture(
            image->width, image->height, image->pixels, &texture->handle);
        if (!IS_OK(result)) {
            Mem_Free(texture);
            return result;
        }
    }
    texture->next = m_Textures;
    m_Textures = texture;
    *out = texture;
    return OK;
}

RESULT GfxTexture_CreateTarget(
    const int32_t width, const int32_t height, const GFX_TARGET_FORMAT format,
    GFX_TEXTURE **const out)
{
    *out = nullptr;
    FAIL_IF(width <= 0 || height <= 0, "Invalid target size");
    FAIL_IF(
        format != GFX_TARGET_FORMAT_RGB8 && format != GFX_TARGET_FORMAT_RGB565,
        "Invalid target format");
    const GFX_BACKEND *const backend = Gfx_GetBackend();
    GFX_TEXTURE *const texture = Mem_AllocZ(sizeof(*texture));
    texture->width = width;
    texture->height = height;
    texture->target = true;
    if (backend != nullptr) {
        if (backend->create_target == nullptr) {
            Mem_Free(texture);
            return FAIL("Render targets are not supported by this backend");
        }
        const RESULT result =
            backend->create_target(width, height, format, &texture->handle);
        if (!IS_OK(result)) {
            Mem_Free(texture);
            return result;
        }
    }
    texture->next = m_Textures;
    m_Textures = texture;
    *out = texture;
    return OK;
}

bool GfxTexture_IsTarget(const GFX_TEXTURE *const texture)
{
    return texture != nullptr && texture->target;
}

RESULT GfxTexture_ReadTarget(
    GFX_TEXTURE *const texture, const ALLOCATOR *const allocator,
    IMAGE *const out)
{
    const GFX_BACKEND *const backend = Gfx_GetBackend();
    Image_Free(out);
    FAIL_IF(!GfxTexture_IsTarget(texture), "Texture is not a render target");
    FAIL_IF(
        texture->handle == nullptr || backend == nullptr
            || backend->read_target == nullptr,
        "Render target keeps no pixels");
    Gfx_Flush();
    return backend->read_target(texture->handle, allocator, out);
}

RESULT GfxTexture_CreateIndexed(
    const int32_t width, const int32_t height, GFX_TEXTURE **const out)
{
    const GFX_BACKEND *const backend = Gfx_GetBackend();
    *out = nullptr;
    FAIL_IF(width <= 0 || height <= 0, "Invalid texture size");
    GFX_TEXTURE *const texture = Mem_AllocZ(sizeof(*texture));
    texture->width = width;
    texture->height = height;
    texture->indexed = true;
    if (backend != nullptr) {
        if (backend->create_indexed == nullptr) {
            Mem_Free(texture);
            return FAIL("Indexed textures are not supported by this backend");
        }
        const RESULT result =
            backend->create_indexed(width, height, &texture->handle);
        if (!IS_OK(result)) {
            Mem_Free(texture);
            return result;
        }
    }
    texture->next = m_Textures;
    m_Textures = texture;
    *out = texture;
    return OK;
}

void GfxTexture_UploadIndices(
    GFX_TEXTURE *const texture, const GFX_RECT rect,
    const uint8_t *const indices)
{
    ASSERT(texture->indexed && indices != nullptr);
    ASSERT(
        rect.x >= 0 && rect.y >= 0 && rect.width >= 0 && rect.height >= 0
        && (int64_t)rect.x + rect.width <= texture->width
        && (int64_t)rect.y + rect.height <= texture->height);
    if (texture->handle == nullptr || rect.width == 0 || rect.height == 0) {
        return;
    }
    Gfx_UploadIndices(texture, rect, indices);
}

void GfxTexture_UploadPalette(
    GFX_TEXTURE *const texture, const int32_t first, const int32_t count,
    const GFX_COLOR *const colors)
{
    ASSERT(texture->indexed && colors != nullptr);
    ASSERT(first >= 0 && count >= 0 && (int64_t)first + count <= 256);
    if (texture->handle == nullptr || count == 0) {
        return;
    }
    Gfx_UploadPalette(texture, first, count, colors);
}

RESULT GfxTexture_CreateEmpty(
    const int32_t width, const int32_t height, GFX_TEXTURE **const out)
{
    const GFX_BACKEND *const backend = Gfx_GetBackend();
    *out = nullptr;
    FAIL_IF(width <= 0 || height <= 0, "Invalid texture size");
    GFX_TEXTURE *const texture = Mem_AllocZ(sizeof(*texture));
    texture->width = width;
    texture->height = height;
    if (backend != nullptr) {
        const RESULT result =
            backend->create_texture(width, height, nullptr, &texture->handle);
        if (!IS_OK(result)) {
            Mem_Free(texture);
            return result;
        }
    }
    texture->next = m_Textures;
    m_Textures = texture;
    *out = texture;
    return OK;
}

int32_t GfxTexture_GetWidth(const GFX_TEXTURE *const texture)
{
    return texture->width;
}

int32_t GfxTexture_GetHeight(const GFX_TEXTURE *const texture)
{
    return texture->height;
}

void *GfxTexture_GetHandle(const GFX_TEXTURE *const texture)
{
    return texture->handle;
}

void GfxTexture_Upload(
    GFX_TEXTURE *const texture, const GFX_RECT rect, const IMAGE *const image)
{
    ASSERT(!texture->indexed);
    ASSERT(
        rect.x >= 0 && rect.y >= 0 && rect.width == image->width
        && rect.height == image->height
        && (int64_t)rect.x + rect.width <= texture->width
        && (int64_t)rect.y + rect.height <= texture->height);
    if (texture->handle == nullptr || rect.width <= 0 || rect.height <= 0) {
        return;
    }
    Gfx_UploadTexture(texture, rect, image);
}

void GfxTexture_Destroy(GFX_TEXTURE *const texture)
{
    const GFX_BACKEND *const backend = Gfx_GetBackend();
    if (texture == nullptr) {
        return;
    }
    M_Unlink(texture);
    if (backend == nullptr) {
        Mem_Free(texture);
        return;
    }
    Gfx_RetireTexture(texture, texture->handle);
}

void GfxTexture_DestroyHandles(const GFX_BACKEND *const backend)
{
    for (GFX_TEXTURE *at = m_Textures; at != nullptr; at = at->next) {
        if (at->handle != nullptr) {
            backend->free_texture(at->handle);
            at->handle = nullptr;
        }
    }
}
