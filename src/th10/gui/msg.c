#include "th10/gui/msg.h"

#include "th10/session.h"

#include "core/base/array.h"
#include "core/base/cp932.h"
#include "core/base/memory.h"
#include "core/host.h"
#include "core/io/reader.h"
#include "core/vfs.h"

#include <string.h>

#define M_HEADER_SIZE 4
#define M_ENTRY_SIZE 8 // the offset and flags of a script
#define M_TEXT_KEY 0x77
#define M_TEXT_KEY_STEP 7
#define M_TEXT_KEY_STEP_STEP 0x10
#define M_NOTE_MARK '\x14' // starts a translator note, which is not drawn
#define M_REMOVES_NOTE '\x15' // starts a line that hides the shown note

typedef ARRAY(uint8_t) M_BYTES;

// Returns the bytes of arguments that opcode reads.
static size_t M_GetArgsSize(const GUI_MSG_OP opcode)
{
    switch (opcode) {
    case GUI_MSG_OP_SKIPPABLE:
    case GUI_MSG_OP_WAIT:
    case GUI_MSG_OP_PLAYER_FACE:
    case GUI_MSG_OP_BOSS_FACE:
        return 4;
    case GUI_MSG_OP_FIRST_LINE:
    case GUI_MSG_OP_SECOND_LINE:
    case GUI_MSG_OP_TEXT:
        return 1;
    default:
        return 0;
    }
}

// Cuts the translator note marks out of text: a leading M_REMOVES_NOTE,
// and the note from M_NOTE_MARK on.
static void M_CutNoteMarks(char *const text)
{
    char *const note = strchr(text, M_NOTE_MARK);
    if (note != nullptr) {
        *note = '\0';
    }
    if (text[0] == M_REMOVES_NOTE) {
        memmove(text, text + 1, strlen(text));
    }
}

// Decodes the text of args up to its NUL: each byte is stored xor a key
// that starts at 0x77 and grows by a step, which starts at 7 and grows by
// 0x10 a byte.
static RESULT M_ReadText(
    const uint8_t *const args, const size_t size, GUI_MSG_INSTR *const instr)
{
    M_BYTES text;
    Array_Create(&text, &g_HeapAllocator);
    uint8_t key = M_TEXT_KEY;
    uint8_t step = M_TEXT_KEY_STEP;
    bool ended = false;
    for (size_t i = 0; i < size && !ended; i++) {
        const uint8_t byte = args[i] ^ key;
        key = (uint8_t)(key + step);
        step = (uint8_t)(step + M_TEXT_KEY_STEP_STEP);
        ended = byte == '\0';
        Array_Append(&text, byte);
    }
    RESULT result = OK;
    if (ended) {
        const size_t length = (size_t)text.count - 1;
        result =
            Cp932_DecodeText((const char *)text.items, length, &instr->text);
    }
    if (IS_OK(result) && instr->text != nullptr) {
        M_CutNoteMarks(instr->text);
    }
    Array_Free(&text);
    FAIL_IF(!ended, "the text runs past its instruction");
    return result;
}

// Reads the instruction at the position into instr, and moves to the next
// one. On failure, instr->text may hold a text to release.
static RESULT M_ReadInstr(READER *const reader, GUI_MSG_INSTR *const instr)
{
    const size_t start = Reader_Tell(reader);
    instr->time = Reader_ReadU16(reader);
    const uint8_t opcode = Reader_ReadU8(reader);
    const size_t size = Reader_ReadU8(reader);
    FAIL_IF(
        Reader_Failed(reader) || size > Reader_Remaining(reader),
        "the instruction at 0x%zx runs past the file", start);
    FAIL_IF(
        opcode >= GUI_MSG_OP_COUNT, "the instruction at 0x%zx has opcode %d",
        start, opcode);
    instr->opcode = (GUI_MSG_OP)opcode;
    FAIL_IF(
        size < M_GetArgsSize(instr->opcode),
        "the instruction at 0x%zx has %zu bytes of arguments", start, size);
    uint8_t args[UINT8_MAX] = {};
    Reader_ReadBytes(reader, args, size);
    switch (instr->opcode) {
    case GUI_MSG_OP_SKIPPABLE:
    case GUI_MSG_OP_WAIT:
    case GUI_MSG_OP_PLAYER_FACE:
    case GUI_MSG_OP_BOSS_FACE:
        memcpy(&instr->value, args, sizeof(instr->value));
        return OK;
    case GUI_MSG_OP_FIRST_LINE:
    case GUI_MSG_OP_SECOND_LINE:
    case GUI_MSG_OP_TEXT:
        MUST(M_ReadText(args, size, instr), "the text at 0x%zx", start);
        return OK;
    default:
        return OK;
    }
}

// Reads the script at offset up to its GUI_MSG_OP_END.
static RESULT M_ReadScript(
    READER *const reader, const size_t offset, GUI_MSG_SCRIPT *const script)
{
    Reader_Seek(reader, offset);
    int32_t count = 0;
    GUI_MSG_INSTR instr;
    do {
        memset(&instr, 0, sizeof(instr));
        const RESULT result = M_ReadInstr(reader, &instr);
        Mem_Free(instr.text);
        MUST(result, "instruction %d", count);
        count++;
    } while (instr.opcode != GUI_MSG_OP_END);

    script->instrs = Mem_AllocArrZ((size_t)count, sizeof(GUI_MSG_INSTR));
    script->count = count;
    Reader_Seek(reader, offset);
    for (int32_t i = 0; i < count; i++) {
        MUST(M_ReadInstr(reader, &script->instrs[i]));
    }
    return OK;
}

static RESULT M_Read(READER *const reader, GUI_MSG_FILE *const out)
{
    const int32_t count = Reader_ReadI32(reader);
    FAIL_IF(
        Reader_Failed(reader) || count < 0
            || (size_t)count > Reader_Remaining(reader) / M_ENTRY_SIZE,
        "bad header");
    out->scripts = Mem_AllocArrZ((size_t)count, sizeof(GUI_MSG_SCRIPT));
    out->count = count;
    for (int32_t i = 0; i < count; i++) {
        Reader_Seek(reader, M_HEADER_SIZE + M_ENTRY_SIZE * (size_t)i);
        const int32_t offset = Reader_ReadI32(reader);
        FAIL_IF(offset < 0, "script %d starts at %d", i, offset);
        MUST(
            M_ReadScript(reader, (size_t)offset, &out->scripts[i]), "script %d",
            i);
    }
    return OK;
}

void GuiMsg_Free(GUI_MSG_FILE *const file)
{
    for (int32_t i = 0; i < file->count; i++) {
        const GUI_MSG_SCRIPT *const script = &file->scripts[i];
        for (int32_t j = 0; j < script->count; j++) {
            Mem_Free(script->instrs[j].text);
        }
        Mem_Free(script->instrs);
    }
    Mem_Free(file->scripts);
    memset(file, 0, sizeof(*file));
}

RESULT GuiMsg_Load(
    const int32_t stage, const int32_t character, GUI_MSG_FILE *const out)
{
    memset(out, 0, sizeof(*out));
    const char *const path = Session_GetStageRoute(stage)->msg_paths[character];
    READER reader;
    MUST(Vfs_Open(Host_GetFiles(), path, VFS_IN_MEMORY, &reader), "%s", path);
    const RESULT result = M_Read(&reader, out);
    Reader_Close(&reader);
    if (!IS_OK(result)) {
        GuiMsg_Free(out);
    }
    MUST(result, "%s", path);
    return OK;
}
