#pragma once

#include "th11/anm.h"
#include "th11/player/shot_type.h"

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdint.h>

// Owns fixed player movement and the eight partner options.
// Borrows the shot type and primary animation from the player controller.

#define PLAYER_OPTION_COUNT 8
#define PLAYER_ANM_SLOT 7

typedef struct {
    int32_t x;
    int32_t y;
} PLAYER_POINT;

typedef enum {
    PLAYER_DIRECTION_STILL,
    PLAYER_DIRECTION_UP,
    PLAYER_DIRECTION_DOWN,
    PLAYER_DIRECTION_LEFT,
    PLAYER_DIRECTION_RIGHT,
    PLAYER_DIRECTION_UP_LEFT,
    PLAYER_DIRECTION_UP_RIGHT,
    PLAYER_DIRECTION_DOWN_LEFT,
    PLAYER_DIRECTION_DOWN_RIGHT,
} PLAYER_DIRECTION;

typedef enum {
    PLAYER_WRAP_NONE,
    PLAYER_WRAP_LEFT_HELD,
    PLAYER_WRAP_LEFT_READY,
    PLAYER_WRAP_RIGHT_HELD,
    PLAYER_WRAP_RIGHT_READY,
    PLAYER_WRAP_LEFT = 99,
    PLAYER_WRAP_RIGHT = 100,
} PLAYER_WRAP_STATE;

typedef struct {
    bool active;
    bool jump;
    bool wrapped;
    PLAYER_POINT target;
    PLAYER_POINT pos;
    PLAYER_POINT offsets[7];
    VEC2 polar[2]; // angle and radius, unfocused then focused
    float angle;
    int32_t index;
    ANM_ID vm;
    ANM_ID full_power_vm;
} PLAYER_OPTION;

typedef struct {
    uint16_t word;
    uint16_t pressed;
    int32_t age; // current auxiliary player timer, not the stage clock
    bool enabled; // enables focus and wrap initiation; movement still runs
    bool blocked; // blocks wrap initiation and mode changes during dialogue
    bool alternate_animation;
    bool collapse_options;
} PLAYER_MOVEMENT_INPUT;

typedef struct {
    const SHOT_TYPE *shot_type;
    ANM_VM *primary;
    PLAYER_POINT fixed_pos; // units of 1/128 pixel
    VEC3 pos;
    VEC3 velocity;
    VEC3 remembered_velocity;
    PLAYER_POINT step;
    struct {
        int32_t unfocused;
        int32_t focused;
        int32_t diagonal;
        int32_t diagonal_focused;
    } speed;
    PLAYER_DIRECTION direction;
    PLAYER_POINT previous_step;
    bool focused;
    ANM_ID focus_vm;
    PLAYER_WRAP_STATE wrap;
    int32_t wrap_frames;
    int32_t option_count;
    int32_t option_ease;
    int32_t still_frames;
    int32_t moving_frames;
    int32_t mode;
    float aim_angle;
    int32_t collapse_frames;
    PLAYER_OPTION options[PLAYER_OPTION_COUNT];
} PLAYER_MOVEMENT;

// Creates movement at (0,400) and installs the shot's Session power limits.
// Requires empty or uninitialized storage and valid Session choices. Failure
// leaves movement empty and preserves the previous power limits.
RESULT Player_CreateMovement(
    PLAYER_MOVEMENT *movement, const SHOT_TYPE *shot_type, ANM_VM *primary);

// Removes owned option and focus animations and clears movement. Keeps the
// borrowed shot type, primary animation and their files unchanged.
void Player_DestroyMovement(PLAYER_MOVEMENT *movement);

// Moves the player and options from an actual controller frame. Returns
// Suika's item-attraction condition for the controller to consume at once.
bool Player_UpdateMovement(
    PLAYER_MOVEMENT *movement, const PLAYER_MOVEMENT_INPUT *input);

// Sets the exact fixed position and its floating XY, preserving Z.
void Player_SetMovementPosition(PLAYER_MOVEMENT *movement, PLAYER_POINT pos);

// Restores replay position, focus and mode. A nonzero mode clears the
// option count and refreshes the actual options twice in native order.
void Player_RestoreMovement(
    PLAYER_MOVEMENT *movement, PLAYER_POINT position, bool focused,
    int32_t mode);

// Refreshes options from valid Session power and the shot's loaded layout.
// Recreates full-power glows even when the option count stays unchanged.
void Player_RefreshOptions(PLAYER_MOVEMENT *movement);

// Signals both animations of every option with event 2 and clears the
// collapse counter. The controller also clears its collapse input.
void Player_ResetOptions(PLAYER_MOVEMENT *movement);

// Clears the remembered movement step after a special animation change.
void Player_ResetPreviousStep(PLAYER_MOVEMENT *movement);
