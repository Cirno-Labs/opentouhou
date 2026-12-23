#include "tests/th10/th10_msg_builder.h"

#include "tests/test.h"
#include "tests/th10/th10_data.h"

#include "core/base/allocator.h"
#include "core/base/result.h"

#include <string.h>

#define M_TEXT_MAX 64

void MsgBuilder_Init(TH10_MSG_BUILDER *const b, const int32_t count)
{
    CHECK(count > 0 && count <= TH10_MSG_MAX_SCRIPTS);
    memset(b, 0, sizeof(*b));
    b->count = count;
    Writer_OpenBuffer(&b->writer, &g_HeapAllocator, "msg");
    Writer_WriteI32(&b->writer, count);
    for (int32_t i = 0; i < count; i++) {
        Writer_WriteI32(&b->writer, 0);
        Writer_WriteI32(&b->writer, 0);
    }
    MsgBuilder_NextScript(b);
}

void MsgBuilder_NextScript(TH10_MSG_BUILDER *const b)
{
    CHECK(b->next < b->count);
    b->offsets[b->next] = Writer_Tell(&b->writer);
    b->next++;
}

void MsgBuilder_Instr(
    TH10_MSG_BUILDER *const b, const uint16_t time, const uint8_t opcode,
    const void *const args, const uint8_t size)
{
    Writer_WriteU16(&b->writer, time);
    Writer_WriteU8(&b->writer, opcode);
    Writer_WriteU8(&b->writer, size);
    Writer_WriteBytes(&b->writer, args, size);
}

void MsgBuilder_Value(
    TH10_MSG_BUILDER *const b, const uint16_t time, const uint8_t opcode,
    const int32_t value)
{
    MsgBuilder_Instr(b, time, opcode, &value, sizeof(value));
}

void MsgBuilder_Text(
    TH10_MSG_BUILDER *const b, const uint8_t opcode, const char *const text)
{
    uint8_t args[M_TEXT_MAX];
    uint8_t key = 0x77;
    uint8_t step = 7;
    const size_t length = strlen(text) + 1;
    CHECK(length <= M_TEXT_MAX);
    for (size_t i = 0; i < length; i++) {
        args[i] = (uint8_t)text[i] ^ key;
        key = (uint8_t)(key + step);
        step = (uint8_t)(step + 0x10);
    }
    MsgBuilder_Instr(b, 0, opcode, args, (uint8_t)length);
}

uint8_t *MsgBuilder_Build(TH10_MSG_BUILDER *const b, size_t *const size)
{
    const size_t end = Writer_Tell(&b->writer);
    for (int32_t i = 0; i < b->next; i++) {
        Writer_Seek(&b->writer, 4 + 8 * (size_t)i);
        Writer_WriteI32(&b->writer, (int32_t)b->offsets[i]);
    }
    Writer_Seek(&b->writer, end);
    uint8_t *const bytes = Writer_TakeBuffer(&b->writer, size);
    CHECK(Result_Log(Writer_Close(&b->writer), LOG_LEVEL_ERROR));
    return bytes;
}

void MsgBuilder_WriteFile(
    TH10_MSG_BUILDER *const b, const char *const directory,
    const char *const name)
{
    size_t size = 0;
    uint8_t *const bytes = MsgBuilder_Build(b, &size);
    Th10Data_WriteFile(directory, name, bytes, size);
    Allocator_Free(&g_HeapAllocator, bytes, size);
}
