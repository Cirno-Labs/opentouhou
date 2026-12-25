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
// files that hold their images. Each program calls it right after
// Strings_Load, before any loader runs, and with nullptr before
// Translation_Free. Until then, TranslatorImage_Load applies no edits.
void TranslatorImage_Use(const TRANSLATION *translation, VFS *files);

// Applies the image edits of the section named path in the translation of
// TranslatorImage_Use: each decodes a PNG file from its files and calls paste
// with it, at the position that the edit gives. An edit of another kind, or
// a PNG that is missing or cannot be decoded, is skipped with a warning.
// Does nothing when there is no translation or it has no such section.
void TranslatorImage_Load(
    const char *path, TRANSLATOR_IMAGE *paste, void *target);

// Returns the index of the color of palette nearest to rgb, from first to
// 15, the lowest index on a tie.
uint8_t TranslatorImage_NearestColor(
    const GFX_COLOR palette[16], int32_t first, const uint8_t *rgb);
