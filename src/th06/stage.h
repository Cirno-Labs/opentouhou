#pragma once

#include "th06/anm.h"
#include "th06/session.h"

#include "core/base/result.h"
#include "core/gfx/types.h"
#include "core/math/vec.h"
#include "stg/timer.h"

#include <stdint.h>

// Runs the stage background: loads the stage's data file and background
// sprites, moves the camera and fog along the stage script, and records
// background objects in layer order. Enemy scripts start the spell card
// background and let the stage script past its waits.

#define STAGE_SONG_COUNT 4

// Selects what a stage script instruction does at its frame. Any other
// opcode ends the script.
typedef enum {
    STAGE_OP_KEYFRAME = 0, // the camera passes args; frame -1 holds it there
    STAGE_OP_FOG = 1, // args: the color's bits, near, far
    STAGE_OP_CAMERA_OFFSET = 2, // fades the camera offset to args
    STAGE_OP_OFFSET_FADE = 3, // args.x holds the offset fade's frames
    STAGE_OP_FOG_FADE = 4, // args.x holds the fog fade's frames
    STAGE_OP_WAIT = 5, // waits for script.resume
} STAGE_OP;

typedef struct {
    int32_t frame;
    int16_t opcode;
    VEC3 args;
} STAGE_INSTR;

typedef struct {
    int16_t type; // 0 drawn and animated, 1 animated only
    int16_t script; // from the stage's first background script
    int16_t sprite; // its VM in data.sprites
    VEC3 pos;
    float width;
    float height; // 0 keeps the sprite's size
} STAGE_QUAD;

typedef struct {
    int8_t layer; // 0 to 3
    bool animating; // some sprite still runs a script
    VEC3 pos;
    VEC3 size; // the box tested against the view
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
    uint32_t color;
} STAGE_FOG;

typedef struct {
    // From the data file. The names are in UTF-8: text that is valid UTF-8
    // stays, and any other text converts from CP932.
    struct {
        char *name;
        char *song_names[STAGE_SONG_COUNT];
        char *song_paths[STAGE_SONG_COUNT];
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
        TIMER time;
        int32_t index;
        bool resume; // set by an enemy script to pass a wait
    } script;

    struct {
        VEC3 pos;
        VEC3 key_pos;
        VEC3 next_key_pos;
        int32_t key_frame;
        int32_t next_key_frame;
    } camera;

    // Fades the offset and zoom of g_GameManager.camera.
    struct {
        VEC3 from;
        VEC3 to;
        int32_t frames;
        TIMER time;
    } offset;

    struct {
        STAGE_FOG current;
        STAGE_FOG from;
        STAGE_FOG to;
        int32_t frames;
        TIMER time;
        bool color_changed;
    } fog;

    struct {
        int32_t state; // 1 fading in, 2 shown, 0 none; set by enemy scripts
        int32_t frames;
        ANM_VM background;
    } spell_card;
} STAGE;

extern const STAGE *const g_Stage;

// Adds the update element (priority 6) and the draw elements (priorities
// 3 and 4). Adding loads the files of g_Session->run.stage. A data
// file with an offset, a quad list or a script that runs past its end,
// or a keyframe with no keyframe after it, fails the add.
RESULT Stage_Register(void);

// Removes the three elements and releases the stage's files.
void Stage_Remove(void);

// Returns the stage's fog color from view depth begin to end.
GFX_FOG Stage_GetFog(float begin, float end);

// Fades in the spell card background.
void Stage_StartSpellCard(void);

// Drops the spell card background.
void Stage_EndSpellCard(void);

// Passes the stage script's current wait.
void Stage_Resume(void);
