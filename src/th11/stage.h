#pragma once

#include "th11/anm.h"
#include "th11/frame_timer.h"
#include "th11/mesh.h"

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdint.h>

// Runs a stage's background from its data file and the ANM file it names:
// a script eases the camera and the fog, and objects draw in 12 layers. A
// cleared stage fades into the next one.

#define STAGE_COUNT 8 // 0, the debug stage, to 6, then the Extra
#define STAGE_ARG_COUNT 11
#define STAGE_LAYER_COUNT 12
#define STAGE_BACKDROP_COUNT 8

// Selects what a stage script instruction does once its time comes.
typedef enum {
    STAGE_OP_STOP = 0, // holds the script here for good
    STAGE_OP_JUMP = 1, // args: an instruction index, the time to take
    STAGE_OP_POS = 2, // args: x, y, z; the change is the scroll step
    STAGE_OP_POS_EASE = 3, // args: frames, an ANM_EASE, x, y, z
    STAGE_OP_DIR = 4,
    STAGE_OP_DIR_EASE = 5,
    STAGE_OP_UP = 6,
    STAGE_OP_FOV = 7,
    STAGE_OP_FOG = 8, // args: the color (0xAARRGGBB), near, far
    STAGE_OP_FOG_EASE = 9, // args: frames, an ANM_EASE, the color, near, far
    // args: frames, unused, then the start tangent, goal and end tangent
    STAGE_OP_POS_HERMITE = 10,
    STAGE_OP_DIR_HERMITE = 11,
    STAGE_OP_SWAY = 12, // args: a STAGE_SWAY, in its low byte
    STAGE_OP_CLEAR_COLOR = 13, // the color each frame starts from
    STAGE_OP_BACKDROP = 14, // args: a backdrop, a script; negative hides
    STAGE_OP_MARKER = 16, // args: a marker that Stage_SeekScript finds
    STAGE_OP_MESH = 17, // args: a mode for the play area's distortion mesh
} STAGE_OP;

typedef enum {
    STAGE_SWAY_NONE = 0, // sets the eye offset and the up vector back
    STAGE_SWAY_SINE = 1, // the eye sways 50 to each side every 512 frames
    // The eye sways 70 to each side and 200 back and forth every 2048
    // frames.
    STAGE_SWAY_FIGURE_EIGHT = 5,
    STAGE_SWAY_SLOW = 6, // as STAGE_SWAY_SINE, every 1024 frames
    STAGE_SWAY_SMALL = 7, // the eye sways 15 to each side every 512 frames
} STAGE_SWAY;

// Selects where a background is in the switch from one stage to the next.
typedef enum {
    STAGE_FADE_NONE = 0,
    STAGE_FADE_OUT = 1, // the stage before, drawn until its timer ends
    STAGE_FADE_IN = 2, // the new stage, waiting until its timer drops to 30
    STAGE_FADE_DONE = 3, // after the fade out: neither runs nor draws
} STAGE_FADE;

typedef union {
    int32_t i;
    uint32_t u;
    float f;
} STAGE_ARG;

typedef struct {
    int32_t time;
    int16_t opcode;
    STAGE_ARG args[STAGE_ARG_COUNT]; // zero past the instruction's own
} STAGE_INSTR;

typedef struct {
    int16_t type; // 0 draws; the other types only run their sprite
    int16_t script; // in the stage's ANM file
    int16_t sprite; // its VM in data.sprites
    VEC3 pos; // from the instance's position
    float width;
    float height; // 0 keeps the sprite's size
} STAGE_QUAD;

typedef struct {
    int8_t layer; // 0 to 11
    bool animating; // some sprite still runs its script
    bool in_view;
    VEC3 center;
    VEC3 size; // the box tested against the view
    STAGE_QUAD *quads;
    int32_t quad_count;
} STAGE_OBJECT;

typedef struct {
    int16_t object;
    uint16_t flags;
    VEC3 pos;
} STAGE_INSTANCE;

// Holds the fog as the script blends it. color packs the four channels,
// each cut to an integer and kept to its low 8 bits.
typedef struct {
    float near;
    float far;
    float blue;
    float green;
    float red;
    float alpha;
    uint32_t color; // 0xAARRGGBB
} STAGE_FOG;

// Runs a vector from start to goal over frames frames along mode, an
// ANM_EASE, as the ANM interpolators do; frames is 0 while it does not
// run. For ANM_EASE_HERMITE, control and velocity are the tangents.
typedef struct {
    VEC3 start;
    VEC3 goal;
    VEC3 control;
    VEC3 velocity;
    FRAME_TIMER timer;
    int32_t frames;
    int32_t mode;
} STAGE_MOVE;

// The same for the fog.
typedef struct {
    STAGE_FOG start;
    STAGE_FOG goal;
    STAGE_FOG control;
    STAGE_FOG velocity;
    FRAME_TIMER timer;
    int32_t frames;
    int32_t mode;
} STAGE_FOG_MOVE;

typedef struct {
    VEC3 position;
    VEC3 direction; // where it looks, from position
    VEC3 up;
    VEC3 eye_offset; // moves the eye, not where it looks; the sway sets it
    float fov;
    VIEWPORT viewport;
    VEC3 dir; // direction, normalized by each update
    VEC3 scroll_step; // how far STAGE_OP_POS moved the camera this update
    // Set when the camera is set up or jumps; the next draw then keeps its
    // views from blending with the tick before.
    bool cut;
} STAGE_CAMERA;

// Holds the play area's distortion mesh that STAGE_OP_MESH starts.
typedef struct {
    MESH grid;
    // 1 waves the whole play area; 2 waves a square that shrinks.
    int32_t mode;
    // Holds the half side that mode 2's square shrinks to.
    float minimum_radius;
    float radius;
    // Advance the waves on each axis.
    float phase_x;
    float phase_y;
} STAGE_MESH;

typedef struct {
    struct {
        int32_t slot; // of the ANM file
        char anm_path[128];
        STAGE_OBJECT *objects;
        int32_t object_count;
        STAGE_INSTANCE *instances;
        int32_t instance_count;
        STAGE_INSTR *script;
        int32_t script_count;
        ANM_VM *sprites; // one per quad
        int32_t sprite_count;
    } data;

    struct {
        FRAME_TIMER time;
        int32_t index;
    } script;

    STAGE_CAMERA camera;
    STAGE_FOG fog;

    struct {
        STAGE_MOVE dir;
        STAGE_MOVE pos;
        STAGE_FOG_MOVE fog;
    } moves;

    struct {
        uint8_t mode; // a STAGE_SWAY
        FRAME_TIMER time;
    } sway;

    // Drawn flat over the play area behind the objects, in order.
    ANM_VM backdrops[STAGE_BACKDROP_COUNT];

    STAGE_MESH mesh;
    // Modulates the sprites' color while its alpha is not 0; each update
    // sets it back to 0.
    uint32_t tint;
    // Counts the objects and sprites of the last draw.
    struct {
        int32_t accepted_objects;
        int32_t rejected_objects;
        int32_t primitives;
    } draws;

    float draw_distance; // squared: the objects farther from the eye hide
    int32_t frames; // the updates since the stage started
    // Hides the backdrops and the objects while a spell card's background
    // covers the play area, and while a stage waits to fade in.
    bool objects_hidden;

    struct {
        STAGE_FADE state;
        // Counts down by one each draw: from 30 while the stage fades out,
        // and from 60 while it waits to fade in.
        FRAME_TIMER timer;
    } fade;
} STAGE;

// Points at the loaded stage, in one of two slots, so it moves at each
// load.
extern const STAGE *g_Stage;

// Loads stageNN.std for stage and the ANM file that it names, and sets the
// camera up, keeping the background camera's field of view and fog. Keeps
// the previous stage to fade out when its slot differs. A stage file that
// fails to read changes nothing. An ANM file that fails to load also frees
// the stage that held the slot.
RESULT Stage_Load(int32_t stage);

// Starts a sprite at the script of each quad and the stage script, and
// adds the update element (priority 12) and the draw elements (priorities
// 2 and 5), disabled until Stage_SetEnabled.
RESULT Stage_Register(void);

// Enables or pauses the loaded stage's elements.
void Stage_SetEnabled(bool enabled);

// Starts the switch from the faded stage to the loaded one: fades the play
// area out to black over 30 frames as the faded stage goes, and holds the
// loaded one for 60 frames of its fade in. Does nothing without a faded
// stage.
void Stage_BeginFade(void);

// Releases the faded stage once its fade has ended.
void Stage_FreeFaded(void);

// Runs the loaded stage for one calc outside the calc chain, as the calc
// that ends a stage does before the next stage loads.
void Stage_Step(void);

// Removes the elements and releases the files of the loaded stage and the
// faded one.
void Stage_Remove(void);

// Hides the backdrops and the objects while hidden is set; the ANM layers
// still draw.
void Stage_HideObjects(bool hidden);

// Moves the cursor past marker and takes the next instruction's time.
void Stage_SeekScript(int32_t marker);

// Sets the current stage's draw tint until its next update resets it.
void Stage_SetTint(uint32_t color);
