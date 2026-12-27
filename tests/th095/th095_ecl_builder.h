#pragma once

#include <stddef.h>
#include <stdint.h>

// Builds a th095 ECL file byte for byte: the header, the timeline table,
// the subroutine table, the subroutines, then the one timeline. Tests use
// it instead of the game's data.

#define ECL_BUILDER_MAX_SUBS 4
#define ECL_BUILDER_MAX_SUB_BYTES 1024
#define ECL_BUILDER_MAX_TIMELINE_BYTES 256
#define ECL_BUILDER_MAX_SIZE 8192

typedef struct {
    uint8_t subs[ECL_BUILDER_MAX_SUBS][ECL_BUILDER_MAX_SUB_BYTES];
    size_t sub_lengths[ECL_BUILDER_MAX_SUBS];
    int32_t sub_count;
    uint8_t timeline[ECL_BUILDER_MAX_TIMELINE_BYTES];
    size_t timeline_length;
} ECL_BUILDER;

// Clears b to a file with no subroutines and an empty timeline.
void EclBuilder_Init(ECL_BUILDER *b);

// Starts a new, empty subroutine and returns its number.
int32_t EclBuilder_BeginSub(ECL_BUILDER *b);

// Appends one instruction to subroutine sub, with count 32-bit argument
// words; a float argument is passed through its bits. Returns its byte
// offset from the start of the subroutine, for the jumps that target it.
int32_t EclBuilder_Instr(
    ECL_BUILDER *b, int32_t sub, int32_t time, int16_t opcode,
    uint16_t param_mask, const uint32_t *words, int32_t count);

// Appends an instruction as EclBuilder_Instr does, with the words that
// follow param_mask.
#define ECL_BUILDER_INSTR(b, sub, time, opcode, param_mask, ...)               \
    EclBuilder_Instr(                                                          \
        b, sub, time, opcode, param_mask, (const uint32_t[]) { __VA_ARGS__ },  \
        (int32_t)(sizeof((const uint32_t[]) { __VA_ARGS__ }) / 4))

// Appends a timeline instruction that spawns an enemy on sub at x and y
// in frame time, with life 1, no item and score 100.
void EclBuilder_Spawn(
    ECL_BUILDER *b, int32_t time, int32_t sub, float x, float y);

// Writes the file as the loose file name in directory.
void EclBuilder_WriteFile(
    const ECL_BUILDER *b, const char *directory, const char *name);

// Returns the bits of value.
uint32_t EclBuilder_Float(float value);
