#include "thcrap/msg09.h"

#include "thcrap/script_diff.h"

#include "core/base/array.h"
#include "core/base/cp932.h"
#include "core/base/memory.h"
#include "core/io/reader.h"

#include <string.h>

#define M_TEXT_OP 16
#define M_TEXT_KEY 0x77
#define M_TEXT_STEP 7
#define M_TEXT_STEP_STEP 0x10

typedef ARRAY(MSG_INSTR) M_INSTRS;

static bool M_IsAutoLine(const uint8_t opcode)
{
    return opcode == M_TEXT_OP;
}

static bool M_IsAutoEnd(const uint8_t opcode)
{
    return opcode == 4 || opcode == 15;
}

static const THCRAP_MSG_FORMAT m_Format = {
    .line = THCRAP_MSG_NO_OPCODE,
    .nameplate = THCRAP_MSG_NO_OPCODE,
    .line_count = 2,
    .is_final = Msg_IsFinalOp,
    .is_auto_line = M_IsAutoLine,
    .is_auto_end = M_IsAutoEnd,
};

static RESULT M_ReadText(
    const uint8_t *const data, const size_t size, char **const text)
{
    char bytes[UINT8_MAX];
    uint8_t key = M_TEXT_KEY;
    uint8_t step = M_TEXT_STEP;
    for (size_t i = 0; i < size; i++) {
        bytes[i] = (char)(data[i] ^ key);
        if (bytes[i] == '\0') {
            return Cp932_DecodeText(bytes, i, text);
        }
        key = (uint8_t)(key + step);
        step = (uint8_t)(step + M_TEXT_STEP_STEP);
    }
    return FAIL("dialogue text runs past its instruction");
}

static RESULT M_ReadScript(
    READER *const reader, const THCRAP_MSG_FORMAT *const format,
    MSG_SCRIPT *const script)
{
    M_INSTRS instrs;
    Array_Create(&instrs, &g_HeapAllocator);
    RESULT result = OK;
    while (true) {
        MSG_INSTR instr = {
            // This patch projection retains the source instruction, not
            // its execution arguments, in value.
            .value = (int32_t)Reader_Tell(reader),
        };
        instr.time = Reader_ReadU16(reader);
        instr.opcode = Reader_ReadU8(reader);
        const uint8_t size = Reader_ReadU8(reader);
        uint8_t args[UINT8_MAX];
        Reader_ReadBytes(reader, args, size);
        result = Reader_Result(reader);
        if (IS_OK(result) && format->is_auto_line(instr.opcode)) {
            result = M_ReadText(args, size, &instr.text);
        }
        if (!IS_OK(result)) {
            Mem_Free(instr.text);
            break;
        }
        Array_Append(&instrs, instr);
        if (instr.opcode == 0) {
            break;
        }
    }
    script->count = instrs.count;
    script->instrs = instrs.items;
    return result;
}

static RESULT M_Read(
    const uint8_t *const data, const size_t size,
    const THCRAP_MSG_FORMAT *const format, MSG_FILE *const file)
{
    FAIL_IF(size > INT32_MAX, "dialogue exceeds its offset range");
    READER reader;
    Reader_OpenBuffer(&reader, data, size, nullptr);
    const int32_t count = Reader_ReadI32(&reader);
    MUST(Reader_Result(&reader));
    FAIL_IF(
        count < 0 || (size_t)count > Reader_Remaining(&reader) / 8,
        "Invalid dialogue script table");
    file->count = count;
    file->scripts = Mem_AllocArrZ((size_t)count, sizeof(MSG_SCRIPT));
    const size_t header_size = 4 + (size_t)count * 8;
    for (int32_t i = 0; i < count; i++) {
        Reader_Seek(&reader, 4 + (size_t)i * 8);
        const uint32_t offset = Reader_ReadU32(&reader);
        if (offset == 0) {
            continue;
        }
        FAIL_IF(
            offset < header_size || offset >= size,
            "dialogue script %d has an invalid offset", i);
        Reader_Seek(&reader, offset);
        MUST(M_ReadScript(&reader, format, &file->scripts[i]), "script %d", i);
    }
    return OK;
}

static RESULT M_WriteText(const MSG_INSTR *const instr, WRITER *const writer)
{
    const char *const text = instr->text != nullptr ? instr->text : "";
    const size_t length = strlen(text);
    const size_t prefix = instr->removes_note ? 1 : 0;
    FAIL_IF(
        length + prefix >= UINT8_MAX,
        "dialogue line exceeds its instruction size");
    Writer_WriteU16(writer, (uint16_t)instr->time);
    Writer_WriteU8(writer, instr->opcode);
    Writer_WriteU8(writer, (uint8_t)(length + prefix + 1));
    uint8_t key = M_TEXT_KEY;
    uint8_t step = M_TEXT_STEP;
    for (size_t i = 0; i <= length + prefix; i++) {
        uint8_t byte;
        if (prefix != 0 && i == 0) {
            byte = MSG_REMOVES_NOTE;
        } else {
            byte = (uint8_t)text[i - prefix];
        }
        Writer_WriteU8(writer, byte ^ key);
        key = (uint8_t)(key + step);
        step = (uint8_t)(step + M_TEXT_STEP_STEP);
    }
    return Writer_Result(writer);
}

static RESULT M_Write(
    const uint8_t *const data, const MSG_FILE *const file,
    const THCRAP_MSG_FORMAT *const format, WRITER *const writer)
{
    const size_t start = Writer_Tell(writer);
    Writer_WriteBytes(writer, data, 4 + (size_t)file->count * 8);
    for (int32_t i = 0; i < file->count; i++) {
        const MSG_SCRIPT *const script = &file->scripts[i];
        if (script->count == 0) {
            continue;
        }
        const size_t offset = Writer_Tell(writer) - start;
        FAIL_IF(offset > UINT32_MAX, "dialogue exceeds its offset range");
        for (int32_t j = 0; j < script->count; j++) {
            const MSG_INSTR *const instr = &script->instrs[j];
            const uint8_t *const source = data + instr->value;
            if (format->is_auto_line(instr->opcode)) {
                char *original = nullptr;
                MUST(M_ReadText(source + 4, source[3], &original));
                const bool unchanged =
                    !instr->removes_note && strcmp(original, instr->text) == 0;
                Mem_Free(original);
                if (!unchanged) {
                    MUST(M_WriteText(instr, writer));
                    continue;
                }
            }
            Writer_WriteBytes(writer, source, 4u + source[3]);
        }
        const size_t end = Writer_Tell(writer);
        Writer_Seek(writer, start + 4 + (size_t)i * 8);
        Writer_WriteU32(writer, (uint32_t)offset);
        Writer_Seek(writer, end);
    }
    return Writer_Result(writer);
}

RESULT ThcrapMsg09_WriteAs(
    const uint8_t *const data, const size_t size, const JSON_VALUE *const diff,
    const THCRAP_MSG_FORMAT *const format, WRITER *const writer)
{
    MSG_FILE file = {};
    RESULT result = M_Read(data, size, format, &file);
    if (IS_OK(result)) {
        ThcrapScriptDiff_ApplyMsg(file.scripts, file.count, diff, *format);
        result = M_Write(data, &file, format, writer);
    }
    Msg_Free(&file);
    return result;
}

RESULT ThcrapMsg09_Write(
    const uint8_t *const data, const size_t size, const JSON_VALUE *const diff,
    WRITER *const writer)
{
    return ThcrapMsg09_WriteAs(data, size, diff, &m_Format, writer);
}
