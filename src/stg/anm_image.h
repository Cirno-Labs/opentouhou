#pragma once

#include "core/base/result.h"
#include "core/image.h"

#include <stddef.h>
#include <stdint.h>

// Lays pictures over the images that the ANM files of th07 to th10 embed,
// as the fan translations' tools do: in the ANM file, in the embedded
// image's own pixel format, sprite by sprite.

// Names one image that an ANM file embeds.
typedef struct {
    const char *name; // the name of the image's file, in the ANM file
    const uint8_t *entry; // the entry of the ANM file that embeds the image
    size_t entry_size; // the bytes from entry to the end of the ANM file
    uint8_t *pixels; // width x height pixels of format, in the ANM file
    int32_t width;
    int32_t height;
    uint16_t format; // as the ANM file numbers it
} ANM_IMAGE;

// Visits one embedded image. A failure ends AnmImage_Visit, which
// reports it.
typedef RESULT (*ANM_IMAGE_VISITOR)(void *user, const ANM_IMAGE *image);

// Visits every image that the size bytes of the ANM file anm embed, in
// the order of their entries. Fails at an entry or an image that runs past
// the file.
RESULT AnmImage_Visit(
    uint8_t *anm, size_t size, ANM_IMAGE_VISITOR visit, void *user);

// Lays layer over image, in the ANM file, sprite by sprite of image's
// entry in their order. A sprite where layer is wholly clear keeps its
// pixels. A sprite whose pixels are all opaque takes layer's blended over
// them, and any other sprite takes layer's pixels as they are, the clear
// ones too. layer's pixels lose the low bits that the format has no room
// for. An entry of at most one sprite is one sprite of the whole image, a
// sprite that runs past an edge of the image goes on from the opposite
// edge, and the part of a sprite outside layer keeps its pixels. Only
// images of 8 bits a channel with alpha, A4R4G4B4 and R5G6B5 change; the
// last has neither clear pixels nor blending. Fails at a sprite outside
// the file.
RESULT AnmImage_Lay(const ANM_IMAGE *image, const IMAGE *layer);

// Returns the bytes of a pixel of format, or 0 for a format that pictures
// do not lie over.
int32_t AnmImage_GetPixelSize(uint16_t format);

// Writes picture over image from its top left corner, converted to image's
// format, as AnmImage_Lay does for one sprite the size of image.
void AnmImage_Paint(const ANM_IMAGE *image, const IMAGE *picture);

// Writes picture over image with its top left corner at x, y, converted to
// image's format: each pixel as it is, the clear ones too. The part outside
// image is left out.
void AnmImage_Paste(
    const ANM_IMAGE *image, const IMAGE *picture, int32_t x, int32_t y);
