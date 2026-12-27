#include "th095/anm/texture.h"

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

// Where an ANM's header holds the offset of its image, followed by whether
// it has one.
#define M_IMAGE_OFFSET_AT 0x30

static M_TEXTURE m_Textures[ANM_TEXTURE_COUNT];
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

// Reads the THTX image at reader into out, an image of at least its size
// that it creates, and sets *source to the image's format.
static RESULT M_ReadImage(
    READER *const reader, const int32_t min_width, const int32_t min_height,
    IMAGE *const out, ANM_TEXTURE_FORMAT *const source)
{
    Reader_Skip(reader, 6);
    *source = (ANM_TEXTURE_FORMAT)Reader_ReadI16(reader);
    const int32_t width = Reader_ReadI16(reader);
    const int32_t height = Reader_ReadI16(reader);
    Reader_Skip(reader, 4);
    MUST(Reader_Result(reader));
    FAIL_IF(
        *source < ANM_TEXTURE_RGBA8 || *source > ANM_TEXTURE_A4R4G4B4,
        "ANM image format %d is not supported", *source);
    FAIL_IF(width <= 0 || height <= 0, "Invalid ANM image dimensions");
    FAIL_IF(
        (uint64_t)width * (uint64_t)height * (uint64_t)M_PixelSize(*source)
            > Reader_Remaining(reader),
        "ANM image pixels run past the file");
    FAIL_IF(
        width > min_width && min_width > 0,
        "ANM image is larger than its texture");
    FAIL_IF(
        height > min_height && min_height > 0,
        "ANM image is larger than its texture");
    const int32_t image_width = min_width > 0 ? min_width : width;
    const int32_t image_height = min_height > 0 ? min_height : height;
    *out = Image_Create(image_width, image_height, &g_HeapAllocator);
    for (int32_t y = 0; y < height; y++) {
        uint8_t *const row = &out->pixels[(size_t)y * image_width * 4];
        for (int32_t x = 0; x < width; x++) {
            M_ReadPixel(reader, *source, &row[x * 4]);
        }
    }
    M_Quantize(out, *source);
    return OK;
}

static RESULT M_CreateTextureFromImage(
    const int32_t slot, READER *const reader, const ANM_TEXTURE_FORMAT format,
    const int32_t texture_width, const int32_t texture_height)
{
    ASSERT(slot >= 0 && slot < ANM_TEXTURE_COUNT);
    IMAGE image;
    ANM_TEXTURE_FORMAT source;
    MUST(M_ReadImage(reader, texture_width, texture_height, &image, &source));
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
    if (format == ANM_TEXTURE_RGBA8) {
        const int32_t count = width * height;
        for (int32_t i = 0; i < count; i++) {
            image.pixels[i * 4 + 3] = 0xff;
        }
    }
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

const IMAGE *Anm_GetTextureImage(const int32_t slot)
{
    ASSERT(slot >= 0 && slot < ANM_TEXTURE_COUNT);
    const M_TEXTURE *const texture = &m_Textures[slot];
    return texture->texture != nullptr ? &texture->image : nullptr;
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

void Anm_ClearTexture(const int32_t slot)
{
    ASSERT(slot >= 0 && slot < ANM_TEXTURE_COUNT);
    M_TEXTURE *const texture = &m_Textures[slot];
    if (texture->texture == nullptr) {
        return;
    }
    IMAGE *const image = &texture->image;
    memset(image->pixels, 0, (size_t)image->width * image->height * 4);
    const GFX_RECT whole = { 0, 0, image->width, image->height };
    GfxTexture_Upload(texture->texture, whole, image);
}

RESULT Anm_PasteImage(
    const int32_t slot, READER *const reader, const int32_t top)
{
    Reader_Seek(reader, M_IMAGE_OFFSET_AT);
    const uint32_t image_offset = Reader_ReadU32(reader);
    const bool has_image = Reader_ReadU8(reader) != 0;
    MUST(Reader_Result(reader));
    FAIL_IF(
        !has_image || image_offset >= Reader_Size(reader),
        "ANM file holds no image");
    Reader_Seek(reader, image_offset);
    IMAGE image;
    ANM_TEXTURE_FORMAT source;
    MUST(M_ReadImage(reader, 0, 0, &image, &source));
    const GFX_RECT rectangle = { 0, top, image.width, image.height };
    const RESULT result = Anm_UpdateTexture(slot, rectangle, &image);
    Image_Free(&image);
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
