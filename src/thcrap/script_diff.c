#include "thcrap/script_diff.h"

#include "core/base/array.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/json.h"

#include <stdio.h>
#include <string.h>

// Starts a translator note in a jdiff line.
#define M_NOTE_MARK '\x14'

typedef ARRAY(uint8_t) M_BYTES;
typedef ARRAY(MSG_INSTR) M_INSTR_ARRAY;

// Holds the state of applying the jdiff of one script, as thcrap's MSG
// patcher keeps it. A box is the lines from a line 0 to the next line 0,
// or the auto lines up to an auto end.
typedef struct {
    const JSON_VALUE *entry;
    M_INSTR_ARRAY out;
    int32_t time;
    int32_t box; // counts the line instructions of a time without a diff
    const JSON_VALUE *lines; // the lines of the box, or nullptr
    int32_t line;
    int32_t last_opcode; // the opcode of the last replaced line, or -1
    int32_t last_line; // the position in out of the last replaced line
    int32_t last_seen; // the opcode of the last line instruction, or -1
    // Holds the lines of the box whose replaced line had a translator note.
    // Holds entry until the first replaced line, and nullptr after a line
    // that hides the note.
    const JSON_VALUE *noted;
} M_PATCH_STATE;

// Returns the end of the line at start: the byte after its '\n', or the
// end of data.
static size_t M_LineEnd(
    const uint8_t *const data, const size_t size, const size_t start)
{
    const uint8_t *const line_break = memchr(data + start, '\n', size - start);
    return line_break != nullptr ? (size_t)(line_break - data) + 1 : size;
}

static void M_AppendLines(M_BYTES *const out, const JSON_VALUE *const lines)
{
    for (int32_t i = 0; i < lines->array.count; i++) {
        const char *const line = Json_GetString(Json_At(lines, i), nullptr);
        if (line == nullptr) {
            continue;
        }
        Array_AppendSlice(out, (const uint8_t *)line, (int32_t)strlen(line));
        Array_Append(out, '\r');
        Array_Append(out, '\n');
    }
}

static void M_SetText(MSG_INSTR *const instr, const char *const text)
{
    Mem_Free(instr->text);
    instr->text = Str_Dup(text);
}

// Gives instr a replaced line of the box. As thcrap's MSG patcher marks
// the lines, the line hides the shown translator note when it has no note
// and it is the first replaced line of the script, or the first one of
// another box after a line with a note.
static void M_TakeLine(
    M_PATCH_STATE *const state, MSG_INSTR *const instr, const char *const text)
{
    M_SetText(instr, text);
    instr->removes_note = false;
    if (strchr(text, M_NOTE_MARK) != nullptr) {
        state->noted = state->lines;
    } else if (state->noted != nullptr && state->noted != state->lines) {
        instr->removes_note = true;
        state->noted = nullptr;
    }
}

// Adds the lines of the box that its instructions did not take, after the
// last replaced line, as copies of it.
static void M_EndBox(M_PATCH_STATE *const state, const int32_t line_count)
{
    if (state->last_opcode >= 0 && state->lines != nullptr) {
        const int32_t count = state->lines->array.count;
        for (; state->line < count; state->line++) {
            const char *const text =
                Json_GetString(Json_At(state->lines, state->line), nullptr);
            if (text == nullptr) {
                continue;
            }
            if (state->line >= line_count) {
                LOG_WARNING(
                    "Dropped the dialogue line %d at time %d: a box has %d "
                    "lines",
                    state->line, state->time, line_count);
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
    state->lines = nullptr;
}

// Applies the diff to the line instruction instr, which is the last of
// out.
static void M_PatchLine(
    M_PATCH_STATE *const state, MSG_INSTR *const instr,
    const THCRAP_MSG_FORMAT format)
{
    if (state->lines == nullptr) {
        state->box++;
        char key[48];
        if (instr->opcode == format.nameplate) {
            snprintf(key, sizeof(key), "%d_h1_%d", state->time, state->box);
        } else {
            snprintf(key, sizeof(key), "%d_%d", state->time, state->box);
        }
        const JSON_VALUE *lines = Json_Get(state->entry, key);
        if (lines != nullptr && lines->type == JSON_OBJECT) {
            lines = Json_Get(lines, "lines");
        }
        if (lines != nullptr && lines->type == JSON_ARRAY) {
            state->lines = lines;
        }
    }
    if (state->lines == nullptr) {
        return;
    }
    const char *const text =
        Json_GetString(Json_At(state->lines, state->line), nullptr);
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
// after a line of last_opcode. thcrap keeps counting only between two
// lines of the same kind.
static bool M_RestartsBoxes(
    const int32_t last_opcode, const uint8_t opcode,
    const THCRAP_MSG_FORMAT format)
{
    return last_opcode == format.nameplate || opcode == format.nameplate;
}

// Returns whether predicate, a role of THCRAP_MSG_FORMAT that a format may
// leave nullptr, holds for opcode.
static bool M_IsAuto(bool (*const predicate)(uint8_t), const uint8_t opcode)
{
    return predicate != nullptr && predicate(opcode);
}

// Applies the jdiff entry of a script: each box of a time code takes its
// lines from "<time>_<box>", or from "<time>_h1_<box>" for nameplates.
static void M_PatchScript(
    MSG_SCRIPT *const script, const JSON_VALUE *const entry,
    const THCRAP_MSG_FORMAT format)
{
    M_PATCH_STATE state = {
        .entry = entry,
        .time = -1,
        .box = -1,
        .last_opcode = -1,
        .last_seen = -1,
        .noted = entry,
    };
    Array_Create(&state.out, &g_HeapAllocator);
    for (int32_t i = 0; i < script->count; i++) {
        MSG_INSTR instr = script->instrs[i];
        if (format.is_final(instr.opcode)) {
            M_EndBox(&state, format.line_count);
        }
        if (instr.time != state.time) {
            state.time = instr.time;
            state.box = -1;
        }
        const bool auto_line = M_IsAuto(format.is_auto_line, instr.opcode);
        const bool after_auto_line = state.last_seen >= 0
            && M_IsAuto(format.is_auto_line, (uint8_t)state.last_seen);
        // An auto end closes a box of auto lines, and an auto line after a
        // numbered line starts a box of its own.
        const bool auto_end = M_IsAuto(format.is_auto_end, instr.opcode);
        if ((auto_end && after_auto_line)
            || (auto_line && state.last_seen >= 0 && !after_auto_line)) {
            M_EndBox(&state, format.line_count);
        }
        Array_Append(&state.out, instr);
        if (!auto_line && instr.opcode != format.line
            && instr.opcode != format.nameplate) {
            continue;
        }
        state.last_seen = instr.opcode;
        if (!auto_line) {
            if (instr.index == 0) {
                M_EndBox(&state, format.line_count);
                if (state.last_opcode >= 0
                    && M_RestartsBoxes(
                        state.last_opcode, instr.opcode, format)) {
                    state.box = -1;
                }
            }
            state.line = instr.index;
        }
        MSG_INSTR *const last = &state.out.items[state.out.count - 1];
        M_PatchLine(&state, last, format);
    }
    Mem_Free(script->instrs);
    script->instrs = Mem_AllocArr((size_t)state.out.count, sizeof(MSG_INSTR));
    memcpy(
        script->instrs, state.out.items,
        (size_t)state.out.count * sizeof(MSG_INSTR));
    script->count = state.out.count;
    Array_Free(&state.out);
}

uint8_t *ThcrapScriptDiff_ApplyEnd(
    const uint8_t *const data, const size_t size, const JSON_VALUE *const diff,
    size_t *const out_size)
{
    M_BYTES out;
    Array_Create(&out, &g_HeapAllocator);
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
        char key[16];
        snprintf(key, sizeof(key), "%d", line);
        const JSON_VALUE *const lines = Json_Get(Json_Get(diff, key), "lines");
        if (lines != nullptr && lines->type == JSON_ARRAY) {
            M_AppendLines(&out, lines);
        }
        while (at < size && data[at] != '@') {
            const size_t end = M_LineEnd(data, size, at);
            if (lines == nullptr || lines->type != JSON_ARRAY) {
                Array_AppendSlice(&out, &data[at], (int32_t)(end - at));
            }
            at = end;
            line++;
        }
    }
    *out_size = (size_t)out.count;
    uint8_t *const result =
        Mem_Dup(out.count > 0 ? out.items : data, *out_size);
    Array_Free(&out);
    return result;
}

void ThcrapScriptDiff_ApplyMsg(
    MSG_SCRIPT *const scripts, const int32_t count,
    const JSON_VALUE *const diff, const THCRAP_MSG_FORMAT format)
{
    for (int32_t i = 0; diff != nullptr && i < count; i++) {
        char key[16];
        snprintf(key, sizeof(key), "%d", i);
        const JSON_VALUE *const entry = Json_Get(diff, key);
        if (entry != nullptr && entry->type == JSON_OBJECT) {
            M_PatchScript(&scripts[i], entry, format);
        }
    }
}
