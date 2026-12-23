#include "tests/th10/th10_ecl_builder.h"

#include "tests/test.h"

#include <string.h>

typedef struct {
    uint8_t *bytes;
    size_t capacity;
    size_t size;
} M_OUT;

static void M_Put(M_OUT *const out, const void *const data, const size_t n)
{
    CHECK(out->size + n <= out->capacity);
    memcpy(out->bytes + out->size, data, n);
    out->size += n;
}

static void M_PutI32(M_OUT *const out, const int32_t value)
{
    M_Put(out, &value, sizeof(value));
}

static void M_PutText(M_OUT *const out, const char *const text)
{
    M_Put(out, text, strlen(text) + 1);
}

static void M_Align(M_OUT *const out)
{
    while (out->size % 4 != 0) {
        M_Put(out, "", 1);
    }
}

static size_t M_InstrSize(const TH10_ECL_INSTR *const instr)
{
    return 16 + (size_t)instr->word_count * 4;
}

static void M_PutInstrs(M_OUT *const out, const TH10_ECL_SUB *const sub)
{
    for (int32_t i = 0; i < sub->count; i++) {
        TH10_ECL_INSTR instr = sub->instrs[i];
        if (instr.opcode >= ECL_OP_JUMP
            && instr.opcode <= ECL_OP_JUMP_NOT_ZERO) {
            int32_t bytes = 0;
            const int32_t delta = instr.words[0].i;
            for (int32_t n = 0; n < delta; n++) {
                bytes += (int32_t)M_InstrSize(&sub->instrs[i + n]);
            }
            for (int32_t n = 0; n > delta; n--) {
                bytes -= (int32_t)M_InstrSize(&sub->instrs[i + n - 1]);
            }
            instr.words[0].i = bytes;
        }
        M_PutI32(out, instr.time);
        const uint32_t word1 =
            (uint16_t)instr.opcode | (uint32_t)M_InstrSize(&instr) << 16;
        M_PutI32(out, (int32_t)word1);
        const uint8_t rank = instr.rank_mask != 0 ? instr.rank_mask : 0xFF;
        const uint32_t word2 = instr.param_mask | (uint32_t)rank << 16
            | (uint32_t)instr.arg_count << 24;
        M_PutI32(out, (int32_t)word2);
        M_PutI32(out, 0);
        M_Put(out, instr.words, (size_t)instr.word_count * 4);
    }
}

size_t Th10Ecl_Build(
    uint8_t *const bytes, const size_t capacity,
    const char *const *const includes, const int32_t include_count,
    const TH10_ECL_SUB *const subs, const int32_t sub_count)
{
    return Th10Ecl_BuildListing(
        bytes, capacity, nullptr, 0, includes, include_count, subs, sub_count);
}

size_t Th10Ecl_BuildListing(
    uint8_t *const bytes, const size_t capacity, const char *const *const anms,
    const int32_t anm_count, const char *const *const includes,
    const int32_t include_count, const TH10_ECL_SUB *const subs,
    const int32_t sub_count)
{
    M_OUT out = { .bytes = bytes, .capacity = capacity };
    M_PutI32(&out, 0x54504353);
    M_PutI32(&out, 0); // version and chunk size, filled below
    M_PutI32(&out, 0x24);
    M_PutI32(&out, 0);
    M_PutI32(&out, sub_count);
    for (int32_t i = 0; i < 4; i++) {
        M_PutI32(&out, 0);
    }
    if (anm_count > 0 || include_count > 0) {
        M_PutI32(&out, 0x4D494E41);
        M_PutI32(&out, anm_count);
        for (int32_t i = 0; i < anm_count; i++) {
            M_PutText(&out, anms[i]);
        }
        M_Align(&out);
        M_PutI32(&out, 0x494C4345);
        M_PutI32(&out, include_count);
        for (int32_t i = 0; i < include_count; i++) {
            M_PutText(&out, includes[i]);
        }
        M_Align(&out);
    }
    const uint32_t version = 1 | (uint32_t)(out.size - 0x24) << 16;
    memcpy(bytes + 4, &version, sizeof(version));
    const size_t table = out.size;
    for (int32_t i = 0; i < sub_count; i++) {
        M_PutI32(&out, 0);
    }
    for (int32_t i = 0; i < sub_count; i++) {
        M_PutText(&out, subs[i].name);
    }
    M_Align(&out);
    for (int32_t i = 0; i < sub_count; i++) {
        const int32_t offset = (int32_t)out.size;
        memcpy(bytes + table + (size_t)i * 4, &offset, sizeof(offset));
        M_Put(&out, "ECLH", 4);
        for (int32_t n = 0; n < 3; n++) {
            M_PutI32(&out, 0);
        }
        M_PutInstrs(&out, &subs[i]);
    }
    return out.size;
}

int32_t Th10Ecl_PutName(ECL_ARG *const words, const char *const name)
{
    const int32_t length = (int32_t)(strlen(name) + 4) / 4 * 4;
    words[0].i = length;
    memset(&words[1], 0, (size_t)length);
    memcpy(&words[1], name, strlen(name));
    return 1 + length / 4;
}
