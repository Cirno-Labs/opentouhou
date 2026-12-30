#include "tests/th11/th11_ecl_builder.h"

#include "tests/test.h"

#include "core/base/memory.h"
#include "core/io/writer.h"

#include <string.h>

typedef struct {
    WRITER writer;
    size_t capacity;
} M_OUT;

static void M_Put(M_OUT *const out, const void *const data, const size_t n)
{
    CHECK(Writer_Tell(&out->writer) + n <= out->capacity);
    Writer_WriteBytes(&out->writer, data, n);
}

static void M_PutI32(M_OUT *const out, const int32_t value)
{
    CHECK(Writer_Tell(&out->writer) + 4 <= out->capacity);
    Writer_WriteI32(&out->writer, value);
}

static void M_PutText(M_OUT *const out, const char *const text)
{
    M_Put(out, text, strlen(text) + 1);
}

static void M_Align(M_OUT *const out)
{
    while (Writer_Tell(&out->writer) % 4 != 0) {
        M_Put(out, "", 1);
    }
}

static size_t M_InstrSize(const TH11_ECL_INSTR *const instr)
{
    return 16 + (size_t)instr->word_count * 4;
}

static void M_PutInstrs(M_OUT *const out, const TH11_ECL_SUB *const sub)
{
    for (int32_t i = 0; i < sub->count; i++) {
        TH11_ECL_INSTR instr = sub->instrs[i];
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
        for (int32_t n = 0; n < instr.word_count; n++) {
            M_PutI32(out, instr.words[n].i);
        }
    }
}

size_t Th11Ecl_Build(
    uint8_t *const bytes, const size_t capacity,
    const char *const *const includes, const int32_t include_count,
    const TH11_ECL_SUB *const subs, const int32_t sub_count)
{
    return Th11Ecl_BuildListing(
        bytes, capacity, nullptr, 0, includes, include_count, subs, sub_count);
}

size_t Th11Ecl_BuildListing(
    uint8_t *const bytes, const size_t capacity, const char *const *const anms,
    const int32_t anm_count, const char *const *const includes,
    const int32_t include_count, const TH11_ECL_SUB *const subs,
    const int32_t sub_count)
{
    M_OUT out = { .capacity = capacity };
    Writer_OpenBuffer(&out.writer, &g_HeapAllocator, nullptr);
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
    const uint32_t version =
        1 | (uint32_t)(Writer_Tell(&out.writer) - 0x24) << 16;
    const size_t table = Writer_Tell(&out.writer);
    Writer_Seek(&out.writer, 4);
    Writer_WriteU32(&out.writer, version);
    Writer_Seek(&out.writer, table);
    for (int32_t i = 0; i < sub_count; i++) {
        M_PutI32(&out, 0);
    }
    for (int32_t i = 0; i < sub_count; i++) {
        M_PutText(&out, subs[i].name);
    }
    M_Align(&out);
    for (int32_t i = 0; i < sub_count; i++) {
        const int32_t offset = (int32_t)Writer_Tell(&out.writer);
        Writer_Seek(&out.writer, table + (size_t)i * 4);
        Writer_WriteI32(&out.writer, offset);
        Writer_Seek(&out.writer, (size_t)offset);
        M_Put(&out, "ECLH", 4);
        for (int32_t n = 0; n < 3; n++) {
            M_PutI32(&out, 0);
        }
        M_PutInstrs(&out, &subs[i]);
    }
    size_t size;
    uint8_t *const data = Writer_TakeBuffer(&out.writer, &size);
    CHECK(Result_Log(Writer_Close(&out.writer), LOG_LEVEL_ERROR));
    memcpy(bytes, data, size);
    Allocator_Free(&g_HeapAllocator, data, size);
    return size;
}

int32_t Th11Ecl_PutName(ECL_ARG *const words, const char *const name)
{
    const int32_t length = (int32_t)(strlen(name) + 4) / 4 * 4;
    words[0].i = length;
    const size_t text_size = strlen(name);
    for (int32_t i = 0; i < length / 4; i++) {
        uint32_t value = 0;
        for (int32_t j = 0; j < 4; j++) {
            const size_t at = (size_t)i * 4 + j;
            if (at < text_size) {
                value |= (uint32_t)(uint8_t)name[at] << (j * 8);
            }
        }
        words[i + 1].i = (int32_t)value;
    }
    return 1 + length / 4;
}
