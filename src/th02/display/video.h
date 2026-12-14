#pragma once

// The PC-98 graphics VRAM: two 640x400 pages of four bit planes, an access
// page for drawing and a display page for the screen, with the hidden bytes
// past row 400 kept. docs/PC98.md describes the model.

#include "core/base/memory.h"
#include "core/gfx/types.h"

#define VIDEO_WIDTH 640
#define VIDEO_HEIGHT 400
#define VIDEO_VISIBLE_SIZE (VIDEO_WIDTH * VIDEO_HEIGHT)
#define VIDEO_PLANE_SIZE 32768
#define VIDEO_PAGE_SIZE (VIDEO_PLANE_SIZE * 8)

// The clip rectangle that drawing stays inside, in inclusive screen
// pixels. Most draws clip only vertically or not at all, as in the
// original; each function's doc says which.
typedef struct {
    int16_t left;
    int16_t top;
    int16_t right;
    int16_t bottom;
} CLIP;

// VRAM with hidden tails; index bits are blue, red, green and intensity.
typedef struct {
    const uint8_t *pages[2];
    uint8_t drawing_page;
    uint8_t visible_page;
    uint16_t first_lines;
    uint16_t first_address;
    uint16_t second_address;
    GFX_COLOR palette[16];
    // The pixels of the word that the last Video_CopyWord read, as an even
    // destination takes them.
    uint8_t copy_latch[16];
} VIDEO;

// The pages and the other fields change only through the Video_ and Draw_
// calls.
extern const VIDEO *const g_Video;

// Allocates the pages, which live until shutdown.
void Video_Init(const ALLOCATOR *allocator);

// Clears the state. The pages stay with the allocator that Video_Init
// took.
void Video_Shutdown(void);

// Selects the drawing page by its low bit.
void Video_AccessPage(uint8_t page);
void Video_ShowPage(uint8_t page);

// Clears only the drawing page's visible area.
void Video_Clear(void);

// Copies the other page into destination and selects it for drawing.
void Video_CopyPage(uint8_t destination);

// Restores a rectangle from page 1 to page 0, X aligned to 8 and width to
// 16 pixels; addresses wrap instead of clipping.
void Video_RestoreRect16(
    int16_t left, int16_t top, int16_t width, int16_t height);

// Draws an image with X and width floored to 8 and rows wrapping at 400,
// clipped only vertically. X >= 0; width even, <= 32766.
void Video_PutImage8(
    const CLIP *clip, const uint8_t *pixels, int16_t width, int16_t height,
    int16_t left, int16_t top);

// Puts a 16x16 image with X floored to 8; rows past the blue plane keep
// only their blue and red bits, which land in the red and green planes.
void Video_PutTile16(const uint8_t *pixels, int16_t left, int16_t top);

// Copies a rectangle from source_page into the drawing page as if through
// a buffer; both stay inside the visible area.
void Video_CopyRect(
    uint8_t source_page, int16_t source_left, int16_t source_top, int16_t width,
    int16_t height, int16_t left, int16_t top);

// Copies a 16-pixel word between byte offsets of the drawing page: the
// destination keeps its bits in keep and takes the source's bits in take.
// An odd distance swaps the two bytes, as word-aligned VRAM access does.
void Video_CopyWord(
    uint16_t destination, uint16_t source, uint8_t keep, uint8_t take);

// Writes copy_latch to a byte offset of the drawing page, as any write does
// while the EGC copies.
void Video_WriteCopyLatch(uint16_t destination);

// Restores the set pixels of a 16x16 mask from page 1 to page 0.
void Video_RestoreMask16(const uint16_t rows[16], int16_t left, int16_t top);

// Sets a pixel of the drawing page, by its index in the page, to its bits
// in keep plus bits.
void Video_WritePixel(uint32_t index, uint8_t keep, uint8_t bits);

// Writes count pixels from index in one color, as Video_WritePixel(index
// + x, 0, color) on each one does.
void Video_FillPixels(uint32_t index, size_t count, uint8_t color);

// Sets each of the eight pixels from index whose bit is set in mask, bit
// 7 for the leftmost, to the low four bits of (pixel & keep) | bits.
void Video_WriteBits(uint32_t index, uint8_t mask, uint8_t keep, uint8_t bits);

// Reads or replaces eight dots in one of four 32768-byte planes. Bit 7 is
// leftmost; plane order is blue, red, green, intensity.
uint8_t Video_ReadPlaneByte(uint8_t page, uint8_t plane, uint16_t offset);
void Video_WritePlaneByte(uint8_t plane, uint16_t offset, uint8_t bits);

// Splits the display at word addresses; the first region may be empty.
void Video_SetSplit(
    uint16_t first_lines, uint16_t first_address, uint16_t second_address);

// Scrolls the display up to line, at most 400.
void Video_ScrollUp(uint16_t line);

// Renders the visible pages, wrapping within each plane.
// Copies the displayed palette into palette.
void Video_Scanout(uint8_t *pixels, size_t stride, GFX_COLOR palette[16]);

// Gives write access to both pages, for the launcher logo's direct
// stores.
uint8_t *const *Video_WritablePages(void);

// Replaces all 16 DAC colors.
void Video_SetPalette(const GFX_COLOR palette[16]);

// Sets a DAC color from 4-bit channels.
void Video_SetDac(uint8_t index, uint8_t red, uint8_t green, uint8_t blue);
