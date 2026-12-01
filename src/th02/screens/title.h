#pragma once

// The title screen's opening: the backgrounds, the text RAM door that
// opens while the tone falls, the flash over three images and the ZUN
// credit, stepped one event at a time.

#include "th02/display/draw.h"
#include "th02/display/palette.h"
#include "th02/display/text.h"

#include "core/vfs.h"

#define TITLE_FLASH_IMAGE_COUNT 3

typedef struct {
    const uint8_t *pixels;
    int16_t width;
    int16_t height;
} TITLE_FLASH_IMAGE;

typedef struct {
    TITLE_FLASH_IMAGE view;
    GFX_COLOR palette[16];
} TITLE_IMAGE;

typedef struct {
    TITLE_IMAGE menu_background;
    TITLE_IMAGE title_background;
    TITLE_FLASH_IMAGE flash[TITLE_FLASH_IMAGE_COUNT];
    const GAIJI *glyphs;
    GFX_COLOR menu_palette[16];
} TITLE_ASSETS;

typedef enum {
    TITLE_READY,
    TITLE_WAIT_FRAMES,
    TITLE_WAIT_VSYNC,
    TITLE_COMPLETE,
} TITLE_WAIT;

typedef struct {
    TITLE_WAIT wait;
    uint16_t count;
    uint8_t release_images;
    uint8_t demo_num;
} TITLE_EVENTS;

// Loads a .pi image of at most 640 by 400 pixels and even width.
RESULT Title_LoadImage(
    VFS *files, const char *path, const ALLOCATOR *allocator, TITLE_IMAGE *out);

// Loads the title and menu backgrounds, the flash images and the menu
// palette from op.rgb.
RESULT Title_Load(VFS *files, const ALLOCATOR *allocator, TITLE_ASSETS *assets);

// Clears the title state, once at startup.
void Title_Init(void);

// Starts the title screen; demo_num is the last demo shown, and the menu
// song plays only when it is 0.
void Title_Begin(const TITLE_ASSETS *assets, uint8_t demo_num);

// Runs to the next frame wait or VSync wait.
TITLE_EVENTS Title_Update(void);
