#include "th04/assets/translator/dialogue.h"

#include "th04/assets/translator/script.h"

#include "core/base/utils.h"

#include <stdio.h>
#include <string.h>

// Where the edit is in a dialogue script: which box is open and which
// line of it. A span's key is "<box>.<line>".
typedef struct {
    int32_t box; // the box so far, from 0, or -1 before the first
    int32_t line; // the line within the box
    int16_t side; // the box's side, its first parameter
    bool open; // a span has begun and not ended
} M_POSITION;

static bool M_IsGlyph(const void *const command)
{
    const DIALOGUE_COMMAND_KIND kind =
        ((const DIALOGUE_COMMAND *)command)->kind;
    return kind == DIALOGUE_TEXT || kind == DIALOGUE_GAIJI;
}

static bool M_IsBlockCommand(const void *const command)
{
    const DIALOGUE_COMMAND_KIND kind =
        ((const DIALOGUE_COMMAND *)command)->kind;
    return kind == DIALOGUE_GAIJI || kind == DIALOGUE_KEY;
}

static TRANSLATOR_STEP M_Step(
    void *const opaque, const void *const command, char *const key,
    const size_t key_size)
{
    M_POSITION *const position = opaque;
    const DIALOGUE_COMMAND *const dialogue = command;
    const DIALOGUE_COMMAND_KIND kind = dialogue->kind;
    if (kind == DIALOGUE_BOX) {
        position->box++;
        position->line = 0;
        position->side = dialogue->parameters[0].value;
    } else if (kind == DIALOGUE_LINE) {
        position->line++;
    }
    if (!position->open && M_IsGlyph(command)) {
        position->open = true;
        snprintf(key, key_size, "%d.%d", position->box, position->line);
        return TRANSLATOR_STEP_BEGIN;
    }
    const bool ends = kind == DIALOGUE_LINE || kind == DIALOGUE_STOP
        || kind == DIALOGUE_STOP_WAIT;
    if (position->open && ends) {
        position->open = false;
        return TRANSLATOR_STEP_END;
    }
    return TRANSLATOR_STEP_NONE;
}

static RESULT M_MakeGlyph(
    const TRANSLATOR_SCRIPT *const script, const char *const code_point,
    void *const command)
{
    DIALOGUE_COMMAND *const dialogue = command;
    dialogue->poll = true;
    if (strcmp(code_point, "\n") == 0) {
        dialogue->kind = DIALOGUE_LINE;
        return OK;
    }
    dialogue->kind = DIALOGUE_TEXT;
    return FontAssets_LoadText(
        script->font, code_point, script->allocator, &dialogue->text);
}

// Fills a wait for a key, then a new box on the side of the current one.
static int32_t M_MakeBox(const void *const opaque, void *const commands)
{
    const M_POSITION *const position = opaque;
    DIALOGUE_COMMAND *const box = commands;
    box[0].kind = DIALOGUE_STOP_WAIT;
    box[0].poll = true;
    box[1].kind = DIALOGUE_BOX;
    box[1].parameters[0].value = position->side;
    return 2;
}

static bool M_MakeCommand(
    const TRANSLATION_COMMAND *const block, void *const command)
{
    DIALOGUE_COMMAND *const dialogue = command;
    switch (block->kind) {
    case TRANSLATION_COMMAND_GAIJI:
        if (block->number < 0 || block->number > 255) {
            TranslationCommand_Warn(block, "a number outside 0 to 255");
            return false;
        }
        dialogue->kind = DIALOGUE_GAIJI;
        break;
    case TRANSLATION_COMMAND_KEY:
        if (!block->has_number) {
            TranslationCommand_Warn(block, "key needs a number in this file");
            return false;
        }
        dialogue->kind = DIALOGUE_KEY;
        break;
    default:
        TranslationCommand_Warn(
            block, "a command that this file does not take");
        return false;
    }
    dialogue->poll = true;
    dialogue->parameters[0].value = (int16_t)block->number;
    dialogue->parameters[0].present = true;
    return true;
}

static const TRANSLATOR_SCRIPT_KIND m_Kind = {
    .command_size = sizeof(DIALOGUE_COMMAND),
    .step = M_Step,
    .is_glyph = M_IsGlyph,
    .is_block_command = M_IsBlockCommand,
    .make_glyph = M_MakeGlyph,
    .make_box = M_MakeBox,
    .make_command = M_MakeCommand,
};

static RESULT M_Edit(
    TRANSLATOR_SCRIPT *const script, DIALOGUE_SCRIPT *const dialogue)
{
    COMMAND_ARRAY out;
    Array_Create(&out, script->allocator);
    M_POSITION position = { .box = -1 };
    MUST(TranslatorScript_Edit(
        &m_Kind, script, &position, dialogue->commands, dialogue->count,
        ARRAY_IMPL_OF(&out)));
    dialogue->commands = out.items;
    dialogue->count = out.count;
    dialogue->capacity = out.capacity;
    return OK;
}

// Edits dialogue, the script in the data file path.
static RESULT M_EditFile(
    const TRANSLATION *const translation, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, const char *const path,
    DIALOGUE_SCRIPT *const dialogue)
{
    const TRANSLATION_FILE *const file =
        Translation_FindFile(translation, path);
    if (file == nullptr) {
        return OK;
    }
    TRANSLATOR_SCRIPT script;
    TranslatorScript_Begin(&script, file, font, allocator);
    const RESULT result = M_Edit(&script, dialogue);
    TranslatorScript_End(&script);
    return result;
}

RESULT TranslatorDialogue_Apply(
    const TRANSLATION *const translation, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, DIALOGUE_ASSETS *const assets)
{
    const int32_t scripts = ARRAY_SIZE(assets->data->scripts[0]);
    for (int32_t character = 0; character < CHARACTER_COUNT; character++) {
        for (int32_t index = 0; index < scripts; index++) {
            // The last script of each character is the bad ending's.
            char path[32];
            if (index < scripts - 1) {
                snprintf(
                    path, sizeof(path), "main/_DM%d%d.TXT", character, index);
            } else {
                snprintf(path, sizeof(path), "main/_DM%d4B.TXT", character);
            }
            DIALOGUE_SCRIPT *const dialogue =
                &assets->data->scripts[character][index];
            MUST(M_EditFile(translation, font, allocator, path, dialogue));
        }
    }
    return OK;
}
