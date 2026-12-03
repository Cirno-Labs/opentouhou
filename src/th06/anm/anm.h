#pragma once

#include "core/base/memory.h"
#include "core/base/result.h"
#include "core/math/vec.h"
#include "stg/rng.h"
#include "stg/timer.h"

#include <stdint.h>

#define ANM_SPRITE_COUNT 0x800
#define ANM_SCRIPT_COUNT 0x800
#define ANM_SLOT_COUNT 0x80

// A rectangle of a loaded ANM file's texture.
typedef struct {
    int32_t slot; // the ANM slot it came from; negative when unused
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
    float height;
    int32_t id; // the order sprites were loaded in
} ANM_SPRITE;

// One parsed ANM script instruction. args holds the instruction's raw
// argument words as the file stores them, except that opcode 5's
// args[0] is the resolved instruction index instead of a byte offset.
typedef struct {
    int16_t time;
    uint8_t opcode;
    uint32_t args[4];
} ANM_INSTR;

typedef struct {
    const ANM_INSTR *instrs;
    int32_t count;
    int32_t sprite_offset; // added to opcodes 1 and 16's sprite argument
} ANM_SCRIPT;

// How opcodes 18-20 ease a position interpolation.
typedef enum {
    ANM_MOVE_LINEAR,
    ANM_MOVE_OUT,
    ANM_MOVE_OUT4,
} ANM_MOVE;

// Holds the state of one sprite that a script animates.
typedef struct {
    const ANM_SCRIPT *script;
    int32_t pc; // the next instruction to run; -1 once the script ended
    TIMER script_time;
    int16_t script_index; // the script Anm_StartScript started
    int16_t pending_interrupt; // the label opcode 22 to jump to; 0 for none
    bool stopped; // waiting at a stop instruction for pending_interrupt

    int16_t sprite; // the sprite Anm_SetSprite chose; -1 for none
    int16_t base_sprite; // the sprite the color variants count from
    const ANM_SPRITE *sprite_data;
    int32_t sprite_time; // script_time when the sprite was last set

    VEC3 pos;
    VEC3 pos_offset; // set instead of pos while use_pos_offset is set
    bool use_pos_offset;
    ANM_MOVE move_mode;
    int16_t move_time; // the length of the position interpolation; 0 for none
    TIMER move_timer;
    VEC3 move_from;
    VEC3 move_to;

    VEC3 rotation;
    VEC3 rotation_speed;
    int16_t auto_rotate;

    // scale_speed_x/y are added to the scale every frame while scale_time
    // is 0 (opcode 11). scale_target_x/y, scale_time and scale_timer run an
    // interpolation from scale_from_x/y to them (opcode 30); opcode 30
    // also sets scale_speed_x/y to 0, so nothing is added once it ends.
    float scale_x;
    float scale_y;
    float scale_speed_x;
    float scale_speed_y;
    float scale_target_x;
    float scale_target_y;
    float scale_from_x;
    float scale_from_y;
    int16_t scale_time;
    TIMER scale_timer;

    uint32_t color; // 0xAARRGGBB
    uint32_t fade_from;
    uint32_t fade_to;
    int16_t fade_time; // the length of the alpha interpolation; 0 for none
    TIMER fade_timer;

    bool shown;
    bool visible;
    bool blend_add;
    bool color_op;
    bool z_write_off;
    uint8_t flip; // bit 0 mirrors horizontally, bit 1 vertically
    uint8_t anchor; // bit 0 anchors the left edge, bit 1 the top edge

    float uv_scroll_x;
    float uv_scroll_y;
    float uv_scale_x;
    float uv_scale_y; // the sprite's size in texture coordinates

    uint8_t font_width;
    uint8_t font_height;

    // Identifies one presentation lifetime. Exclude it from simulation hashes
    // and saves.
    uint32_t presentation_generation;
} ANM_VM;

// Renews the presentation identity after copying a VM or teleporting it.
// Does not change animation state or consume random values.
void Anm_RenewPresentation(ANM_VM *vm);

// Sets up empty sprite, script and file tables. They and every file
// Anm_Load parses come from allocator. Opcode 16 draws from rng.
void Anm_Init(const ALLOCATOR *allocator, RNG *rng);

// Releases every file and the tables.
void Anm_Shutdown(void);

// Releases slot, then loads the ANM file at path into it, numbering its
// sprites and scripts from first_sprite. Reports failure, naming path,
// when the file cannot be read, when a sprite or script number does not
// fit the tables, or when a script is malformed: an instruction runs past
// the file, has more than 16 bytes of arguments, or jumps to a position
// that is not an instruction. A failed load leaves slot empty. An image
// that a patch replaces keeps its own alpha when the patch does not also
// replace its alpha mask, as thcrap does. Hides the shown translator
// note, as thcrap does for each .anm and .std file that loads; th06 loads
// each .std file after an .anm file.
RESULT Anm_Load(int32_t slot, const char *path, int32_t first_sprite);

// Releases the ANM file loaded into slot. Does nothing when slot is not
// loaded.
void Anm_Release(int32_t slot);

// Forgets scripts 0x100 to 0x179, the title menu's.
void Anm_ClearMenuScripts(void);

// Returns the loaded script at index, or nullptr when there is none.
const ANM_SCRIPT *Anm_GetScript(int32_t index);

// Puts script at index, or removes the script at index for nullptr. The
// script stays the caller's and must outlive its use. Does nothing when
// index is out of range.
void Anm_SetScriptEntry(int32_t index, const ANM_SCRIPT *script);

// Returns the sprite at index, unused or not, or nullptr when index is out
// of range.
const ANM_SPRITE *Anm_GetSpriteEntry(int32_t index);

// Replaces the sprite at index with a copy of sprite. VMs that show the
// sprite at index show the copy. Does nothing when index is out of range.
void Anm_SetSpriteEntry(int32_t index, const ANM_SPRITE *sprite);

// Sets vm up as new: zeroed, with no sprite and every TIMER started.
void Anm_CreateVm(ANM_VM *vm);

// Resets the rotation, scale, color, flags, interpolations and
// script_time of vm. Keeps pos, the sprite and the script.
void Anm_InitVm(ANM_VM *vm);

// Shows sprite on vm. Does nothing when sprite is out of range or unused.
void Anm_SetSprite(ANM_VM *vm, int32_t sprite);

// Resets vm and starts script on it, running its first frame at once.
// With no script loaded at that number, vm runs no script.
void Anm_StartScript(ANM_VM *vm, int32_t script);

// Like Anm_StartScript, after zeroing pos and pos_offset and setting
// font_width and font_height to 15.
void Anm_StartScriptAtOrigin(ANM_VM *vm, int32_t script);

// Runs vm's script for this frame: the instructions due (jumping to a
// pending interrupt's label first), then the rotation, scale, alpha and
// position interpolations they started. Returns true once the script has
// ended (opcode 0 or 15), without running the interpolations that frame.
bool Anm_Step(ANM_VM *vm);
