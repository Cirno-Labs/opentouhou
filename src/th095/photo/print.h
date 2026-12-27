#pragma once

#include "th095/photo/score.h"

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdint.h>

// Runs the photo after the camera takes it: the shutter that holds play
// while the photo shows, its flash, and the score that a scoring photo
// adds.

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

// Adds the shutter's update element (calc priority 8). The flash draws at
// draw priority 29.
RESULT PhotoPrint_Register(void);

// Removes the element, lets play go and clears the print.
void PhotoPrint_Remove(void);

// Opens the shutter on the photo framed width by height pixels at center
// in the play area, with photo's score, unless it is open already. A
// width of 0 makes a blank photo.
void PhotoPrint_Show(
    VEC3 center, int32_t width, int32_t height, const PHOTO_SCORE *photo);

// Returns whether the photo is captured this frame: from the shutter's
// first frame to its second.
bool PhotoPrint_IsCaptureFrame(void);
