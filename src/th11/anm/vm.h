#pragma once

#include "th11/anm/file.h"
#include "th11/frame_timer.h"

#include "core/math/mat4.h"

#include <stdint.h>

// Runs animation scripts on VMs: their variables, interpolators and
// geometry. Each VM keeps its drawing state and a presentation identity.

#define ANM_INT_VAR_COUNT 6
#define ANM_FLOAT_VAR_COUNT 4

// Picks how an interpolator runs from its start to its goal: an ANM_EASE
// curve, or one of the special modes.
typedef enum {
    ANM_EASE_LINEAR = 0,
    ANM_EASE_IN2 = 1,
    ANM_EASE_IN3 = 2,
    ANM_EASE_IN4 = 3,
    ANM_EASE_OUT2 = 4,
    ANM_EASE_OUT3 = 5,
    ANM_EASE_OUT4 = 6,
    // Adds goal every frame.
    ANM_EASE_ADD = 7,
    // Uses control and velocity as the tangents.
    ANM_EASE_HERMITE = 8,
    ANM_EASE_IN_OUT2 = 9,
    ANM_EASE_IN_OUT3 = 10,
    ANM_EASE_IN_OUT4 = 11,
    ANM_EASE_OUT_IN2 = 12,
    ANM_EASE_OUT_IN3 = 13,
    ANM_EASE_OUT_IN4 = 14,
    ANM_EASE_ZERO = 15,
    ANM_EASE_ONE = 16,
    // Adds velocity every frame, and goal to velocity.
    ANM_EASE_ACCELERATE = 17,
} ANM_EASE;

// Runs up to three float components from start to goal over end_time
// frames; end_time is 0 while it does not run.
typedef struct {
    float start[3];
    float goal[3];
    float control[3];
    float velocity[3];
    FRAME_TIMER timer;
    int32_t end_time;
    // Holds an ANM_EASE.
    int32_t mode;
} ANM_INTERP_FLOAT;

// Runs up to three integer components as ANM_INTERP_FLOAT does. The eased
// steps truncate them.
typedef struct {
    int32_t start[3];
    int32_t goal[3];
    int32_t control[3];
    int32_t velocity[3];
    FRAME_TIMER timer;
    int32_t end_time;
    int32_t mode;
} ANM_INTERP_INT;

typedef enum {
    ANM_BLEND_ALPHA,
    ANM_BLEND_ADD,
    ANM_BLEND_SUBTRACT,
    ANM_BLEND_REPLACE,
    ANM_BLEND_INVERSE_DESTINATION,
    ANM_BLEND_MULTIPLY,
    ANM_BLEND_INVERSE_SOURCE,
} ANM_BLEND;

// Selects the geometry and projection of a VM.
typedef enum {
    // Rounds the edges.
    ANM_DRAW_MODE_UNROTATED = 0,
    // Rotates about z; rounds at angle 0.
    ANM_DRAW_MODE_ROTATED = 1,
    ANM_DRAW_MODE_UNROTATED_NO_ROUND = 2,
    // Rotates without rounding; screen UVs do not rotate.
    ANM_DRAW_MODE_ROTATED_ALT = 3,
    // Draws at the projected position, sized and turned.
    ANM_DRAW_MODE_PROJECTED = 4,
    // Projects the quad in 3D.
    ANM_DRAW_MODE_PROJECTED_3D = 5,
    // Draws as PROJECTED, faded by distance.
    ANM_DRAW_MODE_PROJECTED_FADED = 6,
    // Draws as PROJECTED_3D, faded per corner.
    ANM_DRAW_MODE_PROJECTED_3D_FADED = 7,
    // Draws the quad through the camera.
    ANM_DRAW_MODE_WORLD = 8,
    ANM_DRAW_MODE_STRIP = 9,
    ANM_DRAW_MODE_RING = 10,
    ANM_DRAW_MODE_FAN = 11,
    ANM_DRAW_MODE_STRIP_ALT = 12,
    ANM_DRAW_MODE_ARC = 13,
} ANM_DRAW_MODE;

// Places the sprite's center (0), its left or top edge (1) or its right or
// bottom edge (2) on the VM's position.
typedef enum {
    ANM_ANCHOR_CENTER,
    ANM_ANCHOR_START,
    ANM_ANCHOR_END,
} ANM_ANCHOR;

// Names a VM of the manager's lists; 0 names none.
typedef uint32_t ANM_ID;

// Holds one vertex of a strip or ring that the script builds.
typedef struct {
    VEC3 pos;
    float w;
    uint32_t color;
    float u;
    float v;
} ANM_VERTEX;

#define ANM_RING_SPOKES 31

// Holds the particles of ANM_DRAW_MODE_RING: a fan around the VM's
// position whose spokes drift in and out.
typedef struct {
    // Holds the center, the spokes, and the first spoke again to close the
    // fan, in screen pixels.
    ANM_VERTEX vertices[ANM_RING_SPOKES + 2];
    float radii[ANM_RING_SPOKES];
    // Gives what each frame adds to the radii.
    float drifts[ANM_RING_SPOKES];
    // Gives what each frame adds to every u and v.
    float uv_speed;
    float unused_speed;
} ANM_RING;

// Holds the stage camera as the stage published it last. ANM variables
// 10016-10021 read it, VMs that follow the scroll move by its scroll step,
// and the faded draws measure from its position.
typedef struct {
    VEC3 position;
    // Holds a unit vector.
    VEC3 direction;
    VEC3 scroll_step;
} ANM_STAGE_VIEW;

typedef struct ANM_VM ANM_VM;

typedef void (*ANM_VM_CALLBACK)(ANM_VM *vm);
typedef int32_t (*ANM_VM_UPDATE)(ANM_VM *vm);
typedef int32_t (*ANM_SPRITE_TRANSFORM)(ANM_VM *vm, int32_t sprite);

// Holds the state of one sprite that a script animates.
struct ANM_VM {
    // Stays nonzero while the VM is on a list of the manager.
    ANM_ID id;
    ANM_VM *next;
    ANM_VM *prev;
    ANM_VM *next_child;
    ANM_VM *prev_child;
    ANM_VM *next_in_layer;
    int32_t layer;
    VEC3 rotation;
    VEC3 rotation_speed;
    float scale_x;
    float scale_y;
    float scale_speed_x;
    float scale_speed_y;
    // Holds the size drawn before scaling. Anm_SetSprite sets it to the
    // sprite's size.
    float sprite_width;
    float sprite_height;
    // Holds the horizontal UV scroll, wrapped to [0, 1).
    float uv_scroll_x;
    // Holds the vertical UV scroll, wrapped to [0, 1).
    float uv_scroll_y;
    float uv_scroll_speed_x;
    float uv_scroll_speed_y;
    FRAME_TIMER time;
    ANM_INTERP_FLOAT pos_interp;
    ANM_INTERP_INT color_interp;
    ANM_INTERP_INT alpha_interp;
    ANM_INTERP_FLOAT rotation_interp;
    ANM_INTERP_FLOAT scale_interp;
    ANM_INTERP_INT color2_interp;
    ANM_INTERP_INT alpha2_interp;
    ANM_INTERP_FLOAT u_velocity_interp;
    ANM_INTERP_FLOAT v_velocity_interp;
    VEC2 uv[4];
    // Scales the 256-unit quad to the sprite.
    MAT4 matrix;
    // Adds the VM's scale and rotation to matrix.
    MAT4 draw_matrix;
    // Maps the quad to texture coordinates.
    MAT4 size_matrix;
    // Holds 0xAARRGGBB.
    uint32_t color;
    // Replaces color in the draw while use_color2 is set.
    uint32_t color2;
    // Holds 0 for none.
    int16_t pending_interrupt;
    // Holds the file slot of the sprite, or -1 for none.
    int32_t file;
    // Holds the file slot of the script.
    int32_t script_file;
    // Holds the script's integer variables.
    int32_t int_vars[ANM_INT_VAR_COUNT];
    // Holds the script's float variables.
    float float_vars[ANM_FLOAT_VAR_COUNT];
    VEC3 pos;
    // Holds the position that spawns and moves from outside the script set.
    // The draw adds it to pos, and opcode 83 moves it into pos.
    VEC3 pos_offset;
    // Holds a child's parent position, set as it spawns.
    VEC3 origin;
    // Holds the vertices of a strip or arc. vm owns them.
    ANM_VERTEX *strip;
    // Counts the vertex pairs allocated in strip.
    int32_t strip_capacity;
    // Holds the particles of ANM_DRAW_MODE_RING. vm owns them.
    ANM_RING *ring;
    bool visible;
    // Draws the VM only while visible is set too.
    bool shown;
    bool rotation_changed;
    bool scale_changed;

    // Keeps the cached transform instead of rebuilding it.
    bool transform_locked;
    // Holds an ANM_BLEND.
    uint8_t blend_mode;
    // Makes opcodes 48 and 56 move origin instead of pos.
    bool move_origin;
    bool flip_x;
    bool flip_y;
    // Disables depth writes while the stage draws this VM.
    bool disable_depth_write;
    // Stops the script until an interrupt arrives.
    bool stopped;
    // Adds the stage scroll to pos_offset every frame.
    bool follow_scroll;
    bool use_color2;
    // Makes Anm_Step do nothing while set.
    bool paused;
    // Holds an ANM_ANCHOR.
    uint8_t anchor_x;
    // Holds an ANM_ANCHOR.
    uint8_t anchor_y;
    // Holds an ANM_DRAW_MODE.
    uint8_t draw_mode;
    // Makes the manager remove the VM at its next update.
    bool removing;
    // Makes the player's bullets turn the sprite to their heading. Opcode 82
    // sets it.
    bool flag_27;
    // Holds the flag that opcode 85 sets.
    bool flag_28;
    // Runs at full speed while the game is slowed.
    bool full_speed;
    // Draws from the game's generator instead of the effect generator.
    bool game_random;
    // Samples the nearest texel instead of four.
    bool point_filter;
    // Draws text without its shadow.
    bool plain_text;
    // Recalculates UVs from the quad every step.
    bool dynamic_uv;
    // Holds the time where the last interrupt was taken, for opcode 81 to
    // return to.
    FRAME_TIMER interrupt_return_time;
    int32_t interrupt_return_pc;
    // Holds the time when the sprite was last set.
    int32_t sprite_time;
    // Holds -1 for none.
    int16_t sprite;
    int16_t script_index;
    ANM_SCRIPT *script;
    // Holds -1 once the script ended.
    int32_t pc;
    const ANM_SPRITE *sprite_data;
    // Runs before each step on a list.
    ANM_VM_CALLBACK on_tick;
    // Runs before each draw from a layer.
    ANM_VM_CALLBACK on_draw;
    // Passes data to on_draw. vm does not own it.
    void *draw_arg;
    // Runs after state advances; nonzero ends the VM.
    ANM_VM_UPDATE on_update;
    ANM_SPRITE_TRANSFORM transform_sprite;
    uint8_t font_width;
    uint8_t font_height;
    // Identifies one presentation lifetime.
    uint32_t presentation_generation;
};

// Keeps a copy of view as the stage camera of ANM_STAGE_VIEW.
void Anm_SetStageView(const ANM_STAGE_VIEW *view);

// Returns the stage camera that Anm_SetStageView set last.
const ANM_STAGE_VIEW *Anm_GetStageView(void);

// Renews vm's presentation identity, so that the draw does not blend it
// with the frame before. Call it after copying a VM or teleporting it.
void Anm_RenewPresentation(ANM_VM *vm);

// Resets vm and keeps its pos_offset and layer. vm then has no script,
// draws in opaque white at scale one with color2 zero, and draws from the
// game's generator.
void Anm_InitVm(ANM_VM *vm);

// Starts script of the file in slot on vm and runs its first frame, without
// clearing vm's other state. Resets the script flags and the interpolators.
// Changes nothing when the script is not loaded.
void Anm_ChangeScript(ANM_VM *vm, int32_t slot, int32_t script);

// Resets vm with Anm_InitVm and starts script of the file in slot on it,
// running its first frame at once. Without a loaded script at that number,
// clears all of vm.
void Anm_StartScript(ANM_VM *vm, int32_t slot, int32_t script);

// Moves vm's pos from where it is to goal over end_time frames along mode,
// as the script's position interpolation does.
void Anm_EasePos(ANM_VM *vm, int32_t end_time, ANM_EASE mode, VEC3 goal);

// Scales vm from start to goal, each x then y, over end_time frames along
// mode.
void Anm_EaseScale(
    ANM_VM *vm, int32_t end_time, ANM_EASE mode, const float start[2],
    const float goal[2]);

// Starts interp on the first count components of start, to those of goal,
// over end_time frames along mode, with no tangents. An end_time of 0 or
// below never ends.
void Anm_StartInterp(
    ANM_INTERP_FLOAT *interp, int32_t end_time, ANM_EASE mode,
    const float *start, const float *goal, int32_t count);

// Advances interp by one frame at speed and writes its count components to
// out: goal once it reaches its end, which stops it (start for
// ANM_EASE_ADD).
void Anm_StepInterp(
    ANM_INTERP_FLOAT *interp, int32_t count, float *out, float speed);

// Returns how far an interpolator in mode is after elapsed of its end
// frames, from 0 to 1.
float Anm_Ease(int32_t mode, float elapsed, float end);

// Shows sprite of vm's file on vm. Changes nothing when the file is not
// loaded or has no such sprite.
void Anm_SetSprite(ANM_VM *vm, int32_t sprite);

// Shows sprite of the file in slot on vm, which takes that file. Changes
// nothing when the file is not loaded or has no such sprite.
void Anm_SetSpriteFrom(ANM_VM *vm, int32_t slot, int32_t sprite);

// Runs vm's script for one frame at GameTime_GetSpeed, unless paused is
// set. Returns true once the script has ended.
bool Anm_Step(ANM_VM *vm);
