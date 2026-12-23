#pragma once

// Builds ECL v2 files for tests: a SCPT header, the include lists and
// subroutines of instructions.

#include "th10/enemy/ecl/file.h"

#include <stddef.h>
#include <stdint.h>

#define TH10_ECL_WORD_COUNT 24

// Holds one instruction. For the jumps, words[0] counts instructions from
// this one to the target, which the builder turns into bytes.
typedef struct {
    int32_t time;
    int16_t opcode;
    uint16_t param_mask;
    uint8_t rank_mask; // 0 builds 0xFF
    uint8_t arg_count;
    int32_t word_count;
    ECL_ARG words[TH10_ECL_WORD_COUNT];
} TH10_ECL_INSTR;

typedef struct {
    const char *name;
    const TH10_ECL_INSTR *instrs;
    int32_t count;
} TH10_ECL_SUB;

// Writes a file of subs into out, with an ANIM chunk of no files and an
// ECLI chunk of includes when include_count is above 0. Returns its size.
size_t Th10Ecl_Build(
    uint8_t *out, size_t capacity, const char *const *includes,
    int32_t include_count, const TH10_ECL_SUB *subs, int32_t sub_count);

// Like Th10Ecl_Build, with the ANM files anms in the ANIM chunk, which it
// writes when either list holds files.
size_t Th10Ecl_BuildListing(
    uint8_t *out, size_t capacity, const char *const *anms, int32_t anm_count,
    const char *const *includes, int32_t include_count,
    const TH10_ECL_SUB *subs, int32_t sub_count);

// Writes name as a length word and its NUL-padded bytes at words. Returns
// the number of words written.
int32_t Th10Ecl_PutName(ECL_ARG *words, const char *name);
