#pragma once

#include "core/gfx/types.h"
#include "core/image.h"
#include "core/text/translation.h"
#include "core/vfs.h"

// Applies the image edits of a translation: finds a section's edits,
// decodes their PNG files and hands each one to the paste of a picture
// format (pi.h, bfnt.h, cdg.h).

// Draws source onto target with its top left pixel at x, y.
typedef void TRANSLATOR_IMAGE(
    void *target, const IMAGE *source, int32_t x, int32_t y);

// Sets the translation whose image edits TranslatorImage_Load applies, and the
// files with their images. Call it after Strings_Load and before any loader,
// and with nullptr before Translation_Free.
void TranslatorImage_Use(const TRANSLATION *translation, VFS *files);

// Applies the image edits of section path: each decodes a PNG and calls paste
// at the edit's position. Other edits, and missing or bad PNGs, are skipped
// with a warning.
void TranslatorImage_Load(
    const char *path, TRANSLATOR_IMAGE *paste, void *target);

// Returns the index of the color of palette nearest to rgb, from first to
// 15. A tie gives the lowest index.
uint8_t TranslatorImage_NearestColor(
    const GFX_COLOR palette[16], int32_t first, const uint8_t *rgb);
