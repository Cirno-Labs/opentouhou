#include "th03/display/video.h"

#include "core/base/assert.h"

#include <string.h>

static VIDEO m_Video;
const VIDEO *const g_Video = &m_Video;

static uint8_t *m_Pages[2];

void Video_Init(const ALLOCATOR *const allocator)
{
    memset(&m_Video, 0, sizeof(m_Video));
    uint8_t *const pages = Allocator_AllocZ(allocator, VIDEO_PAGE_SIZE * 2);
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

void Video_SetMode(const VIDEO_MODE mode)
{
    ASSERT(mode == VIDEO_400_LINES || mode == VIDEO_200_LINES);
    m_Video.mode = mode;
}

void Video_ScrollUp(const uint16_t line)
{
    m_Video.scroll = line % VIDEO_HEIGHT;
}

void Video_Clear(void)
{
    const size_t size = m_Video.mode == VIDEO_200_LINES //
        ? VIDEO_VISIBLE_SIZE / 2
        : VIDEO_VISIBLE_SIZE;
    memset(m_Pages[m_Video.drawing_page], 0, size);
}

void Video_CopyPage(const uint8_t destination)
{
    Video_AccessPage(destination);
    const size_t size = m_Video.mode == VIDEO_200_LINES //
        ? VIDEO_VISIBLE_SIZE / 2
        : VIDEO_VISIBLE_SIZE;
    memcpy(
        m_Pages[m_Video.drawing_page], m_Pages[m_Video.drawing_page ^ 1], size);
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

void Video_KeepPlanes(const uint8_t keep)
{
    // Four words a step, which runs faster in an unoptimized build.
    static_assert(VIDEO_VISIBLE_SIZE % 32 == 0);
    uint8_t *const page = m_Pages[m_Video.drawing_page];
    const uint64_t mask = (keep & 15) * UINT64_C(0x0101010101010101);
    for (size_t i = 0; i < VIDEO_VISIBLE_SIZE; i += 32) {
        uint64_t pixels[4];
        memcpy(pixels, page + i, sizeof(pixels));
        pixels[0] &= mask;
        pixels[1] &= mask;
        pixels[2] &= mask;
        pixels[3] &= mask;
        memcpy(page + i, pixels, sizeof(pixels));
    }
}

void Video_Scanout(
    uint8_t *const pixels, const size_t stride, GFX_COLOR palette[16])
{
    ASSERT(stride >= VIDEO_WIDTH);
    memcpy(palette, m_Video.palette, sizeof(m_Video.palette));
    const uint8_t *const page = m_Pages[m_Video.visible_page];
    for (size_t y = 0; y < VIDEO_HEIGHT; y++) {
        const size_t displayed = (y + m_Video.scroll) % VIDEO_HEIGHT;
        const size_t row =
            m_Video.mode == VIDEO_200_LINES ? displayed / 2 : displayed;
        memcpy(pixels + y * stride, page + row * VIDEO_WIDTH, VIDEO_WIDTH);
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
