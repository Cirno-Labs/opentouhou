#pragma once

#include "th095/anm.h"
#include "th095/frame_timer.h"

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdint.h>

// Runs Aya: her entry from below the play area, her movement at both
// speeds within it, her sprite and the hit that fails the scene.

// Holds player.anm, Aya's sprite.
#define PLAYER_ANM_SLOT 7
// Holds bullet.anm, whose scripts draw Aya's aim marker and her death.
#define PLAYER_EFFECT_ANM_SLOT 6

// Aya starts at y 400 of the play area. She, and the viewfinder that the
// arrows aim, stay within x -184 to 184 and y 32 to 436.
#define PLAYER_START_Y 400.0f
#define PLAYER_LIMIT_X 184.0f
#define PLAYER_LIMIT_TOP 32.0f
#define PLAYER_LIMIT_BOTTOM 436.0f

typedef enum {
    PLAYER_ENTERING = 0, // rises from y 480 to 400 over 60 frames
    PLAYER_ALIVE = 1,
    // Runs the game at half speed; the scene fails 30 frames on.
    PLAYER_DYING = 2,
    PLAYER_PHOTOS_DONE = 3, // stands still once the scene's photos are taken
} PLAYER_STATE;

// Tells how the aim button slows Aya and the camera's tracking.
typedef enum {
    PLAYER_AIM_OFF = 0,
    PLAYER_AIM_ON = 1, // aim is held: Aya moves at the focused speed
    // photo is held as well: Aya moves at 0.22 of the focused speed.
    PLAYER_AIM_SLOW = 2,
} PLAYER_AIM;

// Tells which way the arrows point.
typedef enum {
    PLAYER_DIRECTION_NONE = 0,
    PLAYER_DIRECTION_UP = 1,
    PLAYER_DIRECTION_DOWN = 2,
    PLAYER_DIRECTION_LEFT = 3,
    PLAYER_DIRECTION_RIGHT = 4,
    PLAYER_DIRECTION_UP_LEFT = 5,
    PLAYER_DIRECTION_UP_RIGHT = 6,
    PLAYER_DIRECTION_DOWN_LEFT = 7,
    PLAYER_DIRECTION_DOWN_RIGHT = 8,
} PLAYER_DIRECTION;

// Runs a step after the scene's last photo, given the frame of
// PLAYER_PHOTOS_DONE.
typedef void (*PLAYER_PHOTOS_DONE_FN)(int32_t frame);

typedef struct {
    ANM_VM vm; // Aya's sprite, drawn at pos while she is not dying
    PLAYER_STATE state;
    VEC3 pos; // in the play area, from its top middle
    // Hold player.sht's speeds, in pixels a frame.
    struct {
        float unfocused;
        float focused;
        float diagonal;
        float diagonal_focused;
    } speed;
    PLAYER_DIRECTION direction;
    PLAYER_AIM aim;
    // Scales Aya's next step: Player_SetMoveScale sets it, each update puts
    // it back to 1 once she has moved.
    float move_scale;
    // Half the size of the box that enemy bullets test, around pos.
    VEC3 hitbox_size;
    // Half the size of the box that collects charge items, around pos.
    VEC3 item_box_size;
    FRAME_TIMER state_timer; // since the state began, at the game speed
    ANM_ID aim_vm; // the aim marker of bullet.anm, while aim is held
    // Set once Aya has been dying for 30 frames, or by Player_Fail: the
    // scene failed.
    bool failed;
} PLAYER;

extern const PLAYER *const g_Player;

// Loads player.anm, bullet.anm and player.sht, which gives the speeds,
// the hitbox and the item box. A short player.sht fails the load.
RESULT Player_Load(void);

// Starts Aya entering, at the idle sprite, and adds the update element
// (calc priority 11) and the draw element (draw priority 11). Each update
// in PLAYER_PHOTOS_DONE calls photos_done, unless it is nullptr, before
// Aya's timer ticks.
RESULT Player_Register(PLAYER_PHOTOS_DONE_FN photos_done);

// Removes both elements, the aim marker and the VMs of both ANM files, and
// clears Aya.
void Player_Remove(void);

// Hits Aya if the box of size centered on pos, an enemy bullet, touches
// her hitbox while she is not dying: she starts dying, the game runs at
// half speed and her death effects start. Returns whether it hit her; th095
// has no graze, so a touch is all that a caller learns.
bool Player_HitIfTouching(VEC3 pos, VEC3 size);

// Hits Aya as Player_HitIfTouching does if her hitbox touches a laser
// from origin along angle, width wide and length long.
bool Player_HitIfOnLaser(VEC3 origin, float angle, float width, float length);

// Returns the angle from pos to Aya, or a quarter turn on her.
float Player_AngleFrom(VEC3 pos);

// Returns the direction of the arrows held in word, a diagonal for two
// arrows at once.
PLAYER_DIRECTION Player_ReadDirection(uint16_t word);

// Returns the step toward direction: axis along an axis, diagonal along
// both axes of a diagonal.
VEC2 Player_DirectionStep(
    PLAYER_DIRECTION direction, float axis, float diagonal);

// Scales Aya's step of her next update by scale, which that update puts
// back to 1.
void Player_SetMoveScale(float scale);

// Returns pos, in the play area from its top middle, on the screen.
VEC3 Player_ToScreen(VEC3 pos);

// Shows Aya holding the camera, toward sector: 0 for +x, then one for each
// eighth of a turn toward +y.
void Player_ShowCameraAim(int32_t sector);

// Shows Aya's idle sprite again.
void Player_ShowIdle(void);

// Stops Aya once the scene's last photo is taken, from frame 0 of
// PLAYER_PHOTOS_DONE.
void Player_FinishPhotos(void);

// Marks the scene failed, as Aya's death does 30 frames after her hit.
void Player_Fail(void);
