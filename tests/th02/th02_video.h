#pragma once

// Setup helpers over video.h's public calls, for tests that start from
// known page contents.

#include "th02/display/video.h"

#include "core/base/arena.h"

static inline ARENA *TestVideo_Arena(void)
{
    static ARENA arena;
    return &arena;
}

// Allocates the pages from an arena that TestVideo_Free releases.
static inline void TestVideo_Init(void)
{
    Arena_Create(TestVideo_Arena(), "Test video", VIDEO_PAGE_SIZE * 4);
    Video_Init(Arena_Allocator(TestVideo_Arena()));
}

static inline void TestVideo_Free(void)
{
    Arena_Free(TestVideo_Arena());
}

// Sets count bytes of a page from index on, keeping the drawing page.
static inline void TestVideo_Set(
    const uint8_t page, const uint32_t index, const uint8_t value,
    const uint32_t count)
{
    const uint8_t drawing_page = g_Video->drawing_page;
    Video_AccessPage(page);
    for (uint32_t i = 0; i < count; i++) {
        Video_WritePixel(index + i, 0, value);
    }
    Video_AccessPage(drawing_page);
}

// Fills a whole page, hidden tails included.
static inline void TestVideo_Fill(const uint8_t page, const uint8_t value)
{
    TestVideo_Set(page, 0, value, VIDEO_PAGE_SIZE);
}
