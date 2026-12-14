#include "tests/th09/th09_ecl_builder.h"

#include "core/base/assert.h"

#include <string.h>

#define M_VERSION 0x900
#define M_HEADER_SIZE 8
#define M_INSTR_HEADER_SIZE 12
#define M_TIMELINE_COUNT 1
#define M_SUB_TABLE (M_HEADER_SIZE + 4 * M_TIMELINE_COUNT)

static void M_PutU32(uint8_t *const out, const uint32_t value)
{
    out[0] = (uint8_t)(value & 0xff);
    out[1] = (uint8_t)((value >> 8) & 0xff);
    out[2] = (uint8_t)((value >> 16) & 0xff);
    out[3] = (uint8_t)((value >> 24) & 0xff);
}

static void M_PutU16(uint8_t *const out, const uint16_t value)
{
    out[0] = (uint8_t)(value & 0xff);
    out[1] = (uint8_t)((value >> 8) & 0xff);
}

void EclBuilder_Init(ECL_BUILDER *const b)
{
    memset(b, 0, sizeof(*b));
}

int32_t EclBuilder_BeginSub(ECL_BUILDER *const b)
{
    ASSERT(b->sub_count < ECL_BUILDER_MAX_SUBS);
    b->subs[b->sub_count].length = 0;
    return b->sub_count++;
}

int32_t EclBuilder_Instr(
    ECL_BUILDER *const b, const int32_t sub, const int32_t time,
    const int16_t opcode, const uint8_t difficulty_mask,
    const uint16_t param_mask, const uint32_t *const words, const int32_t count)
{
    ECL_BUILDER_SUB *const s = &b->subs[sub];
    const int32_t offset = (int32_t)s->length;
    const size_t size = (size_t)count * 4;
    ASSERT(count >= 0);
    ASSERT(s->length + M_INSTR_HEADER_SIZE + size <= sizeof(s->bytes));
    uint8_t *const out = &s->bytes[s->length];
    M_PutU32(out, (uint32_t)time);
    M_PutU16(out + 4, (uint16_t)opcode);
    M_PutU16(out + 6, (uint16_t)(M_INSTR_HEADER_SIZE + size));
    out[8] = 0;
    out[9] = difficulty_mask;
    M_PutU16(out + 10, param_mask);
    for (int32_t i = 0; i < count; i++) {
        M_PutU32(out + M_INSTR_HEADER_SIZE + i * 4, words[i]);
    }
    s->length += M_INSTR_HEADER_SIZE + size;
    return offset;
}

void EclBuilder_SetArg(
    ECL_BUILDER *const b, const int32_t sub, const int32_t offset,
    const int32_t index, const uint32_t value)
{
    M_PutU32(
        &b->subs[sub].bytes[offset + M_INSTR_HEADER_SIZE + index * 4], value);
}

size_t EclBuilder_Build(const ECL_BUILDER *const b, uint8_t *const out)
{
    size_t pos = M_SUB_TABLE + (size_t)b->sub_count * 4;
    ASSERT(pos <= ECL_BUILDER_MAX_SIZE);
    memset(out, 0, pos);
    M_PutU32(out, M_VERSION);
    M_PutU16(out + 4, (uint16_t)b->sub_count);
    M_PutU16(out + 6, M_TIMELINE_COUNT);
    for (int32_t i = 0; i < b->sub_count; i++) {
        const ECL_BUILDER_SUB *const s = &b->subs[i];
        ASSERT(pos + s->length + M_INSTR_HEADER_SIZE <= ECL_BUILDER_MAX_SIZE);
        M_PutU32(&out[M_SUB_TABLE + i * 4], (uint32_t)pos);
        memcpy(&out[pos], s->bytes, s->length);
        pos += s->length;
        M_PutU32(&out[pos], 0xffffffffu);
        M_PutU16(&out[pos + 4], 0xffff);
        M_PutU16(&out[pos + 6], M_INSTR_HEADER_SIZE);
        memset(&out[pos + 8], 0, 4);
        pos += M_INSTR_HEADER_SIZE;
    }
    ASSERT(pos + 4 <= ECL_BUILDER_MAX_SIZE);
    M_PutU32(&out[M_HEADER_SIZE], (uint32_t)pos);
    M_PutU32(&out[pos], 0xffffffffu);
    return pos + 4;
}

uint32_t EclBuilder_Float(const float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}
