#include "tests/th095/th095_ecl_builder.h"

#include "tests/th095/th095_data.h"

#include "core/base/assert.h"

#include <string.h>

#define M_VERSION 0x800
#define M_TIMELINE_COUNT 16
#define M_INSTR_HEADER_SIZE 12
#define M_TIMELINE_HEADER_SIZE 8

static void M_Put(
    uint8_t *const out, size_t *const at, const void *data, size_t n)
{
    memcpy(&out[*at], data, n);
    *at += n;
}

static void M_PutI32(uint8_t *const out, size_t *const at, const int32_t v)
{
    M_Put(out, at, &v, 4);
}

void EclBuilder_Init(ECL_BUILDER *const b)
{
    memset(b, 0, sizeof(*b));
}

int32_t EclBuilder_BeginSub(ECL_BUILDER *const b)
{
    ASSERT(b->sub_count < ECL_BUILDER_MAX_SUBS);
    return b->sub_count++;
}

int32_t EclBuilder_Instr(
    ECL_BUILDER *const b, const int32_t sub, const int32_t time,
    const int16_t opcode, const uint16_t param_mask,
    const uint32_t *const words, const int32_t count)
{
    uint8_t *const out = b->subs[sub];
    size_t *const at = &b->sub_lengths[sub];
    const int32_t offset = (int32_t)*at;
    const int16_t size = (int16_t)(M_INSTR_HEADER_SIZE + 4 * count);
    const uint16_t reserved = 0xff00;
    M_PutI32(out, at, time);
    M_Put(out, at, &opcode, 2);
    M_Put(out, at, &size, 2);
    M_Put(out, at, &reserved, 2);
    M_Put(out, at, &param_mask, 2);
    M_Put(out, at, words, 4 * (size_t)count);
    return offset;
}

void EclBuilder_Spawn(
    ECL_BUILDER *const b, const int32_t time, const int32_t sub, const float x,
    const float y)
{
    uint8_t *const out = b->timeline;
    size_t *const at = &b->timeline_length;
    const int16_t opcode = 0;
    const uint8_t size = M_TIMELINE_HEADER_SIZE + 24;
    const uint8_t pad = 0;
    M_PutI32(out, at, time);
    M_Put(out, at, &opcode, 2);
    M_Put(out, at, &size, 1);
    M_Put(out, at, &pad, 1);
    const uint32_t words[6] = {
        (uint32_t)sub,       EclBuilder_Float(x),
        EclBuilder_Float(y), 1,
        (uint32_t)-1,        100,
    };
    M_Put(out, at, words, sizeof(words));
}

void EclBuilder_WriteFile(
    const ECL_BUILDER *const b, const char *const directory,
    const char *const name)
{
    static uint8_t out[ECL_BUILDER_MAX_SIZE];
    memset(out, 0, sizeof(out));
    size_t at = 0;
    const int16_t sub_count = (int16_t)b->sub_count;
    const int16_t timeline_count = 1;
    M_PutI32(out, &at, M_VERSION);
    M_Put(out, &at, &sub_count, 2);
    M_Put(out, &at, &timeline_count, 2);
    size_t data = at + 4 * M_TIMELINE_COUNT + 4 * (size_t)b->sub_count;
    size_t sub_offset = data;
    for (int32_t i = 0; i < b->sub_count; i++) {
        sub_offset += b->sub_lengths[i] + M_INSTR_HEADER_SIZE;
    }
    M_PutI32(out, &at, (int32_t)sub_offset);
    at += 4 * (M_TIMELINE_COUNT - 1);
    for (int32_t i = 0; i < b->sub_count; i++) {
        M_PutI32(out, &at, (int32_t)data);
        data += b->sub_lengths[i] + M_INSTR_HEADER_SIZE;
    }
    const uint8_t end[M_INSTR_HEADER_SIZE] = { 0xff, 0xff, 0xff, 0xff };
    for (int32_t i = 0; i < b->sub_count; i++) {
        M_Put(out, &at, b->subs[i], b->sub_lengths[i]);
        M_Put(out, &at, end, sizeof(end));
    }
    M_Put(out, &at, b->timeline, b->timeline_length);
    M_PutI32(out, &at, -1);
    ASSERT(at <= sizeof(out));
    Th095Data_WriteFile(directory, name, out, at);
}

uint32_t EclBuilder_Float(const float value)
{
    uint32_t bits;
    memcpy(&bits, &value, 4);
    return bits;
}
