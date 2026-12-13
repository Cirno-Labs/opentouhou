#pragma once

#include "core/base/memory.h"
#include "core/base/result.h"
#include "core/math/mat4.h"
#include "stg/timer.h"

#include <stdint.h>

#define ANM_SPRITE_COUNT 0xa00
#define ANM_SCRIPT_COUNT 0xa00
#define ANM_SLOT_COUNT 0x14 // th09 loads into slots 0 to 0x13

// The slots the ANM files load into. Each side loads its character's file
// into ANM_SLOT_PLAYER(side), so the two sides' sprites never share a slot.
#define ANM_SLOT_TEXT 0
#define ANM_SLOT_ASCII 1
#define ANM_SLOT_LOADING 2
#define ANM_SLOT_CAPTURE 3
#define ANM_SLOT_STAGE 4
#define ANM_SLOT_PLAYER(side) (5 + (side)) // side is SIDE_P1 or SIDE_P2
#define ANM_SLOT_STORY_FACE 7 // P1's extra faces in one story round
#define ANM_SLOT_BULLET 8
#define ANM_SLOT_ENEMY 9
#define ANM_SLOT_FRONT 10
#define ANM_SLOT_TITLE 0xf
#define ANM_SLOT_RESULT_TEXT 0x11
#define ANM_SLOT_STAFF 0x13
#define ANM_INSTR_ARG_COUNT 8

// A rectangle of a loaded ANM file's texture.
typedef struct {
    int32_t slot; // the ANM slot it came from; negative when unused
    int32_t texture; // its texture, ANM_SLOT_TEXTURE(slot, n)
    float x0;
    float y0;
    float x1;
    float y1; // pixels, in the texture
    float texture_width;
    float texture_height;
    float u0;
    float v0;
    float u1;
    float v1;
    float width;
    float height; // in the header's pixels
    float scale_x;
    float scale_y; // texture size over the header's size
    int32_t id; // the order sprites were loaded in
} ANM_SPRITE;

typedef union {
    int32_t i;
    float f;
} ANM_ARG;

// One parsed ANM script instruction. Jump targets are instruction indices
// instead of byte offsets: args[0] of opcode 4, args[1] of opcode 5 and
// args[2] of opcodes 67 to 78.
typedef struct {
    int16_t opcode;
    int16_t time;
    uint16_t param_mask; // bit n: args[n] may name a variable
    ANM_ARG args[ANM_INSTR_ARG_COUNT];
} ANM_INSTR;

// Holds a script's instructions up to and including its end marker. As in
// the original, VMs share them, so opcode 5's loop counter is shared too.
typedef struct {
    ANM_INSTR *instrs;
    int32_t count;
    int32_t sprite_offset; // added to opcode 3's sprite argument
} ANM_SCRIPT;

typedef enum {
    ANM_EASE_LINEAR,
    ANM_EASE_IN2,
    ANM_EASE_IN3,
    ANM_EASE_IN4,
    ANM_EASE_OUT2,
    ANM_EASE_OUT3,
    ANM_EASE_OUT4,
} ANM_EASE;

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

// Picks the destination blend. The original leaves the blend it set last
// for 2 and 3.
typedef enum {
    ANM_BLEND_ALPHA,
    ANM_BLEND_ADD,
} ANM_BLEND;

// Picks the draw that Anm_DrawSprite uses (draw.h).
typedef enum {
    ANM_DRAW_MODE_UNROTATED,
    ANM_DRAW_MODE_NO_ROUND,
    ANM_DRAW_MODE_ROTATED,
    ANM_DRAW_MODE_ROTATED_NO_ROUND,
    ANM_DRAW_MODE_PROJECTED,
    ANM_DRAW_MODE_PROJECTED_3D,
} ANM_DRAW_MODE;

#define ANM_INT_VAR_COUNT 6
#define ANM_FLOAT_VAR_COUNT 4

// Holds the state of one sprite that a script animates.
typedef struct {
    const ANM_SCRIPT *script;
    int32_t pc; // -1 once the script ended
    TIMER script_time;
    TIMER wait_timer; // counts down opcode 79's wait
    // Where the last interrupt was taken, for opcode 89 to return to.
    TIMER interrupt_return_time;
    int32_t interrupt_return_pc;
    int16_t script_index;
    int16_t pending_interrupt; // 0 for none
    bool stopped; // waiting for an interrupt
    bool script_paused; // Anm_Step does nothing while set

    int16_t sprite; // -1 for none
    int16_t base_sprite; // the sprite the variants count from
    const ANM_SPRITE *sprite_data;
    int32_t sprite_time; // script_time when the sprite was last set
    // The size drawn before scaling; Anm_SetSprite sets it to the sprite's.
    float sprite_width;
    float sprite_height;

    VEC3 pos;
    VEC3 pos_offset; // set instead of pos while use_pos_offset is set
    VEC3 rotation;
    VEC3 rotation_speed;
    float scale_x;
    float scale_y;
    float scale_speed_x;
    float scale_speed_y;
    float uv_scroll_x;
    float uv_scroll_y;
    float uv_scroll_speed_x;
    float uv_scroll_speed_y;

    // interp_time counts up to interp_length, which is 0 for none.
    TIMER interp_time[ANM_INTERP_COUNT];
    int32_t interp_length[ANM_INTERP_COUNT];
    uint8_t interp_ease[ANM_INTERP_COUNT];
    VEC3 move_from;
    VEC3 move_to;
    VEC3 rotate_from;
    VEC3 rotate_to;
    VEC2 scale_from;
    VEC2 scale_to;
    uint32_t color_from;
    uint32_t color_to;
    uint32_t color2_from;
    uint32_t color2_to;

    // Variables 10000-10003, 10008 and 10009, and 10004-10007. Read as
    // floats, 10010 to 10012 draw a random angle, a value from 0 up to 1
    // and one from -1 up to 1 instead.
    int32_t int_vars[ANM_INT_VAR_COUNT];
    float float_vars[ANM_FLOAT_VAR_COUNT];

    // matrix scales the 256-unit quad to the sprite; draw_matrix adds the
    // VM's scale and rotation; size_matrix maps the quad to the sprite's
    // texture coordinates.
    MAT4 matrix;
    MAT4 draw_matrix;
    MAT4 size_matrix;
    uint32_t color; // 0xAARRGGBB
    uint32_t color2; // drawn instead of color while use_color2 is set

    bool shown;
    bool visible;
    uint8_t blend_mode; // ANM_BLEND, or 2 and 3
    uint8_t draw_mode; // ANM_DRAW_MODE
    bool use_pos_offset;
    bool z_write_off;
    // Make 3D drawing rebuild draw_matrix, unless keep_draw_matrix is set.
    bool rotation_changed;
    bool scale_changed;
    bool keep_draw_matrix;
    bool stage_camera; // 3D drawing goes through the stage camera
    bool use_color2;
    uint8_t flip; // bit 0 mirrors horizontally, bit 1 vertically
    uint8_t anchor; // bit 0 anchors the left edge, bit 1 the top edge
    int16_t auto_rotate;

    uint8_t font_width;
    uint8_t font_height;

    // Identifies one presentation lifetime. Exclude it from simulation hashes
    // and saves.
    uint32_t presentation_generation;
} ANM_VM;

// Sets up empty tables, allocated with every loaded file from allocator.
void Anm_Init(const ALLOCATOR *allocator);

// Releases every file and the tables.
void Anm_Shutdown(void);

// Loads the file at path into slot: a chain of version 3 ANMs, each with
// its own texture, ANM_SLOT_TEXTURE(slot, n) for the nth. Numbers the
// chain's sprites in order from first_sprite, and its scripts the same,
// as the original's per-file tables. A failed load leaves slot empty.
RESULT Anm_Load(int32_t slot, const char *path, int32_t first_sprite);

// Releases the file in slot, its textures, sprites and scripts.
void Anm_Free(int32_t slot);

// Returns the loaded script at index, or nullptr when there is none.
const ANM_SCRIPT *Anm_GetScript(int32_t index);

// Puts script at index, or removes it for nullptr. The script stays the
// caller's and must outlive its use.
void Anm_SetScriptEntry(int32_t index, const ANM_SCRIPT *script);

// Returns the sprite at index, or nullptr when index is out of range.
const ANM_SPRITE *Anm_GetSpriteEntry(int32_t index);

// Replaces the sprite at index with a copy of sprite.
void Anm_SetSpriteEntry(int32_t index, const ANM_SPRITE *sprite);

// Renews the presentation identity after copying a VM or teleporting it.
// Does not change animation state or consume random values.
void Anm_RenewPresentation(ANM_VM *vm);

// Sets vm up as new: zeroed, with no sprite.
void Anm_ClearVm(ANM_VM *vm);

// Resets the animation state of vm, keeping pos, the sprite and the script.
void Anm_ResetVm(ANM_VM *vm);

// Shows sprite on vm. Does nothing when sprite is out of range or unused.
void Anm_SetSprite(ANM_VM *vm, int32_t sprite);

// Sets the alpha of vm's color, keeping its red, green and blue.
void Anm_SetAlpha(ANM_VM *vm, uint8_t alpha);

// Fades the alpha of vm from from to to over frames frames, with ease, an
// ANM_EASE.
void Anm_StartAlphaInterp(
    ANM_VM *vm, int32_t frames, int32_t ease, uint8_t from, uint8_t to);

// Moves vm from from to to over frames frames, with ease, an ANM_EASE.
void Anm_StartMoveInterp(
    ANM_VM *vm, int32_t frames, int32_t ease, VEC3 from, VEC3 to);

// Fades the RGB of vm's color from from to to over frames frames, with
// ease, an ANM_EASE. The alpha stays.
void Anm_StartColorInterp(
    ANM_VM *vm, int32_t frames, int32_t ease, uint32_t from, uint32_t to);

// Resets vm and starts script on it, running its first frame at once.
// Without a loaded script at that number, clears all of vm.
void Anm_StartScript(ANM_VM *vm, int32_t script);

// Like Anm_StartScript, after zeroing pos and pos_offset and setting
// font_width and font_height to 15.
void Anm_StartScriptAtOrigin(ANM_VM *vm, int32_t script);

// Runs vm's script for one frame at GameTime_GetSpeed, unless
// script_paused is set. Returns true once the script has ended.
bool Anm_Step(ANM_VM *vm);

// Steps each of vms whose script_index is not negative.
void Anm_StepVms(ANM_VM *vms, int32_t count);

// Starts script + i at the origin on vms[i] and makes its sprite its
// base_sprite.
void Anm_StartVmSeries(ANM_VM *vms, int32_t script, int32_t count);

// Sends interrupt to each of vms that shows a sprite of a loaded texture.
void Anm_SendInterrupt(ANM_VM *vms, int32_t count, int16_t interrupt);
