#include "th05/display/video.h"

#include "core/base/assert.h"

#include <string.h>

static VIDEO m_Video;
static uint8_t *m_Pages[2];
// The background snapshot's visible rows.
static uint8_t *m_Snapshot;

static const ALLOCATOR *m_Allocator;

const VIDEO *const g_Video = &m_Video;

static uint8_t M_Channel(const uint8_t nibble)
{
    return (uint8_t)((nibble & 15) * 17);
}

void Video_Init(const ALLOCATOR *const allocator)
{
    ASSERT(m_Allocator == nullptr);
    memset(&m_Video, 0, sizeof(m_Video));
    uint8_t *const pages =
        Allocator_AllocZ(allocator, VIDEO_PAGE_SIZE * 2 + VIDEO_VISIBLE_SIZE);
    m_Allocator = allocator;
    m_Snapshot = pages + VIDEO_PAGE_SIZE * 2;
    for (size_t page = 0; page < 2; page++) {
        m_Pages[page] = pages + page * VIDEO_PAGE_SIZE;
        m_Video.pages[page] = m_Pages[page];
    }
    for (size_t i = 0; i < 16; i++) {
        m_Video.palette[i].alpha = 255;
    }
}

void Video_Shutdown(void)
{
    if (m_Allocator != nullptr) {
        Allocator_Free(
            m_Allocator, m_Pages[0], VIDEO_PAGE_SIZE * 2 + VIDEO_VISIBLE_SIZE);
    }
    memset(&m_Video, 0, sizeof(m_Video));
    memset(m_Pages, 0, sizeof(m_Pages));
    m_Snapshot = nullptr;
    m_Allocator = nullptr;
}

void Video_AccessPage(const uint8_t page)
{
    m_Video.drawing_page = page & 1;
}

void Video_ShowPage(const uint8_t page)
{
    m_Video.visible_page = page & 1;
}

void Video_ScrollUp(const uint16_t line)
{
    m_Video.scroll = line < VIDEO_HEIGHT ? line : VIDEO_HEIGHT;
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

void Video_Snap(void)
{
    memcpy(m_Snapshot, m_Pages[m_Video.drawing_page], VIDEO_VISIBLE_SIZE);
}

void Video_RestoreRect16(
    const int16_t left, const int16_t top, const int16_t width,
    const int16_t height)
{
    const int32_t shift = left & 15;
    int32_t words = (uint16_t)(shift + width) >> 4;
    if (shift != 0) {
        words++;
    }
    uint16_t row = (uint16_t)((left >> 4) * 2 + top * 80);
    uint8_t *const page = m_Pages[m_Video.drawing_page];
    for (int32_t y = 0; y < height; y++, row += 80) {
        for (int32_t byte = 0; byte < words * 2; byte++) {
            const uint16_t offset = (uint16_t)(row + byte);
            if (offset >= VIDEO_PLANE_SIZE) {
                continue;
            }
            for (uint32_t bit = 0; bit < 8; bit++) {
                const uint32_t index = (uint32_t)offset * 8 + bit;
                page[index] =
                    index < VIDEO_VISIBLE_SIZE ? m_Snapshot[index] : 0;
            }
        }
    }
}

void Video_WritePixel(
    const uint32_t index, const uint8_t keep, const uint8_t bits)
{
    ASSERT(index < VIDEO_PAGE_SIZE);
    uint8_t *const pixel = m_Pages[m_Video.drawing_page] + index;
    *pixel = ((*pixel & keep) | bits) & 15;
}

void Video_FillPixels(
    const uint32_t index, const size_t count, const uint8_t color)
{
    ASSERT(index <= VIDEO_PAGE_SIZE && count <= VIDEO_PAGE_SIZE - index);
    memset(m_Pages[m_Video.drawing_page] + index, color & 15, count);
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

void Video_CopyPixels(
    const uint32_t destination, const uint32_t source, const size_t count)
{
    ASSERT(count <= VIDEO_PAGE_SIZE);
    uint8_t *const page = m_Pages[m_Video.drawing_page];
    const size_t to = destination % VIDEO_PAGE_SIZE;
    const size_t from = source % VIDEO_PAGE_SIZE;
    if (to + count <= VIDEO_PAGE_SIZE && from + count <= VIDEO_PAGE_SIZE) {
        memcpy(page + to, page + from, count);
        return;
    }
    for (size_t x = 0; x < count; x++) {
        page[(to + x) % VIDEO_PAGE_SIZE] = page[(from + x) % VIDEO_PAGE_SIZE];
    }
}

uint8_t Video_ReadPlaneByte(
    const uint8_t page, const uint8_t plane, const uint16_t offset)
{
    ASSERT(plane < 4 && offset < VIDEO_PLANE_SIZE);
    const uint8_t *const pixels = m_Pages[page & 1] + (size_t)offset * 8;
    uint8_t bits = 0;
    for (size_t bit = 0; bit < 8; bit++) {
        if ((pixels[bit] & (1u << plane)) != 0) {
            bits |= (uint8_t)(0x80u >> bit);
        }
    }
    return bits;
}

void Video_WritePlaneByte(
    const uint8_t plane, const uint16_t offset, const uint8_t bits)
{
    ASSERT(plane < 4 && offset < VIDEO_PLANE_SIZE);
    const uint8_t mask = (uint8_t)(1u << plane);
    uint8_t *const pixels = m_Pages[m_Video.drawing_page] + (size_t)offset * 8;
    for (size_t bit = 0; bit < 8; bit++) {
        const uint8_t set = (bits & (0x80u >> bit)) != 0 ? mask : 0;
        pixels[bit] = ((pixels[bit] & (uint8_t)~mask) | set) & 15;
    }
}

void Video_Scanout(
    uint8_t *const pixels, const size_t stride, GFX_COLOR palette[16])
{
    ASSERT(stride >= VIDEO_WIDTH);
    memcpy(palette, m_Video.palette, sizeof(m_Video.palette));
    const uint8_t *const page = m_Pages[m_Video.visible_page];
    for (size_t y = 0; y < VIDEO_HEIGHT; y++) {
        const size_t offset = m_Video.scroll < VIDEO_HEIGHT
            ? ((y + m_Video.scroll) % VIDEO_HEIGHT) * VIDEO_WIDTH
            : (VIDEO_VISIBLE_SIZE + y * VIDEO_WIDTH) % VIDEO_PAGE_SIZE;
        const size_t first = VIDEO_PAGE_SIZE - offset < VIDEO_WIDTH
            ? VIDEO_PAGE_SIZE - offset
            : VIDEO_WIDTH;
        memcpy(pixels + y * stride, page + offset, first);
        if (first < VIDEO_WIDTH) {
            memcpy(pixels + y * stride + first, page, VIDEO_WIDTH - first);
        }
    }
}

void Video_SetDac(
    const uint8_t index, const uint8_t red, const uint8_t green,
    const uint8_t blue)
{
    ASSERT(index < 16);
    m_Video.palette[index] = (GFX_COLOR) {
        M_Channel(red),
        M_Channel(green),
        M_Channel(blue),
        255,
    };
}
