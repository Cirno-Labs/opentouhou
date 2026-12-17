#pragma once

#include "th08/anm.h"
#include "th08/effect_pool.h"
#include "th08/session.h"

#include "core/base/result.h"
#include "core/math/vec.h"
#include "stg/timer.h"

#include <stdint.h>

// Runs the stage background: loads the stage's data file and background
// sprites, moves and shakes the camera and the fog along the stage script,
// and draws the objects in layer order over three ANM background layers.

#define STAGE_SONG_COUNT 4

// Draws over the spell card background, with the play area's draw.
typedef void (*STAGE_SPELL_DRAW)(const ANM_DRAW *draw);

// Selects what a stage script instruction does at its frame. An
// instruction at frame -1 ends the script; any other opcode does nothing.
typedef enum {
    STAGE_OP_KEYFRAME = 0, // the camera jumps to args
    STAGE_OP_FOG = 1, // args: the color's bits, near, far
    STAGE_OP_FOG_FADE = 2, // args.x: frames
    STAGE_OP_WAIT = 3, // waits for script.label, then runs on after that label
    STAGE_OP_JUMP = 4, // args.x: index, args.y: time
    STAGE_OP_EYE = 5,
    STAGE_OP_EYE_FADE = 6, // args.x: frames, args.y: a STAGE_EASE
    STAGE_OP_AT = 7,
    STAGE_OP_AT_FADE = 8,
    STAGE_OP_UP = 9,
    STAGE_OP_UP_FADE = 10,
    STAGE_OP_FOV = 11,
    STAGE_OP_FOV_FADE = 12,
    STAGE_OP_CLEAR_COLOR = 13,
    STAGE_OP_EYE_START = 14,
    STAGE_OP_EYE_END = 15,
    STAGE_OP_EYE_START_TANGENT = 16,
    STAGE_OP_EYE_END_TANGENT = 17,
    STAGE_OP_EYE_HERMITE = 18, // args.x: frames
    STAGE_OP_AT_START = 19,
    STAGE_OP_AT_END = 20,
    STAGE_OP_AT_START_TANGENT = 21,
    STAGE_OP_AT_END_TANGENT = 22,
    STAGE_OP_AT_HERMITE = 23,
    STAGE_OP_UP_START = 24,
    STAGE_OP_UP_END = 25,
    STAGE_OP_UP_START_TANGENT = 26,
    STAGE_OP_UP_END_TANGENT = 27,
    STAGE_OP_UP_HERMITE = 28,
    STAGE_OP_LAYER0 = 29, // args.x: a script, negative hides
    STAGE_OP_LAYER1 = 30, // negative hides layer 0, as the original
    STAGE_OP_LABEL = 31,
    STAGE_OP_CAMERA_OFFSET = 32, // moves the eye, not where it looks
    STAGE_OP_SHAKE = 33, // args.x: a STAGE_SHAKE, in its low byte
    // Negative hides; while it runs, layer 2's color is the clear color.
    STAGE_OP_LAYER2 = 34,
} STAGE_OP;

// The reverse of ANM_EASE's order.
typedef enum {
    STAGE_EASE_LINEAR = 0,
    STAGE_EASE_OUT2, // slow down
    STAGE_EASE_OUT3,
    STAGE_EASE_OUT4,
    STAGE_EASE_IN2, // speed up
    STAGE_EASE_IN3,
    STAGE_EASE_IN4,
    STAGE_EASE_HERMITE,
} STAGE_EASE;

// Selects how the camera shakes. Each restarts at its first frame.
typedef enum {
    STAGE_SHAKE_NONE = 0,
    STAGE_SHAKE_SWAY = 1, // the eye sways 40 across every 480 frames
    STAGE_SHAKE_SWAY_TILT = 2, // sways 70, tilting up against it
    STAGE_SHAKE_ROLL = 3, // up turns once around every 4800 frames
} STAGE_SHAKE;

// Selects how a quad draws.
typedef enum {
    STAGE_QUAD_SPRITE = 0,
    STAGE_QUAD_LINE = 1, // a strip from pos to end, width wide
} STAGE_QUAD_TYPE;

typedef struct {
    int32_t frame;
    int16_t opcode;
    VEC3 args;
} STAGE_INSTR;

typedef struct {
    int16_t type; // a STAGE_QUAD_TYPE
    int16_t script; // from the stage's first background script
    int16_t sprite; // its VM in data.sprites
    VEC3 pos;
    VEC3 end;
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
    VEC3 eye;
    VEC3 at; // relative to eye
    VEC3 up;
    VEC3 dir; // at, normalized
    VEC3 right; // sizes projected sprites, through Anm_SetCameras
    VEC3 offset; // moves the eye; the shakes set it
    float fov;
} STAGE_CAMERA;

typedef enum {
    STAGE_FADE_EYE,
    STAGE_FADE_AT,
    STAGE_FADE_UP,
    STAGE_FADE_FOV,
    STAGE_FADE_COUNT,
} STAGE_FADE;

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
        int32_t label; // set by enemy scripts, 0 for none
    } script;

    ANM_VM layers[3];
    uint32_t clear_color;
    float draw_distance; // squared: the objects farther from the eye hide
    int32_t frames; // the updates since the stage started

    // Scales the colors of the boss petals and of the last sprite of each
    // object whose auto_rotate is 1, as a text.anm script runs it:
    // interrupt 1 as the youkai comes in front, 2 as the human does.
    struct {
        ANM_VM vm;
        bool youkai;
    } color_scale;

    // Stage 6B's ring, which waits for labels 1 to 4 of the stage script.
    EFFECT *ring;

    // Holds where the sprites that sparkle were drawn, in screen pixels.
    // The update spawns EFFECT_STAGE_SPARKLE at the first 12 of them every
    // third update from update 700, or from the start in spell card
    // practice. Each draw zeroes the first 16 and, when an update ran
    // since the last draw (record), finds them again; the updates of a
    // frame that runs several reuse those of the draw before them.
    struct {
        VEC3 pos[0x20];
        int32_t count;
        bool record;
    } sparkles;

    struct {
        STAGE_CAMERA current;
        STAGE_CAMERA start;
        STAGE_CAMERA end; // where a fade begins and ends
        STAGE_CAMERA start_tangent;
        STAGE_CAMERA end_tangent;
        VEC3 pos;
        VEC3 key_pos;
        VEC3 next_key_pos;
        int32_t key_frame;
        int32_t next_key_frame;
        int32_t frames[STAGE_FADE_COUNT];
        TIMER time[STAGE_FADE_COUNT];
        STAGE_EASE ease[STAGE_FADE_COUNT];
        bool jumped; // the next STAGE_OP_EYE moves the petals along
        struct {
            uint8_t mode; // a STAGE_SHAKE
            TIMER time;
        } shake;
    } camera;

    struct {
        STAGE_FOG current;
        STAGE_FOG from;
        STAGE_FOG to;
        int32_t frames;
        TIMER time;
        // Hold the colors that the last line quad gave the pairs of
        // vertices at its start and end. The original builds each line
        // quad in the same vertices, and a pair past the fog's far plane
        // only clears its alpha, keeping the colors of the one before, or
        // black for the first of each draw.
        uint32_t line_colors[2];
    } fog;

    struct {
        int32_t state; // 1 fading in, 2 shown, 0 none; set by enemy scripts
        int32_t frames;
    } spell_card;

    // Modulates the sprites drawn after the stage, while color's alpha is
    // set. Each draw clears it unless keep is set.
    struct {
        uint32_t color;
        bool keep;
    } tint;

    // Run and drawn while spell_card.state is 1 or more.
    struct {
        int32_t count;
        int32_t offset;
        ANM_VM sprites[32];
        STAGE_SPELL_DRAW draw; // nullptr for none
    } spell_background;

    bool clear_once; // clears the play area to black at the next draw
} STAGE;

extern const STAGE *const g_Stage;

// Adds the update element (priority 8) and the draw elements (priorities
// 6 and 7). Adding loads the files of g_Session->run.stage, the spell card
// practice's data file in that practice. A data file with a quad list or
// a script that runs past its end, or a jump out of the script, fails the
// add.
RESULT Stage_Register(void);

// Removes the three elements and releases the stage's files.
void Stage_Remove(void);

// Sets the tint to color, or to the average of the two while the tint's
// alpha is set.
void Stage_SetTint(uint32_t color);

// Sets the tint as Stage_SetTint does and keeps it through the next frame.
void Stage_KeepTint(uint32_t color);

// Fades in the spell card background, starts its scripts and drops its
// draw callback.
void Stage_StartSpellCard(void);

// Drops the spell card background.
void Stage_EndSpellCard(void);

// Picks the count spell background scripts from offset on that the next
// spell card starts.
void Stage_UseSpellBackgrounds(int32_t offset, int32_t count);

// Draws with draw over the spell card background until the next spell
// card starts.
void Stage_SetSpellBackgroundDraw(STAGE_SPELL_DRAW draw);

// Sends interrupt to the first two spell background sprites.
void Stage_InterruptSpellBackgrounds(int16_t interrupt);

// Makes the stage script jump past the LABEL instruction with this number,
// ending a WAIT; a label the script lacks lets the next WAIT pass.
void Stage_JumpToLabel(int32_t label);
