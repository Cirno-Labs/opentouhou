#pragma once

#include "th10/anm/file.h"
#include "th10/frame_timer.h"

#include "core/math/mat4.h"
#include "stg/random.h"

#include <stdint.h>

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
    ANM_EASE_ADD = 7, // adds goal every frame
    ANM_EASE_HERMITE = 8, // control and velocity are the tangents
    ANM_EASE_IN_OUT2 = 9,
    ANM_EASE_IN_OUT3 = 10,
    ANM_EASE_IN_OUT4 = 11,
    ANM_EASE_OUT_IN2 = 12,
    ANM_EASE_OUT_IN3 = 13,
    ANM_EASE_OUT_IN4 = 14,
    ANM_EASE_ZERO = 15,
    ANM_EASE_ONE = 16,
    ANM_EASE_ACCELERATE = 17, // adds velocity, and goal to velocity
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
    int32_t mode; // ANM_EASE
} ANM_INTERP_FLOAT;

// The same for integer components, which the eased steps truncate.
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
} ANM_BLEND;

// Picks the draw of a VM (draw.h). The projected modes go through the
// camera that Anm_SetCamera set.
typedef enum {
    ANM_DRAW_MODE_UNROTATED = 0, // with rounded edges
    ANM_DRAW_MODE_ROTATED = 1, // as UNROTATED_NO_ROUND without z rotation
    ANM_DRAW_MODE_UNROTATED_NO_ROUND = 2,
    ANM_DRAW_MODE_ROTATED_ALT = 3, // drawn as ROTATED
    ANM_DRAW_MODE_PROJECTED = 4, // the projected position, sized and turned
    ANM_DRAW_MODE_PROJECTED_3D = 5, // the quad projected in 3D
    ANM_DRAW_MODE_PROJECTED_FADED = 6, // PROJECTED, faded by distance
    ANM_DRAW_MODE_PROJECTED_3D_FADED = 7, // PROJECTED_3D, faded per corner
    ANM_DRAW_MODE_WORLD = 8, // the quad drawn through the camera
    ANM_DRAW_MODE_STRIP = 9,
    ANM_DRAW_MODE_RING = 10,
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

// One vertex of a strip or ring that the script builds.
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
    // The center, the spokes, and the first spoke again to close the fan;
    // positions in screen pixels.
    ANM_VERTEX vertices[ANM_RING_SPOKES + 2];
    float radii[ANM_RING_SPOKES];
    float drifts[ANM_RING_SPOKES]; // added to the radii every frame
    float uv_speed; // added to every u and v every frame
    float unused_speed;
} ANM_RING;

// The stage camera as the stage published it last: variables 10016-10018
// read its position and 10019-10021 its direction, VMs that follow the
// scroll move by its scroll step every frame, and the faded draws measure
// from its position.
typedef struct {
    VEC3 position;
    VEC3 direction; // normalized
    VEC3 scroll_step;
} ANM_STAGE_VIEW;

typedef struct ANM_VM ANM_VM;

typedef void (*ANM_VM_CALLBACK)(ANM_VM *vm);

// Holds the state of one sprite that a script animates.
struct ANM_VM {
    ANM_ID id; // nonzero while on a list of the manager
    // The manager's list; the child list, which starts at the parent; the
    // next VM of the same draw layer.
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
    // The size drawn before scaling; Anm_SetSprite sets it to the sprite's.
    float sprite_width;
    float sprite_height;
    float uv_scroll_x;
    float uv_scroll_y; // wrapped to [0, 1)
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
    // matrix scales the 256-unit quad to the sprite; draw_matrix adds the
    // VM's scale and rotation; size_matrix maps the quad to the sprite's
    // texture coordinates.
    MAT4 matrix;
    MAT4 draw_matrix;
    MAT4 size_matrix;
    uint32_t color; // 0xAARRGGBB
    uint32_t color2; // drawn instead of color while use_color2 is set
    int16_t pending_interrupt; // 0 for none
    int32_t file; // the ANM slot of the script and sprite; -1 for none
    // Variables 10000-10003, 10008 and 10009, and 10004-10007.
    int32_t int_vars[ANM_INT_VAR_COUNT];
    float float_vars[ANM_FLOAT_VAR_COUNT];
    VEC3 pos;
    VEC3 pos_offset; // where spawns and moves from outside the script place
                     // it; added to pos; opcode 83 moves it into pos
    VEC3 origin; // a child's parent position, set on spawning
    ANM_VERTEX *strip; // the vertices of ANM_DRAW_MODE_STRIP, owned
    ANM_RING *ring; // the particles of ANM_DRAW_MODE_RING, owned
    bool visible;
    bool shown; // drawn only with visible set too
    bool rotation_changed;
    bool scale_changed;
    uint8_t blend_mode; // ANM_BLEND
    bool move_origin; // opcodes 48 and 56 move origin instead of pos
    bool flip_x;
    bool flip_y;
    bool flag_11; // set by opcode 73; nothing reads it
    bool stopped; // waiting for an interrupt
    bool follow_scroll; // adds the stage scroll to pos_offset every frame
    bool use_color2;
    bool paused; // Anm_Step does nothing while set
    uint8_t anchor_x; // ANM_ANCHOR
    uint8_t anchor_y;
    uint8_t draw_mode; // ANM_DRAW_MODE
    bool removing; // removed by the manager at its next update
    // Set by opcode 82: the player's bullets turn the sprite to their
    // heading.
    bool flag_27;
    bool flag_28; // set by opcode 85; nothing reads it
    bool full_speed; // runs at full speed while the game is slowed
    // Draws from the game's generator instead of the effect generator.
    bool game_random;
    bool point_filter; // samples the nearest texel instead of four
    bool plain_text; // text.h draws text without its shadow
    // Where the last interrupt was taken, for opcode 81 to return to.
    FRAME_TIMER interrupt_return_time;
    int32_t interrupt_return_pc;
    int32_t sprite_time; // time when the sprite was last set
    int16_t sprite; // -1 for none
    int16_t script_index;
    ANM_SCRIPT *script;
    int32_t pc; // -1 once the script ended
    const ANM_SPRITE *sprite_data;
    ANM_VM_CALLBACK on_tick; // runs before each step on a list
    ANM_VM_CALLBACK on_draw; // runs before each draw from a layer
    uint8_t font_width;
    uint8_t font_height;
    // Identifies one presentation lifetime. Exclude it from simulation hashes
    // and saves.
    uint32_t presentation_generation;
};

// The generator of effects and of the scripts' random draws, read-only
// outside this module.
extern const RANDOM_STATE *const g_EffectRandom;

// Seeds the effect generator.
void Anm_EffectRandomSeed(uint16_t seed);

// Returns the next 16-bit value of the effect generator.
uint16_t Anm_EffectRandomU16(void);

// Returns the next 32-bit value of the effect generator.
uint32_t Anm_EffectRandomU32(void);

// Returns a value below range from the effect generator.
uint32_t Anm_EffectRandomU32InRange(uint32_t range);

// Returns a float from 0 up to 1 from the effect generator.
float Anm_EffectRandomF32(void);

// Returns a float from -1 up to 1 from the effect generator.
float Anm_EffectRandomF32Signed(void);

void Anm_SetStageView(const ANM_STAGE_VIEW *view);
const ANM_STAGE_VIEW *Anm_GetStageView(void);

// Renews the presentation identity after copying a VM or teleporting it.
// Does not change animation state or consume random values.
void Anm_RenewPresentation(ANM_VM *vm);

// Sets vm up as new, keeping its pos_offset and layer: white, unscaled, shown
// and visible, drawing from the game's generator, with no script.
void Anm_InitVm(ANM_VM *vm);

// Like Anm_StartScript, with a smaller reset: vm turns white, stops its
// interpolations, takes back a horizontal flip into its scale and clears its
// flags but shown; it keeps its other state.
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
// frames, from 0 to 1, as the original's easing table: the elapsed
// fraction for the modes that are no curve.
float Anm_Ease(int32_t mode, float elapsed, float end);

// Shows sprite of vm's file on vm. Changes nothing when the file is not
// loaded or has no such sprite.
void Anm_SetSprite(ANM_VM *vm, int32_t sprite);

// Shows sprite of the file in slot on vm, which takes that file
// (0x0043e5a0). Changes nothing when the file is not loaded or has no such
// sprite.
void Anm_SetSpriteFrom(ANM_VM *vm, int32_t slot, int32_t sprite);

// Runs vm's script for one frame at GameTime_GetSpeed, unless paused is
// set. Returns true once the script has ended.
bool Anm_Step(ANM_VM *vm);
