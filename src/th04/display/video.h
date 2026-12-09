#pragma once

#include "core/base/memory.h"
#include "core/gfx/types.h"

#define VIDEO_WIDTH 640
#define VIDEO_HEIGHT 400
#define VIDEO_VISIBLE_SIZE (VIDEO_WIDTH * VIDEO_HEIGHT)
#define VIDEO_PLANE_SIZE 32768
#define VIDEO_PAGE_SIZE (VIDEO_PLANE_SIZE * 8)

typedef struct {
    const uint8_t *pages[2];
    uint8_t drawing_page;
    uint8_t visible_page;
    uint16_t scroll;
    GFX_COLOR palette[16];
} VIDEO;

extern const VIDEO *const g_Video;

// Allocates zeroed indexed pages, including the hidden plane tails.
void Video_Init(const ALLOCATOR *allocator);

void Video_Shutdown(void);
void Video_AccessPage(uint8_t page);
void Video_ShowPage(uint8_t page);

// Clamps scrolling to 400 rows. A zero-length first GDC run keeps its
// starting address, exposing the hidden tail before wrapping the plane.
void Video_ScrollUp(uint16_t line);

// Clears the drawing page's visible rows without changing its hidden tail.
void Video_Clear(void);

// Copies the other page's visible rows and selects destination for drawing.
void Video_CopyPage(uint8_t destination);

// Copies within the stored 640 by 400 area, preserving overlap.
void Video_CopyRect(
    uint8_t source_page, int16_t source_left, int16_t source_top, int16_t width,
    int16_t height, int16_t left, int16_t top);

// Updates indexed bits on the drawing page, including its hidden tail.
void Video_WritePixel(uint32_t index, uint8_t keep, uint8_t bits);

// Reads or replaces eight dots in one of four 32768-byte planes. Bit 7 is
// leftmost; plane order is blue, red, green, intensity.
uint8_t Video_ReadPlaneByte(uint8_t page, uint8_t plane, uint16_t offset);
void Video_WritePlaneByte(uint8_t plane, uint16_t offset, uint8_t bits);

// Reads visible indexed graphics without changing page storage or state.
// Copies the displayed palette into palette.
void Video_Scanout(uint8_t *pixels, size_t stride, GFX_COLOR palette[16]);

// Expands four-bit channels into eight-bit RGB.
void Video_SetDac(uint8_t index, uint8_t red, uint8_t green, uint8_t blue);
