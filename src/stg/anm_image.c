#include "stg/anm_image.h"

#include "core/base/utils.h"
#include "core/io/reader.h"

#include <string.h>

#define M_ENTRY_SIZE 64 // the header of an entry, before its sprite offsets
#define M_NAME_OFFSET 28 // in the header: where the image's name is
#define M_POSITION_OFFSET 32 // in the header: where the image starts
#define M_IMAGE_OFFSET 48 // in the header: where the image is, or 0
#define M_NEXT_OFFSET 56 // in the header: where the next entry is, or 0
#define M_V7_NAME_OFFSET 16
#define M_V7_POSITION_OFFSET 20 // in the packed header: the same, as two u16
#define M_V7_IMAGE_OFFSET 28
#define M_V7_HAS_IMAGE 32
#define M_V7_NEXT_OFFSET 36
#define M_IMAGE_FORMAT 6 // in an image's header, after "THTX" and a zero
#define M_FORMAT_BGRA8 1
#define M_FORMAT_R5G6B5 3
#define M_FORMAT_A4R4G4B4 5
#define M_MAX_SIDE 65536.0f // past any side of an image

static const char m_ImageMagic[4] = { 'T', 'H', 'T', 'X' };

typedef struct {
    int32_t x;
    int32_t y;
    int32_t width;
    int32_t height;
} M_RECT;

// A picture laid over an image, and where the image starts in it.
typedef struct {
    const IMAGE *picture;
    int32_t x;
    int32_t y;
} M_LAYER;

// Distinguishes the packed header from a legacy header of seven sprites.
// The legacy word at 8 is zero; the packed header holds its width there.
static bool M_IsVersion7(const uint8_t *const entry)
{
    READER reader;
    Reader_OpenBuffer(&reader, entry, M_ENTRY_SIZE, nullptr);
    const uint32_t first = Reader_ReadU32(&reader);
    Reader_Seek(&reader, 10);
    return first == 7 && Reader_ReadU16(&reader) != 0;
}

// Returns picture placed where the header of entry places its image. The
// position is clamped to M_MAX_SIDE, past any side of a picture.
static M_LAYER M_ReadPosition(
    const uint8_t *const entry, const IMAGE *const picture)
{
    READER reader;
    Reader_OpenBuffer(&reader, entry, M_ENTRY_SIZE, nullptr);
    uint32_t x;
    uint32_t y;
    if (M_IsVersion7(entry)) {
        Reader_Seek(&reader, M_V7_POSITION_OFFSET);
        x = Reader_ReadU16(&reader);
        y = Reader_ReadU16(&reader);
    } else {
        Reader_Seek(&reader, M_POSITION_OFFSET);
        x = Reader_ReadU32(&reader);
        y = Reader_ReadU32(&reader);
    }
    return (M_LAYER) {
        .picture = picture,
        .x = (int32_t)MIN(x, (uint32_t)M_MAX_SIDE),
        .y = (int32_t)MIN(y, (uint32_t)M_MAX_SIDE),
    };
}

// Returns the bytes of a pixel of format, or 0 for a format that stays
// as it is.
static int32_t M_GetPixelSize(const uint16_t format)
{
    switch (format) {
    case M_FORMAT_BGRA8:
        return 4;
    case M_FORMAT_R5G6B5:
    case M_FORMAT_A4R4G4B4:
        return 2;
    default:
        return 0;
    }
}

// Returns the bits of each of the four channels of format, alpha the
// highest, or 0 for a format without alpha.
static int32_t M_GetChannelBits(const uint16_t format)
{
    switch (format) {
    case M_FORMAT_BGRA8:
        return 8;
    case M_FORMAT_A4R4G4B4:
        return 4;
    default:
        return 0;
    }
}

static uint32_t M_ReadPixel(const uint8_t *const at, const int32_t size)
{
    uint32_t pixel = 0;
    for (int32_t i = 0; i < size; i++) {
        pixel |= (uint32_t)at[i] << (i * 8);
    }
    return pixel;
}

static void M_WritePixel(
    uint8_t *const at, const int32_t size, const uint32_t pixel)
{
    for (int32_t i = 0; i < size; i++) {
        at[i] = (uint8_t)(pixel >> (i * 8));
    }
}

// Returns the RGBA bytes rgba as a pixel of format.
static uint32_t M_Convert(const uint8_t *const rgba, const uint16_t format)
{
    if (format == M_FORMAT_R5G6B5) {
        return (uint32_t)(rgba[0] >> 3) << 11 | (uint32_t)(rgba[1] >> 2) << 5
            | (uint32_t)(rgba[2] >> 3);
    }
    const int32_t bits = M_GetChannelBits(format);
    const int32_t lost = 8 - bits;
    return (uint32_t)(rgba[3] >> lost) << (bits * 3)
        | (uint32_t)(rgba[0] >> lost) << (bits * 2)
        | (uint32_t)(rgba[1] >> lost) << bits | (uint32_t)(rgba[2] >> lost);
}

static uint32_t M_GetAlpha(const uint32_t pixel, const int32_t bits)
{
    return pixel >> (bits * 3) & ((1u << bits) - 1);
}

// Returns above blended over below, pixels of bits a channel: the alphas
// add up, so that an opaque pixel stays opaque.
static uint32_t M_Blend(
    const uint32_t below, const uint32_t above, const int32_t bits)
{
    const uint32_t max = (1u << bits) - 1;
    const uint32_t alpha = M_GetAlpha(above, bits);
    uint32_t pixel = MIN(M_GetAlpha(below, bits) + alpha, max) << (bits * 3);
    for (int32_t shift = 0; shift < bits * 3; shift += bits) {
        const uint32_t low = below >> shift & max;
        const uint32_t high = above >> shift & max;
        pixel |= ((low * (max - alpha) + high * alpha) >> bits) << shift;
    }
    return pixel;
}

// Lays layer over the pixels of image in rect, which is inside image. Each
// pixel comes from layer's picture, moved by layer's position.
static void M_LayRect(
    const ANM_IMAGE *const image, const M_LAYER *const layer, const M_RECT rect)
{
    const IMAGE *const picture = layer->picture;
    const int32_t size = M_GetPixelSize(image->format);
    const int32_t bits = M_GetChannelBits(image->format);
    const int32_t right = MIN(rect.x + rect.width, picture->width - layer->x);
    const int32_t bottom =
        MIN(rect.y + rect.height, picture->height - layer->y);
    bool clear = bits != 0;
    bool opaque = bits != 0;
    for (int32_t y = rect.y; y < bottom && bits != 0; y++) {
        for (int32_t x = rect.x; x < right; x++) {
            const size_t from = (size_t)(y + layer->y) * (size_t)picture->width
                + (size_t)(x + layer->x);
            const size_t to = (size_t)y * (size_t)image->width + (size_t)x;
            const uint32_t above =
                M_Convert(&picture->pixels[from * 4], image->format);
            const uint32_t below =
                M_ReadPixel(&image->pixels[to * (size_t)size], size);
            clear = clear && M_GetAlpha(above, bits) == 0;
            opaque = opaque && M_GetAlpha(below, bits) == (1u << bits) - 1;
        }
    }
    if (clear) {
        return;
    }
    for (int32_t y = rect.y; y < bottom; y++) {
        for (int32_t x = rect.x; x < right; x++) {
            const size_t from = (size_t)(y + layer->y) * (size_t)picture->width
                + (size_t)(x + layer->x);
            const size_t to = (size_t)y * (size_t)image->width + (size_t)x;
            uint8_t *const at = &image->pixels[to * (size_t)size];
            uint32_t pixel =
                M_Convert(&picture->pixels[from * 4], image->format);
            if (opaque) {
                pixel = M_Blend(M_ReadPixel(at, size), pixel, bits);
            }
            M_WritePixel(at, size, pixel);
        }
    }
}

// Lays layer over the sprite of image at x, y of width x height pixels,
// reading layer's picture from layer's position on.
// A sprite with a side that is negative or no number is left out.
static void M_LaySprite(
    const ANM_IMAGE *const image, const M_LAYER *const layer, const float x,
    const float y, const float width, const float height)
{
    const bool valid = x >= 0.0f && x < M_MAX_SIDE && y >= 0.0f
        && y < M_MAX_SIDE && width >= 0.0f && width < M_MAX_SIDE
        && height >= 0.0f && height < M_MAX_SIDE;
    if (!valid) {
        return;
    }
    M_RECT rect = {
        .x = (int32_t)x % image->width,
        .y = (int32_t)y % image->height,
        .width = MIN((int32_t)width, image->width),
        .height = MIN((int32_t)height, image->height),
    };
    const int32_t past_x = rect.x + rect.width - image->width;
    const int32_t past_y = rect.y + rect.height - image->height;
    if (past_x > 0) {
        rect.width -= past_x;
    }
    if (past_y > 0) {
        rect.height -= past_y;
    }
    if (past_x > 0 && past_y > 0) {
        M_LayRect(image, layer, (M_RECT) { 0, 0, past_x, past_y });
    }
    if (past_x > 0) {
        M_LayRect(image, layer, (M_RECT) { 0, rect.y, past_x, rect.height });
    }
    if (past_y > 0) {
        M_LayRect(image, layer, (M_RECT) { rect.x, 0, rect.width, past_y });
    }
    M_LayRect(image, layer, rect);
}

// Reads the image at offset of the size bytes of entry, and its name at
// name_offset, into *image.
static RESULT M_ReadImage(
    uint8_t *const entry, const size_t size, const uint32_t name_offset,
    const uint32_t offset, ANM_IMAGE *const image)
{
    READER file;
    READER *const reader = &file;
    Reader_OpenBuffer(reader, entry, size, nullptr);
    image->entry = entry;
    image->entry_size = size;
    FAIL_IF(name_offset >= size, "ANM image name is outside the file");
    Reader_Seek(reader, name_offset);
    image->name = Reader_Borrow(reader, size - name_offset);
    FAIL_IF(
        image->name == nullptr
            || memchr(image->name, '\0', size - name_offset) == nullptr,
        "Unterminated ANM image name");
    FAIL_IF(offset >= size, "ANM image is outside the file");
    Reader_Seek(reader, offset);
    const void *const magic = Reader_Borrow(reader, sizeof(m_ImageMagic));
    FAIL_IF(
        magic == nullptr
            || memcmp(magic, m_ImageMagic, sizeof(m_ImageMagic)) != 0,
        "ANM image is not a THTX image");
    Reader_Seek(reader, (size_t)offset + M_IMAGE_FORMAT);
    image->format = Reader_ReadU16(reader);
    image->width = Reader_ReadU16(reader);
    image->height = Reader_ReadU16(reader);
    const uint32_t pixels_size = Reader_ReadU32(reader);
    MUST(Reader_Result(reader));
    const size_t used = (size_t)image->width * (size_t)image->height
        * (size_t)M_GetPixelSize(image->format);
    FAIL_IF(
        used > pixels_size || pixels_size > Reader_Remaining(reader),
        "ANM image pixels run past the file");
    image->pixels = entry + Reader_Tell(reader);
    return OK;
}

RESULT AnmImage_Visit(
    uint8_t *const anm, const size_t size, const ANM_IMAGE_VISITOR visit,
    void *const user)
{
    size_t base = 0;
    while (true) {
        FAIL_IF(size - base < M_ENTRY_SIZE, "ANM entry is outside the file");
        READER reader;
        Reader_OpenBuffer(&reader, anm + base, size - base, nullptr);
        const bool version7 = M_IsVersion7(anm + base);
        Reader_Seek(&reader, version7 ? M_V7_NAME_OFFSET : M_NAME_OFFSET);
        const uint32_t name_offset = Reader_ReadU32(&reader);
        Reader_Seek(&reader, version7 ? M_V7_IMAGE_OFFSET : M_IMAGE_OFFSET);
        const uint32_t image_offset = Reader_ReadU32(&reader);
        const bool has_image = !version7 || anm[base + M_V7_HAS_IMAGE] != 0;
        Reader_Seek(&reader, version7 ? M_V7_NEXT_OFFSET : M_NEXT_OFFSET);
        const uint32_t next = Reader_ReadU32(&reader);
        MUST(Reader_Result(&reader));
        FAIL_IF(
            next != 0 && (next < M_ENTRY_SIZE || next > size - base),
            "ANM entry is outside the file");
        const size_t entry_size = next != 0 ? next : size - base;
        FAIL_IF(
            version7 && has_image
                && (image_offset < M_ENTRY_SIZE
                    || (uint64_t)image_offset + 16 > entry_size),
            "ANM image is outside the entry");
        if (has_image && image_offset != 0) {
            ANM_IMAGE image;
            MUST(M_ReadImage(
                anm + base, entry_size, name_offset, image_offset, &image));
            MUST(visit(user, &image));
        }
        if (next == 0) {
            return OK;
        }
        FAIL_IF(next > size - base, "ANM entry is outside the file");
        base += next;
    }
}

RESULT AnmImage_Lay(const ANM_IMAGE *const image, const IMAGE *const layer)
{
    if (M_GetPixelSize(image->format) == 0 || image->width == 0
        || image->height == 0) {
        return OK;
    }
    READER reader;
    Reader_OpenBuffer(&reader, image->entry, image->entry_size, nullptr);
    FAIL_IF(image->entry_size < M_ENTRY_SIZE, "ANM entry is outside the file");
    const bool version7 = M_IsVersion7(image->entry);
    Reader_Seek(&reader, version7 ? 4 : 0);
    const uint32_t count =
        version7 ? Reader_ReadU16(&reader) : Reader_ReadU32(&reader);
    const M_LAYER placed = M_ReadPosition(image->entry, layer);
    FAIL_IF(
        (uint64_t)M_ENTRY_SIZE + (uint64_t)count * 4 > image->entry_size,
        "ANM sprite table is outside the file");
    if (count <= 1) {
        M_LayRect(
            image, &placed, (M_RECT) { 0, 0, image->width, image->height });
        return OK;
    }
    for (uint32_t i = 0; i < count; i++) {
        Reader_Seek(&reader, M_ENTRY_SIZE + (size_t)i * 4);
        const uint32_t offset = Reader_ReadU32(&reader);
        FAIL_IF(
            (uint64_t)offset + 20 > image->entry_size,
            "ANM sprite is outside the file");
        Reader_Seek(&reader, (size_t)offset + 4);
        const float x = Reader_ReadF32(&reader);
        const float y = Reader_ReadF32(&reader);
        const float width = Reader_ReadF32(&reader);
        const float height = Reader_ReadF32(&reader);
        MUST(Reader_Result(&reader));
        M_LaySprite(image, &placed, x, y, width, height);
    }
    return OK;
}

int32_t AnmImage_GetPixelSize(const uint16_t format)
{
    return M_GetPixelSize(format);
}

void AnmImage_Paint(const ANM_IMAGE *const image, const IMAGE *const picture)
{
    if (M_GetPixelSize(image->format) != 0) {
        // A converted picture is the image's own, so it starts at 0, 0.
        const M_LAYER layer = { .picture = picture };
        M_LayRect(
            image, &layer, (M_RECT) { 0, 0, image->width, image->height });
    }
}

void AnmImage_Paste(
    const ANM_IMAGE *const image, const IMAGE *const picture, const int32_t x,
    const int32_t y)
{
    const int32_t size = M_GetPixelSize(image->format);
    const int32_t right =
        (int32_t)MIN((int64_t)x + picture->width, image->width);
    const int32_t bottom =
        (int32_t)MIN((int64_t)y + picture->height, image->height);
    for (int32_t to_y = MAX(y, 0); to_y < bottom && size != 0; to_y++) {
        for (int32_t to_x = MAX(x, 0); to_x < right; to_x++) {
            const size_t from = (size_t)(to_y - y) * (size_t)picture->width
                + (size_t)(to_x - x);
            const size_t to =
                (size_t)to_y * (size_t)image->width + (size_t)to_x;
            const uint32_t pixel =
                M_Convert(&picture->pixels[from * 4], image->format);
            M_WritePixel(&image->pixels[to * (size_t)size], size, pixel);
        }
    }
}
