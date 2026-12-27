#pragma once

#include "th095/photo/score.h"

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdint.h>

// Runs Aya's camera: its charge, the viewfinder that follows her or that
// aim moves, the photo that photo takes at full charge and the shutter
// that holds play while the photo is shown.

// Holds photo.anm, the viewfinder's sprites.
#define PLAYER_CAMERA_ANM_SLOT 9

typedef enum {
    PLAYER_CAMERA_TRACKING = 0, // the viewfinder follows Aya while it charges
    PLAYER_CAMERA_CHARGING = 1, // aimed with the arrows, until photo is let go
    PLAYER_CAMERA_CAPTURED = 2, // the photo is taken; for 60 frames
    PLAYER_CAMERA_RECOVERING = 3, // charges again; tracks after 20 frames
    PLAYER_CAMERA_DISABLED = 4, // after the scene's last photo
} PLAYER_CAMERA_STATE;

typedef enum {
    PLAYER_CAMERA_SHUTTER_CLOSED = 0,
    // From the photo to the next frame of the shutter: play holds and the
    // viewfinder hides.
    PLAYER_CAMERA_SHUTTER_OPEN = 1,
    PLAYER_CAMERA_SHUTTER_SHOWING = 2, // the photo is shown; play still holds
} PLAYER_CAMERA_SHUTTER;

typedef struct {
    PLAYER_CAMERA_STATE state;
    float charge; // 0 to 1; a photo takes 1
    // The viewfinder's middle, in the play area from its top middle.
    VEC3 finder_pos;
    int32_t photos; // the photos that scored
    int32_t photos_taken;
    // The scoring photos that end the scene; at 0, the first photo ends
    // it.
    int32_t photo_limit;
    PLAYER_CAMERA_SHUTTER shutter;
    PHOTO_SCORE photo; // the last photo's score; zero for a blank one
} PLAYER_CAMERA;

extern const PLAYER_CAMERA *const g_PlayerCamera;

// Loads photo.anm.
RESULT PlayerCamera_Load(void);

// Starts the camera tracking at half charge with its viewfinder's sprites,
// and adds the shutter's update element (calc priority 8) and the glyphs'
// draw element (draw priority 18). The shutter's flash draws at draw
// priority 29.
RESULT PlayerCamera_Register(void);

// Removes both elements, lets play go and clears the camera.
void PlayerCamera_Remove(void);

// Runs one frame of the camera from the input, while Aya is alive.
void PlayerCamera_Update(void);

// Adds a collected charge item's charge, up to full: 0.0016 plus 0.0002
// for each scoring photo once the last photo scored, 0.004 otherwise.
void PlayerCamera_CollectItem(void);

// Sets the scoring photos that end the scene.
void PlayerCamera_SetPhotoLimit(int32_t limit);

// Sets the position of the first photo target, which the tracking
// viewfinder turns toward, or no target for nullptr.
void PlayerCamera_SetTarget(const VEC3 *pos);

// Returns whether the photo is captured this frame: set from the
// shutter's first frame to its second.
bool PlayerCamera_IsCaptureFrame(void);
