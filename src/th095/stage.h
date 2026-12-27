#pragma once

#include "th095/anm.h"
#include "th095/frame_timer.h"

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdint.h>

// Runs a scene's background from its world data file and the ANM file it
// names: a script moves the play area's camera and its fog, and objects
// draw in 4 layers before the ANM layers.

#define STAGE_WORLD_COUNT 10 // world01.std to world10.std
#define STAGE_ARG_COUNT 11
#define STAGE_LAYER_COUNT 4
#define STAGE_BACKDROP_COUNT 8
// The ANM slot of the file that the world data names.
#define STAGE_ANM_SLOT 4

// Selects what a stage script instruction does once its time comes.
typedef enum {
    STAGE_OP_STOP = 0, // holds the script here for good
    STAGE_OP_JUMP = 1, // args: an instruction index, the time to take
    STAGE_OP_POS = 2, // args: x, y, z
    STAGE_OP_POS_EASE = 3, // args: frames, an ANM_EASE, x, y, z
    STAGE_OP_DIR = 4,
    STAGE_OP_DIR_EASE = 5,
    STAGE_OP_UP = 6,
    STAGE_OP_FOV = 7,
    STAGE_OP_FOG = 8, // args: the color (0xAARRGGBB), near, far
    STAGE_OP_FOG_EASE = 9, // args: frames, an ANM_EASE, the color, near, far
    // args: frames, an ANM_EASE, then the start tangent, goal and end
    // tangent
    STAGE_OP_POS_HERMITE = 10,
    STAGE_OP_DIR_HERMITE = 11,
    STAGE_OP_MOTION = 12, // args: a STAGE_MOTION, in its low byte
    STAGE_OP_CLEAR_COLOR = 13, // the color each frame starts from
    STAGE_OP_BACKDROP = 14, // args: a backdrop, a script; negative hides
} STAGE_OP;

// Loops the camera around where the script puts it.
typedef enum {
    STAGE_MOTION_NONE = 0, // keeps the offsets where the motion left them
    STAGE_MOTION_SWAY = 1, // the eye sways 40 to each side every 480 frames
    STAGE_MOTION_SWAY_TILT = 2, // 70 to each side, the up vector tilting
    STAGE_MOTION_ROLL = 3, // the up vector turns around z every 4800 frames
    STAGE_MOTION_ORBIT = 4, // the eye circles 30 out every 2048 frames
} STAGE_MOTION;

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
    int8_t layer; // 0 to 3
    bool animating; // some sprite still runs its script
    VEC3 corner;
    VEC3 size; // the box tested against the view, from corner
    STAGE_QUAD *quads;
    int32_t quad_count;
} STAGE_OBJECT;

typedef struct {
    int16_t object;
    VEC3 pos;
} STAGE_INSTANCE;

typedef struct {
    float near;
    float far;
    uint32_t color; // 0xAARRGGBB, blended a byte at a time
} STAGE_FOG;

// Runs a vector from start to goal over frames frames, its time bent by
// the ANM_EASE in the low byte of ease; frames is 0 while it does not
// run. A second byte runs it along the tangents.
typedef struct {
    VEC3 start;
    VEC3 goal;
    VEC3 start_tangent;
    VEC3 goal_tangent;
    FRAME_TIMER timer;
    int32_t frames;
    int32_t ease;
} STAGE_MOVE;

// The same for the fog.
typedef struct {
    STAGE_FOG start;
    STAGE_FOG goal;
    FRAME_TIMER timer;
    int32_t frames;
    int32_t ease;
} STAGE_FOG_MOVE;

typedef struct {
    VEC3 position;
    VEC3 direction; // where it looks, from position
    VEC3 up;
    VEC3 eye_offset; // moves the eye, not where it looks; the motion sets it
    float fov;
    VEC3 dir; // direction, normalized by each update
} STAGE_CAMERA;

typedef struct {
    struct {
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
        STAGE_MOVE pos;
        STAGE_MOVE dir;
        STAGE_FOG_MOVE fog;
    } moves;
    struct {
        uint8_t mode; // a STAGE_MOTION
        FRAME_TIMER time;
    } motion;
    // Drawn flat over the play area behind the objects, in order.
    ANM_VM backdrops[STAGE_BACKDROP_COUNT];
} STAGE;

// Points at the loaded stage, nullptr while none is.
extern const STAGE *g_Stage;

// Loads worldNN.std for world, from 1, and the ANM file that it names, and
// sets the camera up, keeping the play area camera's field of view. A
// malformed data file fails the load.
RESULT Stage_Load(int32_t world);

// Starts a sprite at the script of each quad and the stage script, and
// adds the update element (calc priority 10) and the draw elements of the
// stage (draw priority 4) and of the photo area's masks (6).
RESULT Stage_Register(void);

// Removes the elements and releases the files of the loaded stage.
void Stage_Remove(void);

// Spawns a spell card's background, scripts 0 and 1 of the ANM file in
// slot, at at on the screen, and starts counting its draws.
void Stage_StartSpellBackground(int32_t slot, VEC3 at);

// Removes the spell card's background, and draws the backdrops and the
// objects again.
void Stage_StopSpellBackground(void);

// Sends interrupt to both sprites of the spell card's background.
void Stage_InterruptSpellBackground(int16_t interrupt);

// Starts or ends a photo transition, which stands play still but for
// the enemies (Anm_SetPhotoTransition): sends both sprites of the spell
// card's background interrupt 2 to start or 3 to end, and runs their
// scripts at once. Stage_Remove ends it.
void Stage_SetPhotoTransition(bool active);

// Sets the photo area for the next update and draw: the rectangle at pos
// of size, around which scripts 0x25 to 0x27 of the ANM file in slot dim
// the play area and the ANM layer 0 draws darker. Starts the masks unless
// they show.
void Stage_SetPhotoArea(int32_t slot, VEC3 pos, VEC3 size);

// Sets the color (0xAARRGGBB) that scales the colors of the backdrops and
// the objects in the next draw.
void Stage_SetPhotoColor(uint32_t color);
