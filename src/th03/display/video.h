#pragma once

// Keeps indexed graphics pages. Drawing uses physical rows; 200-line
// scanout doubles each row without changing the stored pages.

#include "core/base/memory.h"
#include "core/gfx/types.h"

#define VIDEO_WIDTH 640
#define VIDEO_HEIGHT 400
#define VIDEO_VISIBLE_SIZE (VIDEO_WIDTH * VIDEO_HEIGHT)
#define VIDEO_PLANE_SIZE 32768
#define VIDEO_PAGE_SIZE (VIDEO_PLANE_SIZE * 8)

typedef enum {
    VIDEO_400_LINES,
    VIDEO_200_LINES,
} VIDEO_MODE;

typedef struct {
    const uint8_t *pages[2];
    uint8_t drawing_page;
    uint8_t visible_page;
    VIDEO_MODE mode;
    uint16_t scroll;
    GFX_COLOR palette[16];
} VIDEO;

extern const VIDEO *const g_Video;

// Allocates zeroed pages from allocator, including the hidden tails.
void Video_Init(const ALLOCATOR *allocator);

// Clears the state. The pages stay with the allocator that Video_Init
// took.
void Video_Shutdown(void);

void Video_AccessPage(uint8_t page);
void Video_ShowPage(uint8_t page);
void Video_SetMode(VIDEO_MODE mode);

// Scrolls scanout up by physical rows, wrapping within the visible page.
void Video_ScrollUp(uint16_t line);

// Clears the drawing page's 200 or 400 rows; keeps the remaining storage.
void Video_Clear(void);

// Copies 200 or 400 rows from the other page and selects destination.
void Video_CopyPage(uint8_t destination);

// Copies a rectangle within the stored 640x400 area, preserving overlap.
void Video_CopyRect(
    uint8_t source_page, int16_t source_left, int16_t source_top, int16_t width,
    int16_t height, int16_t left, int16_t top);

// Writes indexed bits through display operations; index includes the tail.
void Video_WritePixel(uint32_t index, uint8_t keep, uint8_t bits);

// Writes count pixels from index in one color, as Video_WritePixel(index
// + x, 0, color) on each one does.
void Video_FillPixels(uint32_t index, size_t count, uint8_t color);

// Keeps only the planes keep of every visible pixel of the drawing page,
// as Video_WritePixel(index, keep, 0) on each one does.
void Video_KeepPlanes(uint8_t keep);

// Reads the completed visible graphics without advancing any state.
// Copies the displayed palette into palette.
void Video_Scanout(uint8_t *pixels, size_t stride, GFX_COLOR palette[16]);

// Gives write access to both pages, for the launcher logo's direct
// stores.
uint8_t *const *Video_WritablePages(void);

// Replaces the displayed palette, independent of stored color indices.
void Video_SetPalette(const GFX_COLOR palette[16]);
void Video_SetDac(uint8_t index, uint8_t red, uint8_t green, uint8_t blue);
