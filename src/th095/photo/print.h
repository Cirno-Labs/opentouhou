#pragma once

#include "th095/photo/score.h"

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdint.h>

// Runs the photo after the camera takes it: the shutter that holds play
// while the photo shows, its flash and the score that a scoring photo
// adds; the print of the photo's frame, which flies to its place in the
// album beside the play area; and the breakdown of its score beside it.

// Holds photo.anm, which the camera loads; its first textures take the
// prints.
#define PHOTO_PRINT_ANM_SLOT 9

// The numbered photos take slots 0 to 9, five down each side of the play
// area; a photo that does not score takes slot 10, outside the album.
#define PHOTO_PRINT_UNNUMBERED 10

typedef enum {
    PHOTO_PRINT_SHUTTER_CLOSED = 0,
    // From the photo to the shutter's first frame: play holds and the
    // camera's viewfinder hides.
    PHOTO_PRINT_SHUTTER_OPEN = 1,
    PHOTO_PRINT_SHUTTER_SHOWING = 2, // the photo shows; play still holds
} PHOTO_PRINT_SHUTTER;

typedef struct {
    PHOTO_PRINT_SHUTTER shutter;
} PHOTO_PRINT;

extern const PHOTO_PRINT *const g_PhotoPrint;

// Adds the update element (calc priority 8) and the draw element (draw
// priority 26), which draws the breakdown and the score popups. The flash
// draws at draw priority 29.
RESULT PhotoPrint_Register(void);

// Removes the elements and the prints, lets play go and clears the print.
void PhotoPrint_Remove(void);

// Opens the shutter on the photo framed width by height pixels at center
// in the play area, with photo's score, in slot, unless it is open
// already, and shows the breakdown of the score. A width of 0 makes a
// blank photo.
void PhotoPrint_Show(
    int32_t slot, VEC3 center, int32_t width, int32_t height,
    const PHOTO_SCORE *photo);

// Returns whether the photo is captured this frame: from the shutter's
// first frame to its second.
bool PhotoPrint_IsCaptureFrame(void);
