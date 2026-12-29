#pragma once

#include "core/gfx/types.h"
#include "core/image.h"
#include "core/vfs.h"

// Applies a translation's image of a data file: decodes the PNG that
// docs/TRANSLATIONS.md names for the file and hands it to the paste of a
// picture format (pi.h, bfnt.h, cdg.h).

// What a pixel of a translation's image does to the pixel under it.
typedef enum {
    // Alpha below 128: the data file keeps its pixel.
    TRANSLATOR_PIXEL_KEEP,
    // Opaque #FF00FF: the pixel becomes transparent. A format without
    // transparency keeps its pixel.
    TRANSLATOR_PIXEL_CLEAR,
    // Any other opaque pixel: the nearest color of the palette.
    TRANSLATOR_PIXEL_COLOR,
} TRANSLATOR_PIXEL;

// Draws source onto target, the picture of a format's paste (a PI_IMAGE, a
// BFNT or a CDG_SHEET); source has the picture's size.
typedef void TRANSLATOR_IMAGE(void *target, const IMAGE *source);

// Sets the files that TranslatorImage_Load reads images from, and the
// folder of the translation in them, usually TRANSLATION_PATH. folder must
// outlive the use. Call it before any loader, and with nullptr files before
// files is destroyed.
void TranslatorImage_Use(VFS *files, const char *folder);

// Pastes every copy of the translation's image of the data file at path onto
// target with paste, from the lowest copy up, so each goes over the ones
// below it. Each image must be width by height pixels.
// Another size, or a PNG that cannot be read, is skipped with a warning.
// transparent says whether the format has transparency. Without it, an image
// with CLEAR pixels warns once.
void TranslatorImage_Load(
    const char *path, int32_t width, int32_t height, bool transparent,
    TRANSLATOR_IMAGE *paste, void *target);

// Returns what the RGBA pixel rgba does to the pixel under it.
TRANSLATOR_PIXEL TranslatorImage_Pixel(const uint8_t *rgba);

// Returns the index of the color of palette nearest to rgb, from first to
// 15. A tie gives the lowest index.
uint8_t TranslatorImage_NearestColor(
    const GFX_COLOR palette[16], int32_t first, const uint8_t *rgb);
