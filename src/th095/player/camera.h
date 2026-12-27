#pragma once

#include "th095/photo/score.h"

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdint.h>

// Runs Aya's camera: its charge, the viewfinder that follows her or that
// aim moves and the photo that photo takes at full charge, which it hands
// to photo/print.

typedef enum {
    PLAYER_CAMERA_TRACKING = 0, // the viewfinder follows Aya while it charges
    PLAYER_CAMERA_CHARGING = 1, // aimed with the arrows, until photo is let go
    PLAYER_CAMERA_CAPTURED = 2, // the photo is taken; for 60 frames
    PLAYER_CAMERA_RECOVERING = 3, // charges again; tracks after 20 frames
    PLAYER_CAMERA_DISABLED = 4, // after the scene's last photo
} PLAYER_CAMERA_STATE;

typedef struct {
    PLAYER_CAMERA_STATE state;
    float charge; // 0 to 1; a photo takes 1
    // The viewfinder's middle, in the play area from its top middle.
    VEC3 finder_pos;
    VEC3 finder_size;
    int32_t photos; // the photos that scored
    int32_t photos_taken;
    // The scoring photos that end the scene; at 0, the first photo ends
    // it.
    int32_t photo_limit;
    PHOTO_SCORE photo; // the last photo's score; zero for a blank one
} PLAYER_CAMERA;

extern const PLAYER_CAMERA *const g_PlayerCamera;

// Loads photo.anm.
RESULT PlayerCamera_Load(void);

// Starts the camera tracking at half charge with its viewfinder's sprites,
// and adds the glyphs' draw element (draw priority 18).
RESULT PlayerCamera_Register(void);

// Removes the element and clears the camera.
void PlayerCamera_Remove(void);

// Runs one frame of the camera from the input, while Aya is alive.
void PlayerCamera_Update(void);

// Counts as a press of photo for the camera's next update, which starts
// aiming at full charge while photo stays held.
void PlayerCamera_RequestCapture(void);

// Adds a collected charge item's charge, up to full: 0.0016 plus 0.0002
// for each scoring photo once the last photo scored, 0.004 otherwise.
void PlayerCamera_CollectItem(void);

// Sets the scoring photos that end the scene, and the album's size.
void PlayerCamera_SetPhotoLimit(int32_t limit);

// Sets the position of the first photo target, which the tracking
// viewfinder turns toward, or no target for nullptr.
void PlayerCamera_SetTarget(const VEC3 *pos);
