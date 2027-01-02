#include "stg/translator/script.h"

#include "core/base/array.h"
#include "core/base/cp932.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/io/reader.h"
#include "core/io/writer.h"

#include <string.h>

// Starts a translator note in an edited line.
#define M_NOTE_MARK '\x14'

// Marks M_EDIT_STATE.noted before the first edited line, and after a line
// that hides the note.
#define M_NOTED_START (-2)
#define M_NOTED_NONE (-1)

typedef ARRAY(uint8_t) M_BYTES;
typedef ARRAY(MSG_INSTR) M_INSTR_ARRAY;
typedef ARRAY(const char *) M_LINES;

// Sets the cipher key of the first byte of a th09 dialogue text.
#define M_CIPHER_KEY 0x77

// Sets the first step of the key.
#define M_CIPHER_STEP 7

// Sets the step of the key's step.
#define M_CIPHER_STEP_STEP 0x10

// Sets the size of an instruction's header in a th09 dialogue file.
#define M_INSTR_HEADER_SIZE 4

// Sets the size of an entry of the script table of a th09 dialogue file.
#define M_TABLE_ENTRY_SIZE 8

// Holds the state of applying the edits of one script. A box is the lines
// from a line 0 to the next line 0, or the auto lines up to an auto end.
typedef struct {
    // Holds the edits.
    const TRANSLATION_FILE *file;

    // Holds the index of the script.
    int32_t script;

    // Holds the edited instructions.
    M_INSTR_ARRAY out;

    // Holds the time of the current instruction.
    int32_t time;

    // Counts the boxes of a time.
    int32_t box;

    // Holds the edited lines of the box; nullptr drops a line.
    M_LINES lines;

    // Tells whether the edits give the box lines.
    bool has_lines;

    // Counts the boxes with lines, to tell them apart.
    int32_t box_id;

    // Holds the number of the box's next line.
    int32_t line;

    // Holds the opcode of the last replaced line, or -1.
    int32_t last_opcode;

    // Holds the position in out of the last replaced line.
    int32_t last_line;

    // Holds the opcode of the last line instruction, or -1.
    int32_t last_seen;

    // Holds the box_id of the box whose replaced line had a translator
    // note, or M_NOTED_START or M_NOTED_NONE.
    int32_t noted;
} M_EDIT_STATE;

// Fills lines with the edits of kind, or DELETE, whose keys are the
// prefix_count numbers of prefix and a line number. Returns whether there is
// one.
static bool M_CollectLines(
    const TRANSLATION_FILE *const file, const TRANSLATION_EDIT_KIND kind,
    const int32_t *const prefix, const int32_t prefix_count,
    M_LINES *const lines)
{
    lines->count = 0;
    bool found = false;
    for (int32_t i = 0; file != nullptr && i < file->edits.count; i++) {
        const TRANSLATION_EDIT *const edit = &file->edits.items[i];
        const bool deletes = edit->kind == TRANSLATION_EDIT_DELETE
            && kind != TRANSLATION_EDIT_NAME;
        int32_t numbers[4];
        if ((edit->kind != kind && !deletes)
            || !Translation_ParseKey(edit->key, prefix_count + 1, numbers)
            || memcmp(numbers, prefix, (size_t)prefix_count * sizeof(int32_t))
                != 0) {
            continue;
        }
        const int32_t line = numbers[prefix_count];
        while (lines->count <= line) {
            Array_Append(lines, nullptr);
        }
        lines->items[line] = deletes ? nullptr : edit->replace.text;
        found = true;
    }
    return found;
}

// Returns line i of the box, or nullptr past its lines.
static const char *M_GetLine(const M_EDIT_STATE *const state, const int32_t i)
{
    return i < state->lines.count ? state->lines.items[i] : nullptr;
}

static void M_SetText(MSG_INSTR *const instr, const char *const text)
{
    Mem_Free(instr->text);
    instr->text = Str_Dup(text);
}

// Gives instr a replaced line of the box. The line hides the shown
// translator note when it has no note and it is the first replaced line of
// the script, or the first one of another box after a line with a note.
static void M_TakeLine(
    M_EDIT_STATE *const state, MSG_INSTR *const instr, const char *const text)
{
    M_SetText(instr, text);
    instr->removes_note = false;
    if (strchr(text, M_NOTE_MARK) != nullptr) {
        state->noted = state->box_id;
    } else if (state->noted != M_NOTED_NONE && state->noted != state->box_id) {
        instr->removes_note = true;
        state->noted = M_NOTED_NONE;
    }
}

// Returns whether text is a ruby line, which starts with '|' and sits
// over another line.
static bool M_IsRuby(const char *const text)
{
    return text != nullptr && text[0] == '|';
}

// Returns how many of the box's lines before line take a place in it.
// A ruby line takes none; a missing line keeps its place.
static int32_t M_CountPlaces(
    const M_EDIT_STATE *const state, const int32_t line)
{
    int32_t places = 0;
    for (int32_t i = 0; i < line; i++) {
        if (!M_IsRuby(M_GetLine(state, i))) {
            places++;
        }
    }
    return places;
}

// Adds the lines of the box that its instructions did not take, after the
// last replaced line, as copies of it.
static void M_EndBox(M_EDIT_STATE *const state, const int32_t line_count)
{
    if (state->last_opcode >= 0 && state->has_lines) {
        for (; state->line < state->lines.count; state->line++) {
            const char *const text = M_GetLine(state, state->line);
            if (text == nullptr) {
                continue;
            }
            if (!M_IsRuby(text)
                && M_CountPlaces(state, state->line) >= line_count) {
                LOG_WARNING(
                    "%s: dropped the dialogue line %d at time %d: a box has "
                    "%d lines",
                    state->file->path, state->line, state->time, line_count);
                continue;
            }
            MSG_INSTR instr = state->out.items[state->last_line];
            instr.index = (int16_t)state->line;
            instr.text = nullptr;
            M_TakeLine(state, &instr, text);
            state->last_line++;
            Array_Insert(&state->out, state->last_line, instr);
        }
    }
    state->line = 0;
    state->has_lines = false;
}

// Applies the edits to the line instruction instr, which is the last of
// out.
static void M_EditLine(
    M_EDIT_STATE *const state, MSG_INSTR *const instr,
    const TRANSLATOR_SCRIPT_MSG_FORMAT format)
{
    if (!state->has_lines) {
        state->box++;
        const int32_t prefix[] = { state->script, state->time, state->box };
        const TRANSLATION_EDIT_KIND kind = instr->opcode == format.nameplate
            ? TRANSLATION_EDIT_NAME
            : TRANSLATION_EDIT_REPLACE;
        state->has_lines =
            M_CollectLines(state->file, kind, prefix, 3, &state->lines);
        if (state->has_lines) {
            state->box_id++;
        }
    }
    if (!state->has_lines) {
        return;
    }
    const char *const text = M_GetLine(state, state->line);
    state->line++;
    if (text == nullptr) {
        Mem_Free(instr->text);
        state->out.count--;
        return;
    }
    M_TakeLine(state, instr, text);
    state->last_opcode = instr->opcode;
    state->last_line = state->out.count - 1;
}

// Returns whether the box counter starts again for a line 0 of opcode
// after a line of last_opcode: it keeps counting only between two lines of
// the same kind.
static bool M_RestartsBoxes(
    const int32_t last_opcode, const uint8_t opcode,
    const TRANSLATOR_SCRIPT_MSG_FORMAT format)
{
    return last_opcode == format.nameplate || opcode == format.nameplate;
}

// Returns whether predicate, a role of TRANSLATOR_SCRIPT_MSG_FORMAT that a
// format may leave nullptr, holds for opcode.
static bool M_IsAuto(bool (*const predicate)(uint8_t), const uint8_t opcode)
{
    return predicate != nullptr && predicate(opcode);
}

// Returns whether the edits of file name a unit of script.
static bool M_EditsScript(
    const TRANSLATION_FILE *const file, const int32_t script)
{
    for (int32_t i = 0; i < file->edits.count; i++) {
        int32_t numbers[4];
        if (Translation_ParseKey(file->edits.items[i].key, 4, numbers)
            && numbers[0] == script) {
            return true;
        }
    }
    return false;
}

// Edits the lines of script box by box. Boxes count from 0 at each new
// time, and again when a nameplate follows a line or a line a nameplate.
// A box ends at line 0 of the next one, or for auto lines at an auto end.
// A box with fewer edited lines than instructions loses the extra ones; one
// with more gets copies of its last line, up to format.line_count.
static void M_EditScript(
    MSG_SCRIPT *const script, M_EDIT_STATE *const state,
    const TRANSLATOR_SCRIPT_MSG_FORMAT format)
{
    for (int32_t i = 0; i < script->count; i++) {
        MSG_INSTR instr = script->instrs[i];
        if (format.is_final(instr.opcode)) {
            M_EndBox(state, format.line_count);
        }
        if (instr.time != state->time) {
            state->time = instr.time;
            state->box = -1;
        }
        // A deleted instruction leaves the boxes as they were.
        if (M_IsAuto(format.is_deleted, instr.opcode)) {
            Mem_Free(instr.text);
            continue;
        }
        const bool auto_line = M_IsAuto(format.is_auto_line, instr.opcode);
        const bool after_auto_line = state->last_seen >= 0
            && M_IsAuto(format.is_auto_line, (uint8_t)state->last_seen);
        // An auto end closes a box of auto lines, and an auto line after a
        // numbered line starts a box of its own.
        const bool auto_end = M_IsAuto(format.is_auto_end, instr.opcode);
        if ((auto_end && after_auto_line)
            || (auto_line && state->last_seen >= 0 && !after_auto_line)) {
            M_EndBox(state, format.line_count);
        }
        Array_Append(&state->out, instr);
        if (!auto_line && instr.opcode != format.line
            && instr.opcode != format.nameplate) {
            continue;
        }
        state->last_seen = instr.opcode;
        if (!auto_line) {
            if (instr.index == 0) {
                M_EndBox(state, format.line_count);
                if (state->last_opcode >= 0
                    && M_RestartsBoxes(
                        state->last_opcode, instr.opcode, format)) {
                    state->box = -1;
                }
            }
            state->line = instr.index;
        }
        MSG_INSTR *const last = &state->out.items[state->out.count - 1];
        M_EditLine(state, last, format);
    }
    Mem_Free(script->instrs);
    script->instrs = Mem_AllocArr((size_t)state->out.count, sizeof(MSG_INSTR));
    memcpy(
        script->instrs, state->out.items,
        (size_t)state->out.count * sizeof(MSG_INSTR));
    script->count = state->out.count;
}

void TranslatorScript_ApplyMsg(
    MSG_SCRIPT *const scripts, const int32_t count,
    const TRANSLATION_FILE *const file,
    const TRANSLATOR_SCRIPT_MSG_FORMAT format)
{
    for (int32_t i = 0; file != nullptr && i < count; i++) {
        if (!M_EditsScript(file, i)) {
            continue;
        }
        M_EDIT_STATE state = {
            .file = file,
            .script = i,
            .time = -1,
            .box = -1,
            .box_id = -1,
            .last_opcode = -1,
            .last_seen = -1,
            .noted = M_NOTED_START,
        };
        Array_Create(&state.out, &g_HeapAllocator);
        Array_Create(&state.lines, &g_HeapAllocator);
        M_EditScript(&scripts[i], &state, format);
        Array_Free(&state.lines);
        Array_Free(&state.out);
    }
}

// Returns the end of the line at start: the byte after its '\n', or the
// end of data.
static size_t M_LineEnd(
    const uint8_t *const data, const size_t size, const size_t start)
{
    const uint8_t *const line_break = memchr(data + start, '\n', size - start);
    return line_break != nullptr ? (size_t)(line_break - data) + 1 : size;
}

static void M_AppendLines(M_BYTES *const out, const M_LINES *const lines)
{
    for (int32_t i = 0; i < lines->count; i++) {
        const char *const line = lines->items[i];
        if (line == nullptr) {
            continue;
        }
        Array_AppendSlice(out, (const uint8_t *)line, (int32_t)strlen(line));
        Array_Append(out, '\r');
        Array_Append(out, '\n');
    }
}

uint8_t *TranslatorScript_ApplyEnd(
    const uint8_t *const data, const size_t size,
    const TRANSLATION_FILE *const file, size_t *const out_size)
{
    M_BYTES out;
    Array_Create(&out, &g_HeapAllocator);
    M_LINES lines;
    Array_Create(&lines, &g_HeapAllocator);
    int32_t line = 0;
    size_t at = 0;
    while (at < size) {
        if (data[at] == '@') {
            const size_t end = M_LineEnd(data, size, at);
            Array_AppendSlice(&out, &data[at], (int32_t)(end - at));
            at = end;
            line++;
            continue;
        }
        const bool edited =
            M_CollectLines(file, TRANSLATION_EDIT_REPLACE, &line, 1, &lines);
        if (edited) {
            M_AppendLines(&out, &lines);
        }
        while (at < size && data[at] != '@') {
            const size_t end = M_LineEnd(data, size, at);
            if (!edited) {
                Array_AppendSlice(&out, &data[at], (int32_t)(end - at));
            }
            at = end;
            line++;
        }
    }
    *out_size = (size_t)out.count;
    uint8_t *const result =
        Mem_Dup(out.count > 0 ? out.items : data, *out_size);
    Array_Free(&lines);
    Array_Free(&out);
    return result;
}

// Deciphers the size bytes of a text at data into *text, in UTF-8.
static RESULT M_ReadCipheredText(
    const uint8_t *const data, const size_t size, char **const text)
{
    char bytes[UINT8_MAX];
    uint8_t key = M_CIPHER_KEY;
    uint8_t step = M_CIPHER_STEP;
    for (size_t i = 0; i < size; i++) {
        bytes[i] = (char)(data[i] ^ key);
        if (bytes[i] == '\0') {
            return Cp932_DecodeText(bytes, i, text);
        }
        key = (uint8_t)(key + step);
        step = (uint8_t)(step + M_CIPHER_STEP_STEP);
    }
    return FAIL("dialogue text runs past its instruction");
}

// Reads the script at reader into script. An instruction's value holds
// its offset in the file, and an auto line's text its deciphered text.
static RESULT M_ReadCipheredScript(
    READER *const reader, const TRANSLATOR_SCRIPT_MSG_FORMAT *const format,
    MSG_SCRIPT *const script)
{
    M_INSTR_ARRAY instrs;
    Array_Create(&instrs, &g_HeapAllocator);
    RESULT result = OK;
    while (true) {
        MSG_INSTR instr = { .value = (int32_t)Reader_Tell(reader) };
        instr.time = Reader_ReadU16(reader);
        instr.opcode = Reader_ReadU8(reader);
        const uint8_t size = Reader_ReadU8(reader);
        uint8_t args[UINT8_MAX];
        Reader_ReadBytes(reader, args, size);
        result = Reader_Result(reader);
        if (IS_OK(result) && format->is_auto_line(instr.opcode)) {
            result = M_ReadCipheredText(args, size, &instr.text);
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

// Reads the size bytes of the dialogue file data into file.
static RESULT M_ReadCipheredMsg(
    const uint8_t *const data, const size_t size,
    const TRANSLATOR_SCRIPT_MSG_FORMAT *const format, MSG_FILE *const file)
{
    FAIL_IF(size > INT32_MAX, "dialogue exceeds its offset range");
    READER reader;
    Reader_OpenBuffer(&reader, data, size, nullptr);
    const int32_t count = Reader_ReadI32(&reader);
    MUST(Reader_Result(&reader));
    FAIL_IF(
        count < 0
            || (size_t)count > Reader_Remaining(&reader) / M_TABLE_ENTRY_SIZE,
        "Invalid dialogue script table");
    file->count = count;
    file->scripts = Mem_AllocArrZ((size_t)count, sizeof(MSG_SCRIPT));
    const size_t header_size = 4 + (size_t)count * M_TABLE_ENTRY_SIZE;
    for (int32_t i = 0; i < count; i++) {
        Reader_Seek(&reader, 4 + (size_t)i * M_TABLE_ENTRY_SIZE);
        const uint32_t offset = Reader_ReadU32(&reader);
        if (offset == 0) {
            continue;
        }
        FAIL_IF(
            offset < header_size || offset >= size,
            "dialogue script %d has an invalid offset", i);
        Reader_Seek(&reader, offset);
        MUST(
            M_ReadCipheredScript(&reader, format, &file->scripts[i]),
            "script %d", i);
    }
    return OK;
}

// Writes the auto line instr with its text ciphered.
static RESULT M_WriteCipheredText(
    const MSG_INSTR *const instr, WRITER *const writer)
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
    uint8_t key = M_CIPHER_KEY;
    uint8_t step = M_CIPHER_STEP;
    for (size_t i = 0; i <= length + prefix; i++) {
        uint8_t byte;
        if (prefix != 0 && i == 0) {
            byte = MSG_REMOVES_NOTE;
        } else {
            byte = (uint8_t)text[i - prefix];
        }
        Writer_WriteU8(writer, byte ^ key);
        key = (uint8_t)(key + step);
        step = (uint8_t)(step + M_CIPHER_STEP_STEP);
    }
    return Writer_Result(writer);
}

// Writes file, read from data, keeping the bytes of data's script table and
// of every instruction that the edits left as it was.
static RESULT M_WriteCipheredMsg(
    const uint8_t *const data, const MSG_FILE *const file,
    const TRANSLATOR_SCRIPT_MSG_FORMAT *const format, WRITER *const writer)
{
    Writer_WriteBytes(
        writer, data, 4 + (size_t)file->count * M_TABLE_ENTRY_SIZE);
    for (int32_t i = 0; i < file->count; i++) {
        const MSG_SCRIPT *const script = &file->scripts[i];
        if (script->count == 0) {
            continue;
        }
        const size_t offset = Writer_Tell(writer);
        FAIL_IF(offset > UINT32_MAX, "dialogue exceeds its offset range");
        for (int32_t j = 0; j < script->count; j++) {
            const MSG_INSTR *const instr = &script->instrs[j];
            const uint8_t *const source = data + instr->value;
            const size_t source_size = M_INSTR_HEADER_SIZE + source[3];
            if (format->is_auto_line(instr->opcode)) {
                char *original = nullptr;
                MUST(M_ReadCipheredText(
                    source + M_INSTR_HEADER_SIZE, source[3], &original));
                const bool unchanged =
                    !instr->removes_note && strcmp(original, instr->text) == 0;
                Mem_Free(original);
                if (!unchanged) {
                    MUST(M_WriteCipheredText(instr, writer));
                    continue;
                }
            }
            Writer_WriteBytes(writer, source, source_size);
        }
        const size_t end = Writer_Tell(writer);
        Writer_Seek(writer, 4 + (size_t)i * M_TABLE_ENTRY_SIZE);
        Writer_WriteU32(writer, (uint32_t)offset);
        Writer_Seek(writer, end);
    }
    return Writer_Result(writer);
}

RESULT TranslatorScript_ApplyCipheredMsg(
    const uint8_t *const data, const size_t size,
    const TRANSLATION_FILE *const file,
    const TRANSLATOR_SCRIPT_MSG_FORMAT format, uint8_t **const out,
    size_t *const out_size)
{
    *out = nullptr;
    *out_size = 0;
    MSG_FILE msg = {};
    RESULT result = M_ReadCipheredMsg(data, size, &format, &msg);
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, "dialogue");
    if (IS_OK(result)) {
        TranslatorScript_ApplyMsg(msg.scripts, msg.count, file, format);
        result = M_WriteCipheredMsg(data, &msg, &format, &writer);
    }
    if (IS_OK(result)) {
        *out = Writer_TakeBuffer(&writer, out_size);
    }
    Result_Ignore(Writer_Close(&writer));
    Msg_Free(&msg);
    return result;
}
