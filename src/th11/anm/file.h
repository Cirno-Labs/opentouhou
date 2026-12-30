#pragma once

#include "core/base/result.h"

#include <stdint.h>

// Loads ANM chunk chains, sprites and scripts into file slots. Owns the
// parsed file allocations and the textures that each chain loads.

// Raised before a loaded slot is freed; data points to its int32_t slot.
#define ANM_EVENT_FILE_FREE "anm/file_free"

#define ANM_FILE_COUNT 32
#define ANM_INSTR_ARG_COUNT 10

// A rectangle of a loaded ANM file's texture.
typedef struct {
    int32_t texture; // ANM_SLOT_TEXTURE(file slot, n) of texture.h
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
} ANM_SPRITE;

typedef union {
    int32_t i;
    float f;
} ANM_ARG;

// One parsed ANM script instruction.
typedef struct {
    int16_t opcode;
    int16_t time;
    uint16_t param_mask; // bit n: args[n] may name a variable
    ANM_ARG args[ANM_INSTR_ARG_COUNT];
} ANM_INSTR;

// Holds a script's instructions up to and including its end marker.
typedef struct {
    ANM_INSTR *instrs;
    int32_t count;
} ANM_SCRIPT;

// Holds one loaded ANM file: a chain of version 7 ANMs whose sprites and
// scripts it numbers in order.
typedef struct {
    bool loaded;
    int32_t slot;
    int32_t texture_count;
    int32_t sprite_count;
    ANM_SPRITE *sprites;
    int32_t script_count;
    ANM_SCRIPT *scripts;
} ANM_FILE;

// Loads the file at path into slot: a chain of version 7 ANMs, each with
// its own texture, ANM_SLOT_TEXTURE(slot, n) for the nth.
RESULT Anm_Load(int32_t slot, const char *path);

// Like Anm_Load, unless slot holds a file already: then keeps that file.
RESULT Anm_LoadCached(int32_t slot, const char *path);

// Releases the file in slot, its textures, sprites and scripts.
void Anm_Free(int32_t slot);

// Returns the file in slot, or nullptr when slot is out of range or empty.
const ANM_FILE *Anm_GetFile(int32_t slot);
