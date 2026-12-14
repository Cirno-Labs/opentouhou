#include "th02/display/video.h"

#include "core/base/assert.h"

#include <string.h>

static VIDEO m_Video;
const VIDEO *const g_Video = &m_Video;

static uint8_t *m_Pages[2];

static void M_RestoreByte(uint8_t plane, uint32_t offset)
{
    if (offset >= VIDEO_PLANE_SIZE) {
        if (plane >= 2) {
            return;
        }
        plane++;
        offset -= VIDEO_PLANE_SIZE;
    }
    Video_WritePlaneByte(plane, offset, Video_ReadPlaneByte(1, plane, offset));
}

void Video_Init(const ALLOCATOR *const allocator)
{
    memset(&m_Video, 0, sizeof(m_Video));
    uint8_t *const pages = Allocator_AllocZ(allocator, VIDEO_PAGE_SIZE * 2);
    m_Pages[0] = pages;
    m_Pages[1] = pages + VIDEO_PAGE_SIZE;
    m_Video.pages[0] = m_Pages[0];
    m_Video.pages[1] = m_Pages[1];
    m_Video.first_lines = VIDEO_HEIGHT;
    for (size_t i = 0; i < 16; i++) {
        m_Video.palette[i].alpha = 255;
    }
}

void Video_Shutdown(void)
{
    memset(&m_Video, 0, sizeof(m_Video));
    memset(m_Pages, 0, sizeof(m_Pages));
}

void Video_AccessPage(const uint8_t page)
{
    m_Video.drawing_page = page & 1;
}

void Video_ShowPage(const uint8_t page)
{
    m_Video.visible_page = page & 1;
}

void Video_Clear(void)
{
    memset(m_Pages[m_Video.drawing_page], 0, VIDEO_VISIBLE_SIZE);
}

void Video_CopyPage(const uint8_t destination)
{
    Video_AccessPage(destination);
    memcpy(
        m_Pages[m_Video.drawing_page], m_Pages[m_Video.drawing_page ^ 1],
        VIDEO_VISIBLE_SIZE);
}

void Video_RestoreRect16(
    const int16_t left, const int16_t top, const int16_t width,
    const int16_t height)
{
    if (width < 16 || height <= 0) {
        return;
    }
    const int32_t x = left >= 0 ? left / 8 : -((-(int32_t)left + 7) / 8);
    uint16_t row = (uint16_t)((uint16_t)top * 80u + (uint16_t)x);
    for (int32_t y = 0; y < height; y++) {
        if (row <= INT16_MAX) {
            Video_AccessPage(0);
            for (int32_t word = 0; word < width / 16; word++) {
                const uint32_t offset = row + word * 2;
                if (offset + 1 < VIDEO_PLANE_SIZE) {
                    memcpy(
                        m_Pages[0] + offset * 8, m_Pages[1] + offset * 8, 16);
                } else {
                    for (uint8_t plane = 0; plane < 4; plane++) {
                        M_RestoreByte(plane, offset);
                        M_RestoreByte(plane, offset + 1);
                    }
                }
            }
        }
        row = (uint16_t)(row + 80u);
    }
}

void Video_PutImage8(
    const CLIP *const clip, const uint8_t *const pixels, const int16_t width,
    const int16_t height, const int16_t left, const int16_t top)
{
    ASSERT(left >= 0 && top >= 0 && top < VIDEO_HEIGHT);
    ASSERT(width >= 0 && width % 2 == 0 && height >= 0);
    const int32_t x = left / 8 * 8;
    const int32_t count = width / 8 * 8;
    if (x >= VIDEO_WIDTH || count == 0) {
        return;
    }
    const size_t length = count < VIDEO_WIDTH - x ? count : VIDEO_WIDTH - x;
    int32_t y = top;
    for (int32_t row = 0; row < height; row++) {
        if (y >= clip->top && y <= clip->bottom) {
            memcpy(
                m_Pages[m_Video.drawing_page] + y * VIDEO_WIDTH + x,
                pixels + (size_t)row * width, length);
        }
        y++;
        if (y == VIDEO_HEIGHT) {
            y = 0;
        }
    }
}

void Video_PutTile16(
    const uint8_t *const pixels, const int16_t left, const int16_t top)
{
    uint8_t *const page = m_Pages[m_Video.drawing_page];
    for (size_t row = 0; row < 16; row++) {
        const size_t offset = ((size_t)top + row) * 80 + left / 8;
        if (offset < VIDEO_PLANE_SIZE) {
            memcpy(page + offset * 8, pixels + row * 16, 16);
        } else {
            uint8_t *const destination = page + (offset - VIDEO_PLANE_SIZE) * 8;
            for (size_t x = 0; x < 16; x++) {
                destination[x] =
                    (destination[x] & ~6u) | ((pixels[row * 16 + x] & 3u) << 1);
            }
        }
    }
}

void Video_CopyRect(
    const uint8_t source_page, const int16_t source_left,
    const int16_t source_top, const int16_t width, const int16_t height,
    const int16_t left, const int16_t top)
{
    ASSERT(width >= 0 && height >= 0);
    ASSERT(source_left >= 0 && source_left + width <= VIDEO_WIDTH);
    ASSERT(source_top >= 0 && source_top + height <= VIDEO_HEIGHT);
    ASSERT(left >= 0 && left + width <= VIDEO_WIDTH);
    ASSERT(top >= 0 && top + height <= VIDEO_HEIGHT);
    const uint8_t *const source =
        m_Pages[source_page & 1] + source_top * VIDEO_WIDTH + source_left;
    uint8_t *const destination =
        m_Pages[m_Video.drawing_page] + top * VIDEO_WIDTH + left;
    const bool backward = destination > source;
    for (int32_t i = 0; i < height; i++) {
        const int32_t row = backward ? height - 1 - i : i;
        memmove(
            destination + row * VIDEO_WIDTH, source + row * VIDEO_WIDTH, width);
    }
}

void Video_CopyWord(
    const uint16_t destination, const uint16_t source, const uint8_t keep,
    const uint8_t take)
{
    ASSERT((uint32_t)source * 8 + 16 <= VIDEO_PAGE_SIZE);
    ASSERT((uint32_t)destination * 8 + 16 <= VIDEO_PAGE_SIZE);
    uint8_t *const page = m_Pages[m_Video.drawing_page];
    uint8_t pixels[16];
    memcpy(pixels, page + (size_t)source * 8, sizeof(pixels));
    uint8_t *const output = page + (size_t)destination * 8;
    const size_t swap = ((source ^ destination) & 1) * 8;
    for (size_t pixel = 0; pixel < 16; pixel++) {
        output[pixel] = (output[pixel] & keep) | (pixels[pixel ^ swap] & take);
        m_Video.copy_latch[pixel] = pixels[pixel ^ (source & 1) * 8];
    }
}

void Video_WriteCopyLatch(const uint16_t destination)
{
    ASSERT((uint32_t)destination * 8 + 16 <= VIDEO_PAGE_SIZE);
    uint8_t *const output =
        m_Pages[m_Video.drawing_page] + (size_t)destination * 8;
    const size_t swap = (destination & 1) * 8;
    for (size_t pixel = 0; pixel < 16; pixel++) {
        output[pixel] = m_Video.copy_latch[pixel ^ swap];
    }
}

void Video_RestoreMask16(
    const uint16_t rows[16], const int16_t left, const int16_t top)
{
    for (size_t y = 0; y < 16; y++) {
        const size_t offset = ((size_t)top + y) * VIDEO_WIDTH + left;
        for (size_t x = 0; x < 16; x++) {
            if ((rows[y] & (0x8000u >> x)) != 0) {
                m_Pages[0][offset + x] = m_Pages[1][offset + x];
            }
        }
    }
}

void Video_WritePixel(
    const uint32_t index, const uint8_t keep, const uint8_t bits)
{
    ASSERT(index < VIDEO_PAGE_SIZE);
    uint8_t *const pixel = m_Pages[m_Video.drawing_page] + index;
    *pixel = (*pixel & keep) | bits;
}

void Video_FillPixels(
    const uint32_t index, const size_t count, const uint8_t color)
{
    ASSERT(index <= VIDEO_PAGE_SIZE && count <= VIDEO_PAGE_SIZE - index);
    memset(m_Pages[m_Video.drawing_page] + index, color, count);
}

void Video_WriteBits(
    const uint32_t index, const uint8_t mask, const uint8_t keep,
    const uint8_t bits)
{
    ASSERT(index <= VIDEO_PAGE_SIZE - 8);
    uint8_t *const pixels = m_Pages[m_Video.drawing_page] + index;
    if (mask == 0xff && keep == 0) {
        memset(pixels, bits & 15, 8);
        return;
    }
    // Stops after the last bit set, as most masks of a line have one.
    uint8_t rest = mask;
    for (size_t bit = 0; rest != 0; bit++, rest = (uint8_t)(rest << 1)) {
        if ((rest & 0x80u) != 0) {
            pixels[bit] = ((pixels[bit] & keep) | bits) & 15;
        }
    }
}

uint8_t Video_ReadPlaneByte(
    const uint8_t page, const uint8_t plane, const uint16_t offset)
{
    ASSERT(plane < 4 && offset < VIDEO_PLANE_SIZE);
    const uint8_t *const pixels = m_Video.pages[page & 1] + (size_t)offset * 8;
    uint8_t bits = 0;
    for (size_t bit = 0; bit < 8; bit++) {
        bits |= ((pixels[bit] >> plane) & 1u) << (7 - bit);
    }
    return bits;
}

void Video_WritePlaneByte(
    const uint8_t plane, const uint16_t offset, const uint8_t bits)
{
    ASSERT(plane < 4 && offset < VIDEO_PLANE_SIZE);
    uint8_t *const pixels = m_Pages[m_Video.drawing_page] + (size_t)offset * 8;
    const uint8_t plane_bit = 1u << plane;
    for (size_t bit = 0; bit < 8; bit++) {
        pixels[bit] =
            (pixels[bit] & ~plane_bit) | (((bits >> (7 - bit)) & 1u) << plane);
    }
}

void Video_SetSplit(
    const uint16_t first_lines, const uint16_t first_address,
    const uint16_t second_address)
{
    m_Video.first_lines =
        first_lines < VIDEO_HEIGHT ? first_lines : VIDEO_HEIGHT;
    m_Video.first_address = first_address;
    m_Video.second_address = second_address;
}

void Video_ScrollUp(const uint16_t line)
{
    const uint16_t top = line < VIDEO_HEIGHT ? line : VIDEO_HEIGHT;
    Video_SetSplit(VIDEO_HEIGHT - top, top * 40, 0);
}

void Video_Scanout(
    uint8_t *const pixels, const size_t stride, GFX_COLOR palette[16])
{
    ASSERT(stride >= VIDEO_WIDTH);
    memcpy(palette, m_Video.palette, sizeof(m_Video.palette));
    const uint8_t *const page = m_Video.pages[m_Video.visible_page];
    for (size_t row = 0; row < VIDEO_HEIGHT; row++) {
        const bool second =
            m_Video.first_lines != 0 && row >= m_Video.first_lines;
        const size_t address =
            second ? m_Video.second_address : m_Video.first_address;
        const size_t source_row = second ? row - m_Video.first_lines : row;
        const size_t offset =
            (address * 16 + source_row * VIDEO_WIDTH) % VIDEO_PAGE_SIZE;
        const size_t first = VIDEO_PAGE_SIZE - offset < VIDEO_WIDTH
            ? VIDEO_PAGE_SIZE - offset
            : VIDEO_WIDTH;
        memcpy(pixels + row * stride, page + offset, first);
        if (first < VIDEO_WIDTH) {
            memcpy(pixels + row * stride + first, page, VIDEO_WIDTH - first);
        }
    }
}

uint8_t *const *Video_WritablePages(void)
{
    return m_Pages;
}

void Video_SetPalette(const GFX_COLOR palette[16])
{
    memcpy(m_Video.palette, palette, sizeof(m_Video.palette));
}

void Video_SetDac(
    const uint8_t index, const uint8_t red, const uint8_t green,
    const uint8_t blue)
{
    ASSERT(index < 16);
    m_Video.palette[index] = (GFX_COLOR) {
        (uint8_t)((red & 15) * 17),
        (uint8_t)((green & 15) * 17),
        (uint8_t)((blue & 15) * 17),
        255,
    };
}
