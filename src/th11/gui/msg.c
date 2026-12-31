#include "th11/gui/msg.h"

#include "th11/assets/translator/apply.h"
#include "th11/session.h"

#include "core/base/cp932.h"
#include "core/base/memory.h"
#include "core/host.h"
#include "core/io/reader.h"
#include "core/vfs.h"

#include <limits.h>
#include <string.h>

#define M_HEADER_SIZE 4
#define M_ENTRY_SIZE 8
#define M_NOTE_MARK '\x14' // starts a translator note, which is not drawn
#define M_REMOVES_NOTE '\x15' // starts a line that hides the shown note

static size_t M_GetArgsSize(const GUI_MSG_OP opcode)
{
    switch (opcode) {
    case GUI_MSG_OP_WAIT:
    case GUI_MSG_OP_PLAYER_FACE:
    case GUI_MSG_OP_BOSS_FACE:
    case GUI_MSG_OP_TEXT_OFFSET:
        return 4;
    case GUI_MSG_OP_SKIPPABLE:
    case GUI_MSG_OP_FIRST_LINE:
    case GUI_MSG_OP_SECOND_LINE:
    case GUI_MSG_OP_TEXT:
        return 1;
    default:
        return 0;
    }
}

static RESULT M_ReadText(
    const uint8_t *const args, const size_t size, char **const out)
{
    char text[UINT8_MAX];
    uint8_t key = 0x77;
    uint8_t step = 7;
    for (size_t i = 0; i < size; i++) {
        const uint8_t byte = args[i] ^ key;
        key = (uint8_t)(key + step);
        step = (uint8_t)(step + 0x10);
        text[i] = (char)byte;
        if (byte == 0) {
            MUST(Cp932_DecodeText(text, i, out));
            return OK;
        }
    }
    return FAIL("dialogue text runs past its instruction");
}

static RESULT M_ReadInstr(READER *const reader, GUI_MSG_INSTR *const out)
{
    out->time = Reader_ReadU16(reader);
    out->opcode = (GUI_MSG_OP)Reader_ReadU8(reader);
    const size_t size = Reader_ReadU8(reader);
    FAIL_IF(
        Reader_Failed(reader) || size > Reader_Remaining(reader),
        "dialogue instruction runs past the file");
    FAIL_IF(size < M_GetArgsSize(out->opcode), "dialogue argument is cut off");
    uint8_t args[UINT8_MAX] = {};
    Reader_ReadBytes(reader, args, size);
    switch (out->opcode) {
    case GUI_MSG_OP_WAIT:
    case GUI_MSG_OP_PLAYER_FACE:
    case GUI_MSG_OP_BOSS_FACE:
    case GUI_MSG_OP_TEXT_OFFSET:
        out->value =
            (int32_t)((uint32_t)args[0] | (uint32_t)args[1] << 8
                      | (uint32_t)args[2] << 16 | (uint32_t)args[3] << 24);
        break;
    case GUI_MSG_OP_SKIPPABLE:
        out->value = (int8_t)args[0];
        break;
    case GUI_MSG_OP_FIRST_LINE:
    case GUI_MSG_OP_SECOND_LINE:
    case GUI_MSG_OP_TEXT:
        MUST(M_ReadText(args, size, &out->text));
        if (out->text != nullptr) {
            GuiMsg_CutNoteMarks(out->text);
        }
        break;
    default:
        break;
    }
    return Reader_Result(reader);
}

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
        FAIL_IF(count == INT32_MAX, "too many dialogue instructions");
        count++;
    } while (instr.opcode != GUI_MSG_OP_END);
    script->instrs = Mem_AllocArrZ((size_t)count, sizeof(*script->instrs));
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
        "invalid dialogue script table");
    const size_t header_size = M_HEADER_SIZE + (size_t)count * M_ENTRY_SIZE;
    out->scripts = Mem_AllocArrZ((size_t)count, sizeof(*out->scripts));
    out->count = count;
    for (int32_t i = 0; i < count; i++) {
        Reader_Seek(reader, M_HEADER_SIZE + (size_t)i * M_ENTRY_SIZE);
        const uint32_t offset = Reader_ReadU32(reader);
        out->scripts[i].flags = Reader_ReadU32(reader);
        FAIL_IF(
            (size_t)offset < header_size
                || (size_t)offset >= Reader_Size(reader),
            "dialogue script %d starts outside the instruction area", i);
        MUST(M_ReadScript(reader, offset, &out->scripts[i]), "script %d", i);
    }
    return OK;
}

RESULT GuiMsg_Load(
    const int32_t stage, const int32_t character, const int32_t partner,
    GUI_MSG_FILE *const out)
{
    memset(out, 0, sizeof(*out));
    const SESSION_STAGE_ROUTE *const route = Session_GetStageRoute(stage);
    FAIL_IF(
        route == nullptr || character < 0 || character >= CHARACTER_COUNT
            || partner < 0 || partner >= PARTNER_COUNT,
        "invalid dialogue route");
    const char *const path = route->msg_paths[character][partner];
    FAIL_IF(path == nullptr, "dialogue route has no file");
    READER file;
    MUST(Vfs_Open(Host_GetFiles(), path, VFS_IN_MEMORY, &file), "%s", path);
    const size_t size = Reader_Remaining(&file);
    size_t edited_size = 0;
    uint8_t *const edited = Translator_EditMsg(
        path, Reader_Borrow(&file, size), size, &edited_size);
    Reader_Close(&file);
    READER reader;
    Reader_OpenBuffer(&reader, edited, edited_size, nullptr);
    const RESULT result = M_Read(&reader, out);
    Reader_Close(&reader);
    Mem_Free(edited);
    if (!IS_OK(result)) {
        GuiMsg_Free(out);
    }
    MUST(result, "%s", path);
    return OK;
}

void GuiMsg_Free(GUI_MSG_FILE *const file)
{
    for (int32_t i = 0; i < file->count; i++) {
        GUI_MSG_SCRIPT *const script = &file->scripts[i];
        for (int32_t j = 0; j < script->count; j++) {
            Mem_Free(script->instrs[j].text);
        }
        Mem_Free(script->instrs);
    }
    Mem_Free(file->scripts);
    memset(file, 0, sizeof(*file));
}

void GuiMsg_CutNoteMarks(char *const text)
{
    char *const note = strchr(text, M_NOTE_MARK);
    if (note != nullptr) {
        *note = '\0';
    }
    if (text[0] == M_REMOVES_NOTE) {
        memmove(text, text + 1, strlen(text));
    }
}
