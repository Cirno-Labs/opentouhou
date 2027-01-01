#include "th11/anm/texture.h"

#include "th11/settings.h"

#include "core/base/array.h"
#include "core/base/assert.h"
#include "core/host.h"
#include "core/image.h"
#include "core/vfs.h"

#include <string.h>

#define M_SCREEN_COPY_COUNT 4
// The game's logical screen, which @R render targets cover whatever the
// window size.
#define M_SCREEN_WIDTH 640
#define M_SCREEN_HEIGHT 480

typedef struct {
    GFX_TEXTURE *texture;
    IMAGE image;
    IMAGE_DEPTH depth;
} M_TEXTURE;

typedef ARRAY(M_TEXTURE) M_TEXTURE_ARRAY;

typedef struct {
    int32_t slot;
    GFX_RECT source;
    GFX_RECT destination;
} M_SCREEN_COPY;

static const uint8_t m_SurfaceDitherRanks[4][4] = {
    { 0, 8, 2, 10 },
    { 12, 4, 14, 6 },
    { 3, 11, 1, 9 },
    { 15, 7, 13, 5 },
};

static M_TEXTURE_ARRAY m_Textures;
static M_SCREEN_COPY m_ScreenCopies[M_SCREEN_COPY_COUNT];
static int32_t m_ScreenCopyCount;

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

static ANM_TEXTURE_FORMAT M_Format(const ANM_TEXTURE_FORMAT format)
{
    if (g_Settings->color == SETTINGS_COLOR_16) {
        if (format == ANM_TEXTURE_DEFAULT || format == ANM_TEXTURE_RGBA8) {
            return ANM_TEXTURE_A4R4G4B4;
        }
        if (format == ANM_TEXTURE_RGB8) {
            return ANM_TEXTURE_R5G6B5;
        }
    }
    return format;
}

static void M_FixTransparent(
    IMAGE *const image, const ANM_TEXTURE_FORMAT format)
{
    const int32_t shift = format == ANM_TEXTURE_A1R5G5B5 //
        ? 3
        : format == ANM_TEXTURE_A4R4G4B4 //
            ? 4
            : 0;
    if (format == ANM_TEXTURE_R5G6B5 || format == ANM_TEXTURE_RGB8) {
        return;
    }
    for (int32_t y = 0; y < image->height; y++) {
        for (int32_t x = 0; x < image->width; x++) {
            uint8_t *const pixel =
                &image->pixels[((size_t)y * image->width + x) * 4];
            if (pixel[3] != 0) {
                continue;
            }
            const int32_t positions[4][2] = {
                { x - 1, y },
                { x + 1, y },
                { x, y - 1 },
                { x, y + 1 },
            };
            uint32_t sums[3] = {};
            uint32_t count = 0;
            for (int32_t i = 0; i < 4; i++) {
                const int32_t nx = positions[i][0];
                const int32_t ny = positions[i][1];
                if (nx < 0 || nx >= image->width || ny < 0
                    || ny >= image->height) {
                    continue;
                }
                const uint8_t *const neighbor =
                    &image->pixels[((size_t)ny * image->width + nx) * 4];
                if (neighbor[3] == 0) {
                    continue;
                }
                for (int32_t channel = 0; channel < 3; channel++) {
                    sums[channel] += neighbor[channel] >> shift;
                }
                count++;
            }
            for (int32_t channel = 0; channel < 3; channel++) {
                const uint32_t value =
                    count > 1 ? sums[channel] / count : sums[channel];
                pixel[channel] = shift == 3 //
                    ? M_Expand(value, 5)
                    : shift == 4 //
                        ? (uint8_t)(value * 17)
                        : (uint8_t)value;
            }
        }
    }
}

static void M_EnsureSlot(const int32_t slot)
{
    if (m_Textures.allocator == nullptr) {
        Array_Create(&m_Textures, &g_HeapAllocator);
    }
    if (slot >= m_Textures.count) {
        const int32_t count = slot + 1;
        Array_EnsureCapacity(&m_Textures, count);
        memset(
            &m_Textures.items[m_Textures.count], 0,
            (size_t)(count - m_Textures.count) * sizeof(M_TEXTURE));
        m_Textures.count = count;
    }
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
    M_EnsureSlot(slot);
    m_Textures.items[slot].texture = texture;
    m_Textures.items[slot].image = *image;
    m_Textures.items[slot].depth = M_Depth(format);
    return OK;
}

static RESULT M_CreateTarget(
    const int32_t slot, const int32_t width, const int32_t height)
{
    const bool rgb565 = g_Settings->color == SETTINGS_COLOR_16;
    GFX_TEXTURE *texture = nullptr;
    MUST(GfxTexture_CreateTarget(
        width, height,
        rgb565 ? GFX_TARGET_FORMAT_RGB565 : GFX_TARGET_FORMAT_RGB8, &texture));
    Anm_FreeTexture(slot);
    M_EnsureSlot(slot);
    m_Textures.items[slot].texture = texture;
    m_Textures.items[slot].depth =
        rgb565 ? IMAGE_DEPTH_R5G6B5 : IMAGE_DEPTH_RGB8;
    return OK;
}

static RESULT M_ReadName(
    READER *const reader, const uint32_t offset, const char **const name)
{
    FAIL_IF(
        offset < 0x40 || offset >= Reader_Size(reader),
        "ANM image name is outside the chunk");
    Reader_Seek(reader, offset);
    *name = Reader_Borrow(reader, Reader_Remaining(reader));
    FAIL_IF(
        *name == nullptr
            || memchr(*name, '\0', Reader_Size(reader) - offset) == nullptr,
        "unterminated ANM image name");
    return OK;
}

static RESULT M_ReadEmbedded(
    READER *const reader, const int32_t slot, const ANM_TEXTURE_FORMAT format,
    const int32_t texture_width, const int32_t texture_height)
{
    uint8_t magic[4];
    Reader_ReadBytes(reader, magic, sizeof(magic));
    Reader_Skip(reader, 2);
    const ANM_TEXTURE_FORMAT source =
        (ANM_TEXTURE_FORMAT)Reader_ReadI16(reader);
    const int32_t width = Reader_ReadI16(reader);
    const int32_t height = Reader_ReadI16(reader);
    const uint32_t size = Reader_ReadU32(reader);
    MUST(Reader_Result(reader));
    FAIL_IF(memcmp(magic, "THTX", 4) != 0, "bad ANM image magic");
    FAIL_IF(
        source < ANM_TEXTURE_RGBA8 || source > ANM_TEXTURE_A4R4G4B4,
        "unsupported ANM image format %d", source);
    FAIL_IF(
        width <= 0 || height <= 0 || width > texture_width
            || height > texture_height,
        "invalid ANM image dimensions");
    const uint64_t pixels_size = (uint64_t)width * height * M_PixelSize(source);
    FAIL_IF(
        pixels_size > size || size > Reader_Remaining(reader),
        "ANM image pixels run past the chunk");
    IMAGE image = Image_Create(texture_width, texture_height, &g_HeapAllocator);
    for (int32_t y = 0; y < height; y++) {
        uint8_t *const row = &image.pixels[(size_t)y * texture_width * 4];
        for (int32_t x = 0; x < width; x++) {
            M_ReadPixel(reader, source, &row[x * 4]);
        }
    }
    M_Quantize(&image, source);
    M_Quantize(&image, format);
    return M_Store(slot, &image, format);
}

static RESULT M_ReadExternal(
    const char *const name, const int32_t slot, const ANM_TEXTURE_FORMAT format,
    const int32_t width, const int32_t height, const int32_t offset_x,
    const int32_t offset_y)
{
    READER reader;
    MUST(Vfs_Open(Host_GetFiles(), name, VFS_IN_MEMORY, &reader));
    IMAGE source;
    const RESULT decoded = Image_Decode(&reader, &g_HeapAllocator, &source);
    Reader_Close(&reader);
    MUST(decoded);
    M_Quantize(&source, format);
    if (source.width == width && source.height == height) {
        M_FixTransparent(&source, format);
        return M_Store(slot, &source, format);
    }
    if (offset_x < 0 || offset_y < 0 || offset_x >= source.width
        || offset_y >= source.height) {
        Image_Free(&source);
        return FAIL("ANM image offsets are outside the source");
    }
    const int32_t copy_width =
        source.width - offset_x < width ? source.width - offset_x : width;
    const int32_t copy_height =
        source.height - offset_y < height ? source.height - offset_y : height;
    IMAGE cropped;
    const RESULT result = Image_Crop(
        &source, offset_x, offset_y, copy_width, copy_height, &g_HeapAllocator,
        &cropped);
    Image_Free(&source);
    MUST(result);
    IMAGE image = Image_Create(width, height, &g_HeapAllocator);
    const RESULT pasted = Image_Paste(&image, 0, 0, &cropped);
    Image_Free(&cropped);
    if (!IS_OK(pasted)) {
        Image_Free(&image);
        return pasted;
    }
    M_Quantize(&image, format);
    M_FixTransparent(&image, format);
    return M_Store(slot, &image, format);
}

static RESULT M_ReadTextureImage(const int32_t slot, IMAGE *const out)
{
    GFX_TEXTURE *const texture = Anm_GetTexture(slot);
    FAIL_IF(texture == nullptr, "ANM texture is not loaded");
    if (GfxTexture_IsTarget(texture)) {
        return GfxTexture_ReadTarget(texture, &g_HeapAllocator, out);
    }
    const IMAGE *const image = &m_Textures.items[slot].image;
    return Image_Crop(
        image, 0, 0, image->width, image->height, &g_HeapAllocator, out);
}

// Scales as D3DX's point filter does: each destination pixel takes the
// source pixel at the floor of its scaled position. swscale's point
// filter centres the sample, so it picks other pixels.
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

static RESULT M_CopyScreen(const M_SCREEN_COPY *const copy)
{
    if (Anm_GetTexture(copy->slot) == nullptr) {
        return OK;
    }
    FAIL_IF(
        copy->destination.width <= 0 || copy->destination.height <= 0,
        "Invalid screen copy destination");
    IMAGE pixels = {};
    MUST(Gfx_ReadScreenRect(copy->source, &g_HeapAllocator, &pixels));
    IMAGE scaled = M_PointResize(
        &pixels, copy->destination.width, copy->destination.height);
    Image_Free(&pixels);
    const RESULT result =
        Anm_UpdateTexture(copy->slot, copy->destination, &scaled);
    Image_Free(&scaled);
    return result;
}

RESULT Anm_ReadTexture(READER *const reader, const int32_t slot)
{
    ASSERT(slot >= 0);
    Reader_Seek(reader, 10);
    int32_t width = Reader_ReadU16(reader);
    int32_t height = Reader_ReadU16(reader);
    const ANM_TEXTURE_FORMAT source_format =
        (ANM_TEXTURE_FORMAT)Reader_ReadU16(reader);
    const uint32_t name_offset = Reader_ReadU32(reader);
    const int32_t offset_x = Reader_ReadI16(reader);
    const int32_t offset_y = Reader_ReadI16(reader);
    Reader_Skip(reader, 4);
    const uint32_t image_offset = Reader_ReadU32(reader);
    const bool has_image = Reader_ReadU8(reader) != 0;
    MUST(Reader_Result(reader));
    FAIL_IF(
        width <= 0 || height <= 0 || width > 16384 || height > 16384,
        "invalid ANM texture dimensions");
    FAIL_IF(
        source_format < ANM_TEXTURE_DEFAULT
            || source_format > ANM_TEXTURE_A4R4G4B4,
        "unsupported ANM texture format %d", source_format);
    const ANM_TEXTURE_FORMAT format = M_Format(source_format);
    if (has_image) {
        FAIL_IF(
            image_offset < 0x40 || image_offset > Reader_Size(reader)
                || Reader_Size(reader) - image_offset < 16,
            "ANM image is outside the chunk");
        Reader_Seek(reader, image_offset);
        return M_ReadEmbedded(reader, slot, format, width, height);
    }
    const char *name = nullptr;
    MUST(M_ReadName(reader, name_offset, &name));
    if (name[0] != '@') {
        return M_ReadExternal(
            name, slot, format, width, height, offset_x, offset_y);
    }
    if (name[1] == 'R') {
        return M_CreateTarget(slot, M_SCREEN_WIDTH, M_SCREEN_HEIGHT);
    }
    FAIL_IF(width <= 0 || height <= 0, "invalid ANM render-target dimensions");
    IMAGE image = Image_Create(width, height, &g_HeapAllocator);
    M_Quantize(&image, source_format);
    return M_Store(slot, &image, source_format);
}

void Anm_FreeTexture(const int32_t slot)
{
    ASSERT(slot >= 0);
    if (slot >= m_Textures.count) {
        return;
    }
    M_TEXTURE *const texture = &m_Textures.items[slot];
    GfxTexture_Destroy(texture->texture);
    if (texture->image.pixels != nullptr) {
        Image_Free(&texture->image);
    }
    memset(texture, 0, sizeof(*texture));
    while (m_Textures.count > 0
           && m_Textures.items[m_Textures.count - 1].texture == nullptr) {
        m_Textures.count--;
    }
    if (m_Textures.count == 0) {
        Array_Free(&m_Textures);
        m_ScreenCopyCount = 0;
    }
}

GFX_TEXTURE *Anm_GetTexture(const int32_t slot)
{
    ASSERT(slot >= 0);
    return slot < m_Textures.count ? m_Textures.items[slot].texture : nullptr;
}

RESULT Anm_LoadTexture(
    const int32_t slot, const char *const path, const ANM_TEXTURE_FORMAT format,
    const uint32_t color_key)
{
    ASSERT(slot >= 0);
    READER reader;
    MUST(Vfs_Open(Host_GetFiles(), path, VFS_IN_MEMORY, &reader));
    IMAGE image;
    const RESULT result = Image_Decode(&reader, &g_HeapAllocator, &image);
    Reader_Close(&reader);
    MUST(result);
    if (color_key != 0) {
        Image_ColorKey(&image, color_key & 0x00ffffffu);
    }
    const ANM_TEXTURE_FORMAT selected = M_Format(format);
    M_Quantize(&image, selected);
    M_FixTransparent(&image, selected);
    return M_Store(slot, &image, selected);
}

RESULT Anm_CreateTexture(
    const int32_t slot, const int32_t width, const int32_t height,
    const ANM_TEXTURE_FORMAT format)
{
    ASSERT(slot >= 0);
    FAIL_IF(
        width <= 0 || height <= 0 || width > 16384 || height > 16384,
        "Invalid ANM texture dimensions");
    IMAGE image = Image_Create(width, height, &g_HeapAllocator);
    const ANM_TEXTURE_FORMAT selected = M_Format(format);
    M_Quantize(&image, selected);
    return M_Store(slot, &image, selected);
}

IMAGE_DEPTH Anm_GetTextureDepth(const int32_t slot)
{
    ASSERT(slot >= 0);
    if (slot >= m_Textures.count) {
        return IMAGE_DEPTH_RGBA8;
    }
    return m_Textures.items[slot].depth;
}

RESULT Anm_UpdateTexture(
    const int32_t slot, const GFX_RECT rectangle, const IMAGE *const image)
{
    GFX_TEXTURE *const texture = Anm_GetTexture(slot);
    FAIL_IF(texture == nullptr, "ANM texture is not loaded");
    FAIL_IF(
        image == nullptr || image->pixels == nullptr
            || image->width != rectangle.width
            || image->height != rectangle.height || rectangle.x < 0
            || rectangle.y < 0 || rectangle.width <= 0 || rectangle.height <= 0
            || (int64_t)rectangle.x + rectangle.width
                > GfxTexture_GetWidth(texture)
            || (int64_t)rectangle.y + rectangle.height
                > GfxTexture_GetHeight(texture),
        "Invalid ANM texture update rectangle");
    IMAGE pixels;
    MUST(Image_Crop(
        image, 0, 0, image->width, image->height, &g_HeapAllocator, &pixels));
    Image_Quantize(&pixels, Anm_GetTextureDepth(slot));
    GfxTexture_Upload(texture, rectangle, &pixels);
    RESULT result = OK;
    if (!GfxTexture_IsTarget(texture)) {
        result = Image_Paste(
            &m_Textures.items[slot].image, rectangle.x, rectangle.y, &pixels);
    }
    Image_Free(&pixels);
    return result;
}

RESULT Anm_CopyTextureRect(
    const int32_t dest_slot, const GFX_RECT dest, const int32_t source_slot,
    const GFX_RECT source)
{
    if (Anm_GetTexture(dest_slot) == nullptr
        || Anm_GetTexture(source_slot) == nullptr) {
        return OK;
    }
    const GFX_TEXTURE *const destination = Anm_GetTexture(dest_slot);
    const GFX_TEXTURE *const input = Anm_GetTexture(source_slot);
    FAIL_IF(
        dest.x < 0 || dest.y < 0 || dest.width <= 0 || dest.height <= 0
            || (int64_t)dest.x + dest.width > GfxTexture_GetWidth(destination)
            || (int64_t)dest.y + dest.height
                > GfxTexture_GetHeight(destination),
        "Invalid ANM copy destination");
    FAIL_IF(
        source.x < 0 || source.y < 0 || source.width <= 0 || source.height <= 0
            || (int64_t)source.x + source.width > GfxTexture_GetWidth(input)
            || (int64_t)source.y + source.height > GfxTexture_GetHeight(input),
        "Invalid ANM copy source");
    IMAGE image = {};
    MUST(M_ReadTextureImage(source_slot, &image));
    IMAGE pixels = {};
    RESULT result = Image_Crop(
        &image, source.x, source.y, source.width, source.height,
        &g_HeapAllocator, &pixels);
    Image_Free(&image);
    MUST(result);
    const IMAGE_DEPTH depth = Anm_GetTextureDepth(dest_slot);
    const IMAGE_DEPTH source_depth = Anm_GetTextureDepth(source_slot);
    if (pixels.width != dest.width || pixels.height != dest.height
        || source_depth != depth) {
        Image_ResizeTriangleDithered(
            &pixels, dest.width, dest.height, source_depth, depth,
            m_SurfaceDitherRanks);
    }
    result = Anm_UpdateTexture(dest_slot, dest, &pixels);
    Image_Free(&pixels);
    return result;
}

bool Anm_RequestScreenCopy(
    const int32_t slot, const GFX_RECT source, const GFX_RECT destination)
{
    if (m_ScreenCopyCount == M_SCREEN_COPY_COUNT) {
        return false;
    }
    m_ScreenCopies[m_ScreenCopyCount++] = (M_SCREEN_COPY) {
        .slot = slot,
        .source = source,
        .destination = destination,
    };
    return true;
}

bool Anm_HasScreenCopy(void)
{
    return m_ScreenCopyCount != 0;
}

RESULT Anm_FlushScreenCopies(void)
{
    RESULT result = OK;
    const int32_t count = m_ScreenCopyCount;
    m_ScreenCopyCount = 0;
    for (int32_t i = 0; i < count; i++) {
        const RESULT copied = M_CopyScreen(&m_ScreenCopies[i]);
        if (IS_OK(result)) {
            result = copied;
        } else {
            Result_Ignore(copied);
        }
    }
    return result;
}
