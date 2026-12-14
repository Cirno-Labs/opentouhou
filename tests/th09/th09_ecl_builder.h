#pragma once

#include <stddef.h>
#include <stdint.h>

// Builds a th09 ECL file byte for byte: the header with its version, the
// offset of its one empty timeline and the subroutine table, the
// subroutines, then the timeline. Tests use it instead of the game's data.

#define ECL_BUILDER_MAX_SUBS 16
#define ECL_BUILDER_MAX_SUB_BYTES 2048
#define ECL_BUILDER_MAX_SIZE 40960

typedef struct {
    uint8_t bytes[ECL_BUILDER_MAX_SUB_BYTES];
    size_t length;
} ECL_BUILDER_SUB;

typedef struct {
    ECL_BUILDER_SUB subs[ECL_BUILDER_MAX_SUBS];
    int32_t sub_count;
} ECL_BUILDER;

// Clears b to a file with no subroutines.
void EclBuilder_Init(ECL_BUILDER *b);

// Starts a new, empty subroutine and returns its number.
int32_t EclBuilder_BeginSub(ECL_BUILDER *b);

// Appends one instruction to subroutine sub, with count 32-bit argument
// words; a float argument is passed through its bits. Returns its byte
// offset from the start of the subroutine, for the jumps that target it.
int32_t EclBuilder_Instr(
    ECL_BUILDER *b, int32_t sub, int32_t time, int16_t opcode,
    uint8_t difficulty_mask, uint16_t param_mask, const uint32_t *words,
    int32_t count);

// Overwrites argument word index of the instruction at offset in sub.
void EclBuilder_SetArg(
    ECL_BUILDER *b, int32_t sub, int32_t offset, int32_t index, uint32_t value);

// Assembles the file into out (at least ECL_BUILDER_MAX_SIZE bytes) and
// returns its size. Each subroutine ends with a 12-byte instruction of
// time -1, the timeline with the 4-byte terminator time -1.
size_t EclBuilder_Build(const ECL_BUILDER *b, uint8_t *out);

// Returns the bits of value.
uint32_t EclBuilder_Float(float value);
