#pragma once

#include "th11/anm.h"
#include "th11/player/shot_type.h"

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdint.h>

// Moves the player in 1/128 pixel units and runs the partner's options:
// where they sit, how they follow the player and their animations.

#define PLAYER_OPTION_COUNT 8
#define PLAYER_ANM_SLOT 7

// Tells what the player is doing, as the host keeps it.
typedef enum {
    PLAYER_MODE_RESPAWNING = 0,
    PLAYER_MODE_ALIVE = 1,
    PLAYER_MODE_DYING = 2,
    // Clears the bullets after 15 frames and cannot be hit.
    PLAYER_MODE_CLEARING = 3,
    // Holds 8 frames after a hit, in which a special saves the player.
    PLAYER_MODE_HIT = 4,
} PLAYER_MODE;

// Marks the player flags that the specials and the stage clear set.
typedef enum {
    // Spares the player from lasers while Yukari's special runs.
    PLAYER_FLAG_SPARED = 0x2,
    // Keeps Nitori's special armed; clearing it detonates the special.
    PLAYER_FLAG_ARMED = 0x4,
    // Pulls the options in once the stage is cleared.
    PLAYER_FLAG_CLEARED = 0x8,
} PLAYER_FLAG;

// Holds a position or a step in 1/128 pixel units.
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

// Tells where Yukari's double tap to wrap across the play area stands.
typedef enum {
    PLAYER_WRAP_NONE,
    // The first tap is held; letting go makes it ready.
    PLAYER_WRAP_LEFT_HELD,
    // A second tap within 8 frames starts the wrap.
    PLAYER_WRAP_LEFT_READY,
    PLAYER_WRAP_RIGHT_HELD,
    PLAYER_WRAP_RIGHT_READY,
    // The player flies left for up to 45 frames, coming in from the right.
    PLAYER_WRAP_LEFT = 99,
    PLAYER_WRAP_RIGHT = 100,
} PLAYER_WRAP_STATE;

typedef struct {
    bool active;
    // Puts the option on its target next frame instead of easing there.
    bool jump;
    // Records that Yukari's orbit put the option across the side edge.
    bool wrapped;
    PLAYER_POINT target;
    PLAYER_POINT pos;
    // Holds the offsets from the player, unfocused then focused. Patchouli's
    // five modes follow.
    PLAYER_POINT offsets[7];
    VEC2 polar[2]; // Aya's angle and radius, unfocused then focused
    // Holds Yukari's orbit angle or Aya's aim.
    float angle;
    int32_t index;
    ANM_ID vm;
    // Shows the glow of full power.
    ANM_ID full_power_vm;
} PLAYER_OPTION;

typedef struct {
    // Holds the buttons held this frame.
    uint16_t word;
    // Holds the buttons pressed this frame.
    uint16_t pressed;
    // Counts the frames since the player's state began; focus stays off for
    // the first 4.
    int32_t age;
    // Allows focus and wraps; the player moves either way.
    bool enabled;
    // Stops wraps and Patchouli's mode changes, as dialogue does.
    bool blocked;
    // Leans with the other set of the character's scripts; the player sets
    // it while PLAYER_FLAG_SPARED is on.
    bool alternate_animation;
    // Pulls the options into the player; they go after 30 frames.
    bool collapse_options;
} PLAYER_MOVEMENT_INPUT;

typedef struct {
    const SHOT_TYPE *shot_type;
    // Points at the character's animation, which leans as it moves.
    ANM_VM *primary;
    PLAYER_POINT fixed_pos;
    // Holds fixed_pos in pixels.
    VEC3 pos;
    VEC3 velocity;
    // Holds the velocity of the last frame that moved.
    VEC3 remembered_velocity;
    PLAYER_POINT step;
    // Holds the shot type's speeds in 1/128 pixel units a frame.
    struct {
        int32_t unfocused;
        int32_t focused;
        int32_t diagonal;
        int32_t diagonal_focused;
    } speed;
    PLAYER_DIRECTION direction;
    PLAYER_POINT previous_step;
    bool focused;
    // Shows the hitbox marker while focused.
    ANM_ID focus_vm;
    PLAYER_WRAP_STATE wrap;
    int32_t wrap_frames;
    int32_t option_count;
    // Holds the percentage of the way the options ease each frame.
    int32_t option_ease;
    // Counts Suika's frames standing still without shooting.
    int32_t still_frames;
    // Counts Aya's frames moving without shooting.
    int32_t moving_frames;
    // Holds Patchouli's option mode, 0 to 4.
    int32_t mode;
    // Holds Aya's aim, which turns toward the direction of movement.
    float aim_angle;
    int32_t collapse_frames;
    PLAYER_OPTION options[PLAYER_OPTION_COUNT];
} PLAYER_MOVEMENT;

// Creates the movement at the bottom of the play area and sets the session's
// power limits from the shot type. Fails if the session's choices or the
// shot type's power limits are invalid.
RESULT Player_CreateMovement(
    PLAYER_MOVEMENT *movement, const SHOT_TYPE *shot_type, ANM_VM *primary);

// Removes the option and focus animations and clears movement.
void Player_DestroyMovement(PLAYER_MOVEMENT *movement);

// Moves the player and the options for one frame. Returns true while Suika
// attracts the items, after 10 frames still without shooting.
bool Player_UpdateMovement(
    PLAYER_MOVEMENT *movement, const PLAYER_MOVEMENT_INPUT *input);

// Puts the player at pos.
void Player_SetMovementPosition(PLAYER_MOVEMENT *movement, PLAYER_POINT pos);

// Puts the player at pos and lets the options jump to their places.
void Player_PlaceMovement(PLAYER_MOVEMENT *movement, VEC3 pos);

// Restores the position, focus and mode that a replay keeps. A nonzero mode
// recreates the options.
void Player_RestoreMovement(
    PLAYER_MOVEMENT *movement, PLAYER_POINT position, bool focused,
    int32_t mode);

// Sets the options to the session's power, and restarts their full-power
// glows at full power.
void Player_RefreshOptions(PLAYER_MOVEMENT *movement);

// Sends interrupt 2 to the animations of every option and restarts the
// collapse count.
void Player_ResetOptions(PLAYER_MOVEMENT *movement);

// Pulls every option into the player, as a cleared stage does, and
// restarts the collapse count.
void Player_CollapseOptions(PLAYER_MOVEMENT *movement);

// Forgets the last step, so the next one leans the character anew.
void Player_ResetPreviousStep(PLAYER_MOVEMENT *movement);
