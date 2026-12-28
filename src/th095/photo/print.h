#pragma once

#include "th095/photo/score.h"

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdint.h>

// Runs the photo after the camera takes it: the shutter that holds play
// while the photo shows, its flash and the score that a scoring photo
// adds; the print of the photo's frame, which flies to its place in the
// album beside the play area; the breakdown of its score beside it; and
// the album's stars, one per photo of the scene's limit.

// Holds photo.anm, which the camera loads; its first textures take the
// prints.
#define PHOTO_PRINT_ANM_SLOT 9
// Holds front.anm, which the HUD loads; it has the album's stars.
#define PHOTO_PRINT_FRONT_SLOT 5

// The numbered photos take slots 0 to 9, five down each side of the play
// area; a photo that does not score takes slot 10, outside the album.
#define PHOTO_PRINT_UNNUMBERED 10
#define PHOTO_PRINT_NO_SLOT -1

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

// Removes the elements, the prints and the stars, lets play go and clears
// the print.
void PhotoPrint_Remove(void);

// Sets the photos of the scene's limit, which the album shows a star for.
void PhotoPrint_SetAlbumSize(int32_t photos);

// Runs the album's prints for one frame, for the scene to keep them
// moving once its other calcs stop.
void PhotoPrint_StepAlbum(void);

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

// Returns the score of the photo of slot in this run, 0 when it has none.
// The result screen shows it.
int32_t PhotoPrint_GetScore(int32_t slot);

// Returns the slot of the run's best photo, the first of the highest
// score, any slot when none scored.
int32_t PhotoPrint_FindBestShot(void);

// Starts or stops the pulse of the print of slot in the album.
void PhotoPrint_Pulse(int32_t slot, bool on);

// Saves the photo of slot as the scene's best shot: its print's pixels,
// its score, the card's name and the time that it was taken go to the
// best shot file and to the scene's record.
void PhotoPrint_SaveBestShot(int32_t slot);
