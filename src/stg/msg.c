#include "stg/msg.h"

#include "core/base/array.h"
#include "core/base/cp932.h"
#include "core/base/memory.h"
#include "core/base/utils.h"

#include <string.h>

#define M_TEXT_OFFSET 4
#define M_HEADER_SIZE 4

typedef ARRAY(uint8_t) M_BYTES;

bool Msg_IsFinalOp(const uint8_t opcode)
{
    return opcode == MSG_OP_END || opcode == MSG_OP_HALT
        || opcode == MSG_OP_NEXT_SCENE;
}

// Returns whether opcode carries a text.
static bool M_HasText(const uint8_t opcode)
{
    return opcode == MSG_OP_LINE || opcode == MSG_OP_NAMEPLATE
        || opcode == MSG_OP_TEXT || opcode == MSG_OP_FIRST_CHOICE
        || opcode == MSG_OP_SECOND_CHOICE;
}

static size_t M_ArgsSize(const uint8_t opcode)
{
    switch (opcode) {
    case MSG_OP_PORTRAIT_SCRIPT:
    case MSG_OP_PORTRAIT_SPRITE:
    case MSG_OP_WAIT:
    case MSG_OP_SONG:
        return 4;
    case MSG_OP_LINE:
    case MSG_OP_NAMEPLATE:
        return M_TEXT_OFFSET + 1;
    case MSG_OP_INTERRUPT:
        return 3;
    case MSG_OP_SKIPPABLE:
    case MSG_OP_TEXT_BOX:
    case MSG_OP_TEXT:
    case MSG_OP_FIRST_CHOICE:
    case MSG_OP_SECOND_CHOICE:
        return 1;
    case MSG_OP_CHOOSE:
        return 4;
    case MSG_OP_SPEAKER_SPRITE:
        return 8;
    case MSG_OP_SPEAKER:
        return 4 + 4 * MSG_PORTRAIT_COUNT;
    default:
        return 0;
    }
}

static RESULT M_CheckInstr(
    const MSG_LIMITS *const limits, const MSG_INSTR *const instr)
{
    switch (instr->opcode) {
    case MSG_OP_PORTRAIT_SCRIPT:
    case MSG_OP_PORTRAIT_SPRITE:
    case MSG_OP_SPEAKER:
    case MSG_OP_SPEAKER_SPRITE:
        FAIL_IF(
            instr->who < 0 || instr->who >= limits->side_count,
            "a portrait instruction names side %d", instr->who);
        return OK;
    case MSG_OP_LINE:
    case MSG_OP_NAMEPLATE:
        FAIL_IF(
            instr->who < 0 || instr->who >= limits->side_count,
            "a text instruction names side %d", instr->who);
        FAIL_IF(
            instr->index < 0 || instr->index >= MSG_LINE_COUNT,
            "a text instruction names line %d", instr->index);
        return OK;
    case MSG_OP_INTERRUPT:
        FAIL_IF(
            instr->who < 0 || instr->who >= limits->interrupt_count,
            "an interrupt names sprite %d", instr->who);
        return OK;
    case MSG_OP_SONG:
        if (instr->value == -1 && limits->song_stops) {
            return OK;
        }
        FAIL_IF(
            instr->value < 0 || instr->value >= limits->song_count,
            "a song instruction names song %d", instr->value);
        return OK;
    default:
        return OK;
    }
}

// Reads the text of instr from args at offset up to its NUL. A text that
// fills UINT8_MAX bytes of arguments without a NUL reads on from reader.
static RESULT M_ReadText(
    READER *const reader, const MSG_LIMITS *const limits,
    const uint8_t *const args, const size_t size, const size_t offset,
    MSG_INSTR *const instr)
{
    M_BYTES text;
    Array_Create(&text, &g_HeapAllocator);
    bool ended = false;
    for (size_t i = offset; i < size && !ended; i++) {
        const uint8_t byte = (uint8_t)(args[i] ^ limits->text_key);
        ended = byte == '\0';
        Array_Append(&text, byte);
    }
    while (!ended && size == UINT8_MAX && Reader_Remaining(reader) > 0) {
        const uint8_t byte =
            (uint8_t)(Reader_ReadU8(reader) ^ limits->text_key);
        ended = byte == '\0';
        Array_Append(&text, byte);
    }
    RESULT result = OK;
    if (ended) {
        result = Cp932_DecodeText(
            (const char *)text.items, (size_t)text.count - 1, &instr->text);
    }
    Array_Free(&text);
    FAIL_IF(!ended, "the text runs past its instruction");
    MUST(result);
    instr->removes_note = instr->text[0] == MSG_REMOVES_NOTE;
    if (instr->removes_note) {
        memmove(instr->text, instr->text + 1, strlen(instr->text));
    }
    return OK;
}

// Reads the instruction at the position into instr, and moves to the next
// one. On failure, instr->text may hold a text to release.
static RESULT M_ReadInstr(
    READER *const reader, const MSG_LIMITS *const limits,
    MSG_INSTR *const instr)
{
    const size_t start = Reader_Tell(reader);
    instr->time = Reader_ReadU16(reader);
    instr->opcode = Reader_ReadU8(reader);
    const size_t size = Reader_ReadU8(reader);
    FAIL_IF(
        Reader_Failed(reader) || size > Reader_Remaining(reader),
        "the instruction at 0x%zx runs past the file", start);
    FAIL_IF(
        instr->opcode > limits->last_op,
        "the instruction at 0x%zx has opcode %d", start, instr->opcode);
    FAIL_IF(
        size < M_ArgsSize(instr->opcode),
        "the instruction at 0x%zx has %zu bytes of arguments", start, size);
    uint8_t args[UINT8_MAX] = {};
    Reader_ReadBytes(reader, args, size);
    READER fields;
    Reader_OpenBuffer(&fields, args, size, nullptr);
    switch (instr->opcode) {
    case MSG_OP_WAIT:
    case MSG_OP_SONG:
    case MSG_OP_CHOOSE:
        instr->value = Reader_ReadI32(&fields);
        break;
    case MSG_OP_SKIPPABLE:
    case MSG_OP_TEXT_BOX:
        instr->value = Reader_ReadU8(&fields);
        break;
    case MSG_OP_SPEAKER:
        instr->who = (int16_t)Reader_ReadI32(&fields);
        for (int32_t i = 0; i < MSG_PORTRAIT_COUNT; i++) {
            instr->sprites[i] = Reader_ReadI32(&fields);
        }
        break;
    case MSG_OP_SPEAKER_SPRITE:
        instr->who = (int16_t)Reader_ReadI32(&fields);
        instr->sprites[0] = Reader_ReadI32(&fields);
        break;
    case MSG_OP_TEXT:
    case MSG_OP_FIRST_CHOICE:
    case MSG_OP_SECOND_CHOICE:
        MUST(
            M_ReadText(reader, limits, args, size, 0, instr),
            "the text at 0x%zx", start);
        break;
    case MSG_OP_INTERRUPT:
        instr->who = Reader_ReadI16(&fields);
        instr->index = Reader_ReadU8(&fields);
        break;
    case MSG_OP_LINE:
    case MSG_OP_NAMEPLATE: {
        instr->who = Reader_ReadI16(&fields);
        instr->index = Reader_ReadI16(&fields);
        MUST(
            M_ReadText(reader, limits, args, size, M_TEXT_OFFSET, instr),
            "the text at 0x%zx", start);
        break;
    }
    case MSG_OP_PORTRAIT_SCRIPT:
    case MSG_OP_PORTRAIT_SPRITE:
        instr->who = Reader_ReadI16(&fields);
        instr->index = Reader_ReadI16(&fields);
        break;
    default:
        break;
    }
    return M_CheckInstr(limits, instr);
}

// Reads the script at offset up to the first instruction it stops on.
static RESULT M_ReadScript(
    READER *const reader, const MSG_LIMITS *const limits, const size_t offset,
    MSG_SCRIPT *const script)
{
    Reader_Seek(reader, offset);
    int32_t count = 0;
    MSG_INSTR instr;
    do {
        memset(&instr, 0, sizeof(instr));
        const RESULT result = M_ReadInstr(reader, limits, &instr);
        Mem_Free(instr.text);
        MUST(result, "instruction %d", count);
        count++;
    } while (!Msg_IsFinalOp(instr.opcode));

    script->instrs = Mem_AllocArrZ((size_t)count, sizeof(MSG_INSTR));
    script->count = count;
    Reader_Seek(reader, offset);
    for (int32_t i = 0; i < count; i++) {
        MUST(M_ReadInstr(reader, limits, &script->instrs[i]));
    }
    return OK;
}

static RESULT M_Read(
    READER *const reader, const MSG_LIMITS *const limits, MSG_FILE *const out)
{
    const int32_t count = Reader_ReadI32(reader);
    FAIL_IF(
        Reader_Failed(reader) || count < 0
            || (size_t)count > Reader_Remaining(reader) / 4,
        "bad header");
    out->scripts = Mem_AllocArrZ((size_t)count, sizeof(MSG_SCRIPT));
    out->count = count;
    for (int32_t i = 0; i < count; i++) {
        Reader_Seek(reader, 4 + 4 * (size_t)i);
        const int32_t offset = Reader_ReadI32(reader);
        FAIL_IF(offset < 0, "script %d starts at %d", i, offset);
        MUST(
            M_ReadScript(reader, limits, (size_t)offset, &out->scripts[i]),
            "script %d", i);
    }
    return OK;
}

RESULT Msg_Load(
    READER *const reader, const MSG_LIMITS *const limits, MSG_FILE *const out)
{
    memset(out, 0, sizeof(*out));
    const RESULT result = M_Read(reader, limits, out);
    if (!IS_OK(result)) {
        Msg_Free(out);
    }
    return result;
}

// Writes the text of instr with its NUL.
static void M_WriteText(
    WRITER *const writer, const MSG_LIMITS *const limits,
    const MSG_INSTR *const instr)
{
    if (instr->removes_note) {
        Writer_WriteU8(writer, (uint8_t)(MSG_REMOVES_NOTE ^ limits->text_key));
    }
    const char *const text = instr->text != nullptr ? instr->text : "";
    for (const char *c = text; *c != '\0'; c++) {
        Writer_WriteU8(writer, (uint8_t)((uint8_t)*c ^ limits->text_key));
    }
    Writer_WriteU8(writer, limits->text_key);
}

static void M_WriteInstr(
    WRITER *const writer, const MSG_LIMITS *const limits,
    const MSG_INSTR *const instr)
{
    Writer_WriteU16(writer, (uint16_t)instr->time);
    Writer_WriteU8(writer, instr->opcode);
    const size_t size_at = Writer_Tell(writer);
    Writer_WriteU8(writer, 0);
    switch (instr->opcode) {
    case MSG_OP_WAIT:
    case MSG_OP_SONG:
    case MSG_OP_CHOOSE:
        Writer_WriteI32(writer, instr->value);
        break;
    case MSG_OP_SKIPPABLE:
    case MSG_OP_TEXT_BOX:
        Writer_WriteU8(writer, (uint8_t)instr->value);
        break;
    case MSG_OP_SPEAKER:
        Writer_WriteI32(writer, instr->who);
        for (int32_t i = 0; i < MSG_PORTRAIT_COUNT; i++) {
            Writer_WriteI32(writer, instr->sprites[i]);
        }
        break;
    case MSG_OP_SPEAKER_SPRITE:
        Writer_WriteI32(writer, instr->who);
        Writer_WriteI32(writer, instr->sprites[0]);
        break;
    case MSG_OP_INTERRUPT:
        Writer_WriteI16(writer, instr->who);
        Writer_WriteU8(writer, (uint8_t)instr->index);
        break;
    case MSG_OP_LINE:
    case MSG_OP_NAMEPLATE:
    case MSG_OP_PORTRAIT_SCRIPT:
    case MSG_OP_PORTRAIT_SPRITE:
        Writer_WriteI16(writer, instr->who);
        Writer_WriteI16(writer, instr->index);
        break;
    default:
        break;
    }
    if (M_HasText(instr->opcode)) {
        M_WriteText(writer, limits, instr);
    }
    const size_t end = Writer_Tell(writer);
    Writer_Seek(writer, size_at);
    Writer_WriteU8(writer, (uint8_t)MIN(end - size_at - 1, UINT8_MAX));
    Writer_Seek(writer, end);
}

void Msg_Write(
    const MSG_FILE *const file, const MSG_LIMITS *const limits,
    WRITER *const writer)
{
    const size_t start = Writer_Tell(writer);
    Writer_WriteI32(writer, file->count);
    for (int32_t i = 0; i < file->count; i++) {
        Writer_WriteI32(writer, 0);
    }
    for (int32_t i = 0; i < file->count; i++) {
        const MSG_SCRIPT *const script = &file->scripts[i];
        const size_t offset = Writer_Tell(writer);
        for (int32_t j = 0; j < script->count; j++) {
            M_WriteInstr(writer, limits, &script->instrs[j]);
        }
        const size_t end = Writer_Tell(writer);
        Writer_Seek(writer, start + M_HEADER_SIZE + 4 * (size_t)i);
        Writer_WriteI32(writer, (int32_t)(offset - start));
        Writer_Seek(writer, end);
    }
}

void Msg_Free(MSG_FILE *const file)
{
    for (int32_t i = 0; i < file->count; i++) {
        for (int32_t j = 0; j < file->scripts[i].count; j++) {
            Mem_Free(file->scripts[i].instrs[j].text);
        }
        Mem_Free(file->scripts[i].instrs);
    }
    Mem_Free(file->scripts);
    memset(file, 0, sizeof(*file));
}
