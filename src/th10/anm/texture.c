#include "th10/anm/texture.h"

#include "core/base/assert.h"
#include "core/host.h"
#include "core/vfs.h"

#include <string.h>

typedef struct {
    GFX_TEXTURE *texture;
    IMAGE image;
    ANM_TEXTURE_FORMAT format;
    bool own_alpha; // the image file has pixels that are not opaque
} M_TEXTURE;

typedef struct {
    int32_t slot; // -1 while no copy is pending
    GFX_RECT source;
    GFX_RECT dest;
    IMAGE screen; // source as Anm_ReadScreenCopy read it, or empty
} M_PENDING_COPY;

static M_TEXTURE m_Textures[ANM_TEXTURE_COUNT];
static GFX_TEXTURE *m_Surfaces[ANM_SURFACE_COUNT];
static M_PENDING_COPY m_PendingCopy = { .slot = -1 };

static IMAGE_DEPTH M_Depth(const ANM_TEXTURE_FORMAT format)
{
    switch (format) {
    case ANM_TEXTURE_A1R5G5B5:
        return IMAGE_DEPTH_A1R5G5B5;
    case ANM_TEXTURE_A4R4G4B4:
        return IMAGE_DEPTH_A4R4G4B4;
    case ANM_TEXTURE_R5G6B5:
        return IMAGE_DEPTH_R5G6B5;
    case ANM_TEXTURE_RGB8:
        return IMAGE_DEPTH_RGB8;
    default:
        return IMAGE_DEPTH_RGBA8;
    }
}

static void M_Quantize(IMAGE *const image, const ANM_TEXTURE_FORMAT format)
{
    Image_Quantize(image, M_Depth(format));
}

// Decodes the image at path into out. An image without pixels of its own
// that are not opaque takes color_key, unless it is 0; own_alpha tells
// which.
static RESULT M_Decode(
    const char *const path, const uint32_t color_key, IMAGE *const out,
    bool *const own_alpha)
{
    READER reader;
    MUST(Vfs_Open(Host_GetFiles(), path, VFS_IN_MEMORY, &reader));
    const RESULT result = Image_Decode(&reader, &g_HeapAllocator, out);
    Reader_Close(&reader);
    MUST(result);
    *own_alpha = !Image_IsOpaque(out);
    if (color_key != 0 && !*own_alpha) {
        Image_ColorKey(out, color_key & 0xffffff);
    }
    return OK;
}

static RESULT M_Store(
    const int32_t slot, IMAGE *const image, const ANM_TEXTURE_FORMAT format)
{
    GFX_TEXTURE *texture = nullptr;
    const RESULT result = GfxTexture_Create(image, &texture);
    if (!IS_OK(result)) {
        Image_Free(image);
        return result;
    }
    Anm_FreeTexture(slot);
    m_Textures[slot] =
        (M_TEXTURE) { .texture = texture, .image = *image, .format = format };
    return OK;
}

static int32_t M_PixelSize(const ANM_TEXTURE_FORMAT format)
{
    switch (format) {
    case ANM_TEXTURE_RGBA8:
        return 4;
    case ANM_TEXTURE_RGB8:
        return 3;
    default:
        return 2;
    }
}

static uint8_t M_Expand(const uint32_t value, const int32_t bits)
{
    return (uint8_t)((value << (8 - bits)) | (value >> (bits * 2 - 8)));
}

static void M_ReadPixel(
    READER *const reader, const ANM_TEXTURE_FORMAT format, uint8_t *const pixel)
{
    uint32_t value;
    switch (format) {
    case ANM_TEXTURE_RGBA8:
    case ANM_TEXTURE_RGB8:
        pixel[2] = Reader_ReadU8(reader);
        pixel[1] = Reader_ReadU8(reader);
        pixel[0] = Reader_ReadU8(reader);
        pixel[3] = format == ANM_TEXTURE_RGBA8 ? Reader_ReadU8(reader) : 255;
        break;
    case ANM_TEXTURE_A1R5G5B5:
        value = Reader_ReadU16(reader);
        pixel[0] = M_Expand(value >> 10 & 0x1f, 5);
        pixel[1] = M_Expand(value >> 5 & 0x1f, 5);
        pixel[2] = M_Expand(value & 0x1f, 5);
        pixel[3] = (uint8_t)((value >> 15) * 255);
        break;
    case ANM_TEXTURE_R5G6B5:
        value = Reader_ReadU16(reader);
        pixel[0] = M_Expand(value >> 11, 5);
        pixel[1] = M_Expand(value >> 5 & 0x3f, 6);
        pixel[2] = M_Expand(value & 0x1f, 5);
        pixel[3] = 255;
        break;
    default:
        value = Reader_ReadU16(reader);
        pixel[0] = (uint8_t)((value >> 8 & 0xf) * 17);
        pixel[1] = (uint8_t)((value >> 4 & 0xf) * 17);
        pixel[2] = (uint8_t)((value & 0xf) * 17);
        pixel[3] = (uint8_t)((value >> 12) * 17);
        break;
    }
}

static RESULT M_ReadName(
    READER *const reader, const uint32_t offset, const char **const name)
{
    FAIL_IF(
        offset >= Reader_Size(reader), "ANM image name is outside the file");
    Reader_Seek(reader, offset);
    *name = Reader_Borrow(reader, Reader_Remaining(reader));
    FAIL_IF(
        *name == nullptr
            || memchr(*name, '\0', Reader_Size(reader) - offset) == nullptr,
        "Unterminated ANM image name");
    return OK;
}

// Creates texture slot at the ANM's width and height and reads the image
// at reader into its top left corner: an image smaller than the texture
// leaves the rest of it blank.
static RESULT M_CreateTextureFromImage(
    const int32_t slot, READER *const reader, const ANM_TEXTURE_FORMAT format,
    const int32_t texture_width, const int32_t texture_height)
{
    ASSERT(slot >= 0 && slot < ANM_TEXTURE_COUNT);
    Reader_Skip(reader, 6);
    const ANM_TEXTURE_FORMAT source =
        (ANM_TEXTURE_FORMAT)Reader_ReadI16(reader);
    const int32_t width = Reader_ReadI16(reader);
    const int32_t height = Reader_ReadI16(reader);
    Reader_Skip(reader, 4);
    MUST(Reader_Result(reader));
    FAIL_IF(
        source < ANM_TEXTURE_RGBA8 || source > ANM_TEXTURE_A4R4G4B4,
        "ANM image format %d is not supported", source);
    FAIL_IF(width <= 0 || height <= 0, "Invalid ANM image dimensions");
    FAIL_IF(
        (uint64_t)width * (uint64_t)height * (uint64_t)M_PixelSize(source)
            > Reader_Remaining(reader),
        "ANM image pixels run past the file");
    FAIL_IF(
        width > texture_width || height > texture_height,
        "ANM image is larger than its texture");
    IMAGE image = Image_Create(texture_width, texture_height, &g_HeapAllocator);
    for (int32_t y = 0; y < height; y++) {
        uint8_t *const row = &image.pixels[(size_t)y * texture_width * 4];
        for (int32_t x = 0; x < width; x++) {
            M_ReadPixel(reader, source, &row[x * 4]);
        }
    }
    M_Quantize(&image, source);
    M_Quantize(&image, format);
    return M_Store(
        slot, &image, format == ANM_TEXTURE_DEFAULT ? source : format);
}

RESULT Anm_LoadTexture(
    const int32_t slot, const char *const path, const ANM_TEXTURE_FORMAT format,
    const uint32_t color_key)
{
    ASSERT(slot >= 0 && slot < ANM_TEXTURE_COUNT);
    IMAGE image;
    bool own_alpha;
    MUST(M_Decode(path, color_key, &image, &own_alpha));
    M_Quantize(&image, format);
    MUST(M_Store(slot, &image, format));
    m_Textures[slot].own_alpha = own_alpha;
    return OK;
}

RESULT Anm_CreateTexture(
    const int32_t slot, const int32_t width, const int32_t height,
    const ANM_TEXTURE_FORMAT format)
{
    ASSERT(slot >= 0 && slot < ANM_TEXTURE_COUNT);
    FAIL_IF(
        width <= 0 || height <= 0 || width > 16384 || height > 16384,
        "Invalid ANM texture dimensions");
    IMAGE image = Image_Create(width, height, &g_HeapAllocator);
    M_Quantize(&image, format);
    return M_Store(slot, &image, format);
}

void Anm_FreeTexture(const int32_t slot)
{
    ASSERT(slot >= 0 && slot < ANM_TEXTURE_COUNT);
    M_TEXTURE *const texture = &m_Textures[slot];
    GfxTexture_Destroy(texture->texture);
    if (texture->image.pixels != nullptr) {
        Image_Free(&texture->image);
    }
    *texture = (M_TEXTURE) {};
}

GFX_TEXTURE *Anm_GetTexture(const int32_t slot)
{
    ASSERT(slot >= 0 && slot < ANM_TEXTURE_COUNT);
    return m_Textures[slot].texture;
}

IMAGE_DEPTH Anm_GetTextureDepth(const int32_t slot)
{
    ASSERT(slot >= 0 && slot < ANM_TEXTURE_COUNT);
    return M_Depth(m_Textures[slot].format);
}

RESULT Anm_UpdateTexture(
    const int32_t slot, const GFX_RECT rectangle, const IMAGE *const image)
{
    ASSERT(slot >= 0 && slot < ANM_TEXTURE_COUNT);
    FAIL_IF(m_Textures[slot].texture == nullptr, "ANM texture is not loaded");
    M_TEXTURE *const texture = &m_Textures[slot];
    FAIL_IF(
        image == nullptr || image->pixels == nullptr
            || image->width != rectangle.width
            || image->height != rectangle.height || rectangle.x < 0
            || rectangle.y < 0 || rectangle.width <= 0 || rectangle.height <= 0
            || (int64_t)rectangle.x + rectangle.width > texture->image.width
            || (int64_t)rectangle.y + rectangle.height > texture->image.height,
        "Invalid ANM texture update rectangle");
    IMAGE pixels;
    MUST(Image_Crop(
        image, 0, 0, image->width, image->height, &g_HeapAllocator, &pixels));
    M_Quantize(&pixels, texture->format);
    GfxTexture_Upload(texture->texture, rectangle, &pixels);
    const RESULT result =
        Image_Paste(&texture->image, rectangle.x, rectangle.y, &pixels);
    Image_Free(&pixels);
    return result;
}

RESULT Anm_CopyTextureRect(
    const int32_t dest_slot, const GFX_RECT dest, const int32_t source_slot,
    const GFX_RECT source)
{
    ASSERT(dest_slot >= 0 && dest_slot < ANM_TEXTURE_COUNT);
    ASSERT(source_slot >= 0 && source_slot < ANM_TEXTURE_COUNT);
    const M_TEXTURE *const from = &m_Textures[source_slot];
    if (m_Textures[dest_slot].texture == nullptr || from->texture == nullptr) {
        return OK;
    }
    FAIL_IF(
        source.x < 0 || source.y < 0 || source.width <= 0 || source.height <= 0
            || (int64_t)source.x + source.width > from->image.width
            || (int64_t)source.y + source.height > from->image.height
            || dest.width <= 0 || dest.height <= 0,
        "Invalid ANM texture copy rectangle");
    IMAGE pixels;
    MUST(Image_Crop(
        &from->image, source.x, source.y, source.width, source.height,
        &g_HeapAllocator, &pixels));
    if (source.width != dest.width || source.height != dest.height) {
        Image_Resize(&pixels, dest.width, dest.height);
    }
    const RESULT result = Anm_UpdateTexture(dest_slot, dest, &pixels);
    Image_Free(&pixels);
    return result;
}

bool Anm_RequestScreenCopy(
    const int32_t slot, const GFX_RECT source, const GFX_RECT dest)
{
    ASSERT(slot >= 0 && slot < ANM_TEXTURE_COUNT);
    if (m_PendingCopy.slot >= 0) {
        return false;
    }
    m_PendingCopy =
        (M_PENDING_COPY) { .slot = slot, .source = source, .dest = dest };
    return true;
}

bool Anm_HasScreenCopy(void)
{
    return m_PendingCopy.slot >= 0;
}

// Scales source to width x height as D3DX's point filter does: each pixel
// takes the source pixel at its scaled top left corner.
static IMAGE M_PointResize(
    const IMAGE *const source, const int32_t width, const int32_t height)
{
    IMAGE image = Image_Create(width, height, source->allocator);
    for (int32_t y = 0; y < height; y++) {
        const int32_t from_y = (int32_t)((int64_t)y * source->height / height);
        for (int32_t x = 0; x < width; x++) {
            const int32_t from_x =
                (int32_t)((int64_t)x * source->width / width);
            const size_t from = (size_t)from_y * source->width + from_x;
            const size_t to = (size_t)y * width + x;
            memcpy(&image.pixels[to * 4], &source->pixels[from * 4], 4);
        }
    }
    return image;
}

RESULT Anm_ReadScreenCopy(void)
{
    if (m_PendingCopy.slot < 0 || m_PendingCopy.screen.pixels != nullptr) {
        return OK;
    }
    return Gfx_ReadScreenRect(
        m_PendingCopy.source, &g_HeapAllocator, &m_PendingCopy.screen);
}

RESULT Anm_MakeScreenCopy(void)
{
    M_PENDING_COPY copy = m_PendingCopy;
    memset(&m_PendingCopy, 0, sizeof(m_PendingCopy));
    m_PendingCopy.slot = -1;
    if (copy.slot < 0 || copy.screen.pixels == nullptr
        || m_Textures[copy.slot].texture == nullptr) {
        Image_Free(&copy.screen);
        return OK;
    }
    if (copy.dest.width <= 0 || copy.dest.height <= 0) {
        Image_Free(&copy.screen);
        return FAIL("Invalid screen copy rectangle");
    }
    IMAGE pixels =
        M_PointResize(&copy.screen, copy.dest.width, copy.dest.height);
    Image_Free(&copy.screen);
    Image_Quantize(&pixels, Anm_GetTextureDepth(copy.slot));
    const RESULT result = Anm_UpdateTexture(copy.slot, copy.dest, &pixels);
    Image_Free(&pixels);
    return result;
}

RESULT Anm_ReadTexture(READER *const reader, const int32_t slot)
{
    Reader_Seek(reader, 12);
    const int32_t width = Reader_ReadI32(reader);
    const int32_t height = Reader_ReadI32(reader);
    const ANM_TEXTURE_FORMAT format =
        (ANM_TEXTURE_FORMAT)Reader_ReadI32(reader);
    const uint32_t color_key = Reader_ReadU32(reader);
    const uint32_t name_offset = Reader_ReadU32(reader);
    Reader_Skip(reader, 16);
    const uint32_t image_offset = Reader_ReadU32(reader);
    const bool has_image = Reader_ReadU8(reader) != 0;
    MUST(Reader_Result(reader));
    FAIL_IF(
        format < ANM_TEXTURE_DEFAULT || format > ANM_TEXTURE_A4R4G4B4,
        "ANM texture format %d is not supported", format);
    const char *name = nullptr;
    if (name_offset != 0) {
        MUST(M_ReadName(reader, name_offset, &name));
    }
    if (has_image) {
        FAIL_IF(
            image_offset >= Reader_Size(reader),
            "ANM image is outside the file");
        Reader_Seek(reader, image_offset);
        return M_CreateTextureFromImage(slot, reader, format, width, height);
    }
    FAIL_IF(name == nullptr, "ANM names no image");
    if (name[0] == '@') {
        MUST(Anm_CreateTexture(slot, width, height, format));
    } else {
        MUST(Anm_LoadTexture(slot, name, format, color_key));
    }
    return OK;
}

RESULT Anm_LoadSurface(const int32_t surface, const char *const path)
{
    ASSERT(surface >= 0 && surface < ANM_SURFACE_COUNT);
    IMAGE image;
    bool own_alpha;
    MUST(M_Decode(path, 0, &image, &own_alpha));
    GFX_TEXTURE *texture = nullptr;
    const RESULT result = GfxTexture_Create(&image, &texture);
    Image_Free(&image);
    MUST(result);
    Anm_FreeSurface(surface);
    m_Surfaces[surface] = texture;
    return OK;
}

void Anm_FreeSurface(const int32_t surface)
{
    ASSERT(surface >= 0 && surface < ANM_SURFACE_COUNT);
    GfxTexture_Destroy(m_Surfaces[surface]);
    m_Surfaces[surface] = nullptr;
}

void Anm_CopySurfaceRectToBackBuffer(
    const int32_t surface, const int32_t x, const int32_t y,
    const GFX_RECT rectangle)
{
    ASSERT(surface >= 0 && surface < ANM_SURFACE_COUNT);
    GFX_TEXTURE *const texture = m_Surfaces[surface];
    if (texture == nullptr) {
        return;
    }
    const float width = (float)GfxTexture_GetWidth(texture);
    const float height = (float)GfxTexture_GetHeight(texture);
    const float u0 = (float)rectangle.x / width;
    const float v0 = (float)rectangle.y / height;
    const float u1 = (float)(rectangle.x + rectangle.width) / width;
    const float v1 = (float)(rectangle.y + rectangle.height) / height;
    const float x0 = (float)x;
    const float y0 = (float)y;
    const float x1 = (float)(x + rectangle.width);
    const float y1 = (float)(y + rectangle.height);
    const GFX_COLOR white = { 255, 255, 255, 255 };
    const GFX_VERTEX vertices[4] = {
        { { x0, y0, 0.0f }, white, { u0, v0 } },
        { { x1, y0, 0.0f }, white, { u1, v0 } },
        { { x1, y1, 0.0f }, white, { u1, v1 } },
        { { x0, y1, 0.0f }, white, { u0, v1 } },
    };
    const GFX_VIEW view = GfxView_GetScreen();
    Gfx_SetView(&view);
    Gfx_DrawQuad(&(GFX_STATE) {}, texture, vertices, 0);
}

void Anm_CopySurfaceToBackBuffer(
    const int32_t surface, const int32_t left, const int32_t top,
    const int32_t x, const int32_t y)
{
    ASSERT(surface >= 0 && surface < ANM_SURFACE_COUNT);
    if (m_Surfaces[surface] != nullptr) {
        Anm_CopySurfaceRectToBackBuffer(
            surface, x, y,
            (GFX_RECT) {
                left,
                top,
                GfxTexture_GetWidth(m_Surfaces[surface]) - left,
                GfxTexture_GetHeight(m_Surfaces[surface]) - top,
            });
    }
}
