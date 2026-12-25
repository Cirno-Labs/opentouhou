#include "th04/assets/translator/script.h"

#include <stdio.h>
#include <string.h>

typedef struct {
    const TRANSLATOR_SCRIPT_KIND *kind;
    const TRANSLATOR_SCRIPT *script;
    ARRAY_IMPL *out;
} M_EDIT;

// Returns the size of the UTF-8 code point that starts at text.
static size_t M_CodePointSize(const char *const text)
{
    const uint8_t lead = (uint8_t)text[0];
    size_t size = 1;
    if (lead >= 0xf0) {
        size = 4;
    } else if (lead >= 0xe0) {
        size = 3;
    } else if (lead >= 0xc0) {
        size = 2;
    }
    for (size_t i = 1; i < size; i++) {
        if (text[i] == '\0') {
            return i;
        }
    }
    return size;
}

static void *M_AddCommand(const M_EDIT *const edit)
{
    const size_t size = edit->kind->command_size;
    void *const command = Array_AddOneImpl(edit->out, size);
    memset(command, 0, size);
    return command;
}

static RESULT M_AddText(const M_EDIT *const edit, const char *const text)
{
    for (const char *c = text; *c != '\0';) {
        const size_t size = M_CodePointSize(c);
        char code_point[5] = {};
        memcpy(code_point, c, size);
        void *const command = M_AddCommand(edit);
        MUST(edit->kind->make_glyph(edit->script, code_point, command));
        c += size;
    }
    return OK;
}

static void M_AddBox(const M_EDIT *const edit, const void *const position)
{
    const size_t size = edit->kind->command_size;
    for (int32_t i = 0; i < TRANSLATOR_BOX_COMMANDS; i++) {
        M_AddCommand(edit);
    }
    const int32_t first = edit->out->count - TRANSLATOR_BOX_COMMANDS;
    void *const commands = Array_GetImpl(edit->out, size, first);
    const int32_t count = edit->kind->make_box(position, commands);
    for (int32_t i = count; i < TRANSLATOR_BOX_COMMANDS; i++) {
        Array_PopImpl(edit->out, size);
    }
}

static void M_AddGameCommand(
    const M_EDIT *const edit, const TRANSLATION_COMMAND *const block)
{
    const TRANSLATOR_SCRIPT_KIND *const kind = edit->kind;
    void *const command = M_AddCommand(edit);
    if (!kind->make_command(block, command)) {
        Array_PopImpl(edit->out, kind->command_size);
    }
}

// Adds the commands of block, as the edit's script writes them.
static RESULT M_AddBlock(
    const M_EDIT *const edit, const void *const position,
    const TRANSLATION_COMMANDS *const block)
{
    for (int32_t i = 0; i < block->count; i++) {
        const TRANSLATION_COMMAND *const command = &block->items[i];
        switch (command->kind) {
        case TRANSLATION_COMMAND_TEXT:
            MUST(M_AddText(edit, command->text));
            break;
        case TRANSLATION_COMMAND_BOX:
            M_AddBox(edit, position);
            break;
        case TRANSLATION_COMMAND_COLOR:
        case TRANSLATION_COMMAND_GAIJI:
        case TRANSLATION_COMMAND_DELAY:
        case TRANSLATION_COMMAND_KEY:
            M_AddGameCommand(edit, command);
            break;
        }
    }
    return OK;
}

// Adds the blocks of the inserts of kind at key, in the order they were
// read.
static RESULT M_AddInserts(
    const M_EDIT *const edit, const void *const position, const char *const key,
    const TRANSLATION_EDIT_KIND kind)
{
    const TRANSLATION_FILE *const file = edit->script->file;
    int32_t cursor = -1;
    const TRANSLATION_EDIT *insert =
        TranslationFile_NextInsert(file, key, kind, &cursor);
    while (insert != nullptr) {
        MUST(M_AddBlock(edit, position, &insert->commands));
        insert = TranslationFile_NextInsert(file, key, kind, &cursor);
    }
    return OK;
}

// Tells whether the edit line of a span drops command: it drops glyphs, and
// also color, delay and key commands when the line has a block.
static bool M_Drops(
    const TRANSLATOR_SCRIPT_KIND *const kind,
    const TRANSLATION_EDIT *const line, const void *const command)
{
    if (kind->is_glyph(command)) {
        return true;
    }
    const bool block = line->kind == TRANSLATION_EDIT_REPLACE
        && line->replace.commands.count > 0;
    return block && kind->is_block_command(command);
}

static bool M_HasKey(const void *const structure, const char *const key)
{
    const TRANSLATOR_KEYS *const keys = structure;
    for (int32_t i = 0; i < keys->count; i++) {
        if (strcmp(keys->items[i].text, key) == 0) {
            return true;
        }
    }
    return false;
}

// Appends the items of from to out, growing out by exactly their count so
// that an arena keeps no spare room, and frees from.
static void M_MoveInto(
    ARRAY_IMPL *const out, ARRAY_IMPL *const from, const size_t item_size)
{
    Array_EnsureCapacityImpl(out, item_size, out->count + from->count);
    Array_AppendSliceImpl(out, item_size, from->items, from->count);
    Array_FreeImpl(from, item_size);
}

void TranslatorScript_Begin(
    TRANSLATOR_SCRIPT *const script, const TRANSLATION_FILE *const file,
    const TEXT_FONT *const font, const ALLOCATOR *const allocator)
{
    *script = (TRANSLATOR_SCRIPT) {
        .file = file,
        .font = font,
        .allocator = allocator,
    };
    Array_Create(&script->keys, &g_HeapAllocator);
}

RESULT TranslatorScript_Edit(
    const TRANSLATOR_SCRIPT_KIND *const kind, TRANSLATOR_SCRIPT *const script,
    void *const position, const void *const commands, const int32_t count,
    ARRAY_IMPL *const out)
{
    ARRAY_IMPL edited;
    Array_CreateImpl(&edited, &g_HeapAllocator);
    const M_EDIT edit = { .kind = kind, .script = script, .out = &edited };
    const TRANSLATION_EDIT_KIND before = TRANSLATION_EDIT_INSERT_BEFORE;
    const TRANSLATION_EDIT_KIND after = TRANSLATION_EDIT_INSERT_AFTER;
    TRANSLATOR_KEYS *const keys = &script->keys;
    const TRANSLATION_EDIT *line = nullptr;
    RESULT result = OK;
    for (int32_t i = 0; IS_OK(result) && i < count; i++) {
        const uint8_t *const command =
            (const uint8_t *)commands + (size_t)i * kind->command_size;
        TRANSLATOR_KEY next = {};
        const TRANSLATOR_STEP step =
            kind->step(position, command, next.text, sizeof(next.text));
        if (step == TRANSLATOR_STEP_BEGIN) {
            Array_Append(keys, next);
            result = M_AddInserts(&edit, position, next.text, before);
            line = TranslationFile_FindEdit(script->file, next.text);
            const bool replaced =
                line != nullptr && line->kind == TRANSLATION_EDIT_REPLACE;
            if (IS_OK(result) && replaced) {
                result = M_AddText(&edit, line->replace.text);
                if (IS_OK(result)) {
                    result =
                        M_AddBlock(&edit, position, &line->replace.commands);
                }
            }
        } else if (step == TRANSLATOR_STEP_END) {
            const char *const key = keys->items[keys->count - 1].text;
            result = M_AddInserts(&edit, position, key, after);
            line = nullptr;
        }
        if (line == nullptr || !M_Drops(kind, line, command)) {
            Array_AppendSliceImpl(&edited, kind->command_size, command, 1);
        }
    }
    M_MoveInto(out, &edited, kind->command_size);
    return result;
}

void TranslatorScript_End(TRANSLATOR_SCRIPT *const script)
{
    TranslationFile_WarnUnknown(script->file, &script->keys, M_HasKey);
    Array_Free(&script->keys);
}
