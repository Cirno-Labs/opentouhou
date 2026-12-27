#pragma once

#include "th095/anm/file.h"
#include "th095/frame_timer.h"

#include "core/math/mat4.h"
#include "core/math/vec.h"
#include "stg/random.h"

#include <stdint.h>

#define ANM_INT_VAR_COUNT 6
#define ANM_FLOAT_VAR_COUNT 4

// Picks how an interpolation runs from its start to its goal.
typedef enum {
    ANM_EASE_LINEAR = 0,
    ANM_EASE_IN2 = 1,
    ANM_EASE_IN3 = 2,
    ANM_EASE_IN4 = 3,
    ANM_EASE_OUT2 = 4,
    ANM_EASE_OUT3 = 5,
    ANM_EASE_OUT4 = 6,
} ANM_EASE;

// Names the interpolations of a VM, in the order that a step runs them.
typedef enum {
    ANM_INTERP_POS,
    ANM_INTERP_COLOR,
    ANM_INTERP_ALPHA,
    ANM_INTERP_ROTATION,
    ANM_INTERP_SCALE,
    ANM_INTERP_COLOR2,
    ANM_INTERP_ALPHA2,
    ANM_INTERP_COUNT,
} ANM_INTERP;

// Picks the blend of a VM. A draw keeps the blend that the draw before it
// set when its own mode sets none.
typedef enum {
    ANM_BLEND_ALPHA,
    ANM_BLEND_ADD,
    ANM_BLEND_ADD_WORLD, // ANM_BLEND_ADD for ANM_DRAW_MODE_WORLD only
    ANM_BLEND_KEEP, // sets none
} ANM_BLEND;

// Picks the draw of a VM (draw.h).
typedef enum {
    ANM_DRAW_MODE_UNROTATED = 0, // with rounded edges
    ANM_DRAW_MODE_ROTATED = 1,
    ANM_DRAW_MODE_UNROTATED_NO_ROUND = 2,
    ANM_DRAW_MODE_ROTATED_ALT = 3, // drawn as ROTATED
    ANM_DRAW_MODE_PROJECTED = 4, // the projected position, sized and turned
    ANM_DRAW_MODE_PROJECTED_3D = 5, // the quad projected in 3D
    ANM_DRAW_MODE_PROJECTED_FADED = 6, // PROJECTED, faded by distance
    ANM_DRAW_MODE_PROJECTED_3D_FADED = 7, // PROJECTED_3D, faded per corner
    ANM_DRAW_MODE_WORLD = 8, // the quad drawn through the camera
    ANM_DRAW_MODE_STRIP = 9,
    ANM_DRAW_MODE_RING = 10, // a fan, without depth writes
} ANM_DRAW_MODE;

// Places the sprite's center (0), its left or top edge (1) or its right or
// bottom edge (2) on the VM's position.
typedef enum {
    ANM_ANCHOR_CENTER,
    ANM_ANCHOR_START,
    ANM_ANCHOR_END,
} ANM_ANCHOR;

// Names a VM of the manager's list (lists.h); 0 names none.
typedef uint32_t ANM_ID;

// One vertex of a strip or ring that the script builds; positions in
// screen pixels.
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
    // The center, the spokes, and the first spoke again to close the fan.
    ANM_VERTEX vertices[ANM_RING_SPOKES + 2];
    float radii[ANM_RING_SPOKES + 2];
    float drifts[ANM_RING_SPOKES + 2]; // added to the radii every frame
    float uv_speed_x; // added to every u every frame
    float uv_speed_y; // added to every v every frame
} ANM_RING;

typedef struct ANM_VM ANM_VM;

typedef void (*ANM_VM_CALLBACK)(ANM_VM *vm);

// Holds the state of one sprite that a script animates.
struct ANM_VM {
    ANM_ID id; // nonzero while on the manager's list
    // The manager's list, and the next VM of the same draw layer.
    ANM_VM *next;
    ANM_VM *prev;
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
    FRAME_TIMER wait;
    FRAME_TIMER interp_time[ANM_INTERP_COUNT];
    FRAME_TIMER interp_end[ANM_INTERP_COUNT]; // 0 while it does not run
    uint8_t interp_mode[ANM_INTERP_COUNT]; // ANM_EASE
    // Variables 10000-10003, 10008 and 10009, and 10004-10007.
    int32_t int_vars[ANM_INT_VAR_COUNT];
    float float_vars[ANM_FLOAT_VAR_COUNT];
    VEC3 pos;
    VEC3 pos_offset; // where spawns place it; added to pos; opcode 83
                     // moves it into pos
    VEC3 origin; // opcodes 48 and 56 move it instead of pos while
                 // move_origin is set
    VEC3 pos_start;
    VEC3 pos_goal;
    VEC3 rotation_start;
    VEC3 rotation_goal;
    float scale_start[2];
    float scale_goal[2];
    uint32_t color_start;
    uint32_t color_goal;
    uint32_t color2_start;
    uint32_t color2_goal;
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
    ANM_VERTEX *strip; // the vertices of ANM_DRAW_MODE_STRIP, owned
    ANM_RING *ring; // the particles of ANM_DRAW_MODE_RING, owned
    bool visible;
    bool shown; // drawn only with visible set too
    bool rotation_changed;
    bool scale_changed;
    uint8_t blend_mode; // ANM_BLEND
    bool move_origin;
    bool flip_x;
    bool flip_y;
    bool no_depth_write; // set by opcode 73
    bool stopped; // waiting for an interrupt
    bool flag_13; // set by opcode 74; nothing reads it
    bool use_color2;
    bool paused; // Anm_Step does nothing while set
    uint8_t anchor_x; // ANM_ANCHOR
    uint8_t anchor_y;
    uint8_t draw_mode; // ANM_DRAW_MODE
    bool removing; // removed by the manager at its next update
    // Set by opcode 82: bullets turn the sprite to their heading.
    bool follow_heading;
    // Set by opcode 85: runs while the photo game holds the others.
    bool ignore_photo_hold;
    bool full_speed; // runs at full speed while the game is slowed
    // Draws from the effect generator instead of the game's.
    bool effect_random;
    // Where the last interrupt was taken, for opcode 81 to return to.
    FRAME_TIMER interrupt_return_time;
    int32_t interrupt_return_pc;
    int32_t sprite_time; // time when the sprite was last set
    int16_t sprite; // -1 for none
    int16_t script_index;
    const ANM_SCRIPT *script;
    int32_t pc; // -1 once the script ended
    const ANM_SPRITE *sprite_data;
    ANM_VM_CALLBACK on_step; // runs at the end of each step
    uint8_t font_width;
    uint8_t font_height;
};

// The ANM's own generator, which scripts draw from after opcode 87,
// read-only outside this module.
extern const RANDOM_STATE *const g_EffectRandom;

// Seeds the effect generator.
void Anm_EffectRandomSeed(uint16_t seed);

// Sets vm up as new: white, unscaled, shown and visible, in layer 0, with
// no script.
void Anm_InitVm(ANM_VM *vm);

// Resets vm with Anm_InitVm and starts script of the file in slot on it at
// the origin, running its first frame at once. Without a loaded script at
// that number, clears all of vm.
void Anm_StartScript(ANM_VM *vm, int32_t slot, int32_t script);

// Shows sprite of vm's file on vm. Changes nothing when the file is not
// loaded or has no such sprite.
void Anm_SetSprite(ANM_VM *vm, int32_t sprite);

// Shows sprite of the file in slot on vm, which takes that file. Changes
// nothing when the file is not loaded or has no such sprite.
void Anm_SetSpriteFrom(ANM_VM *vm, int32_t slot, int32_t sprite);

// Runs vm's script for one frame at GameTime_GetSpeed, unless paused is
// set. Returns true once the script has ended.
bool Anm_Step(ANM_VM *vm);

// Returns how far an interpolation in mode, an ANM_EASE, is from 0 to 1,
// given how far its time is from 0 to 1.
float Anm_Ease(int32_t mode, float t);
