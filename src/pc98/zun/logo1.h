#pragma once

#include "core/gfx/types.h"
#include "core/vfs.h"
#include "pc98/zun/bfnt.h"
#include "pc98/zun/random.h"

// Animates ZUN's launcher logo, as the PC-98 games open with it, from
// nothing but circle and star positions.

typedef struct {
    int32_t x;
    int32_t y;
} LOGO1_POINT;

// ZUN's launcher logo, as the PC-98 games open with it.
typedef struct {
    LOGO1_POINT circles[4];
    LOGO1_POINT velocity[4];
    LOGO1_POINT stars[50];
    uint8_t speeds[50];
    uint8_t star_phase;
    int32_t frame;
    int32_t tone;
    int32_t sprite;
    int32_t period;
    int32_t phase;
    int32_t amplitude;
    RANDOM_STATE random;
    bool half_tick;
    uint8_t drawing_page;
    uint8_t visible_page;
} LOGO1;

// Clears the 640x400 area of both pages, then draws to page 0 and shows
// page 1.
void Logo1_Init(LOGO1 *logo, uint8_t *const pages[2]);

// Advances by one VSync; an update spans two and flips the pages. sprites
// are sixteen 64x16 images, with index 0 transparent. Returns false when
// the fade ends.
bool Logo1_Tick(LOGO1 *logo, uint8_t *const pages[2], const uint8_t *sprites);

// Fades the upper four bits of each color by the logo's tone.
void Logo1_FadePalette(
    const LOGO1 *logo, const GFX_COLOR source[16], GFX_COLOR out[16]);

// Loads the sixteen 64x16 sprites and palette from TOUHOU.DAT (th01 to th03).
RESULT Logo1_Load(VFS *files, const ALLOCATOR *allocator, BFNT *out);
