#include "th05/assets/translator/dialogue.h"

#include "th05/assets/translator/script.h"

#include "core/base/utils.h"

#include <stdio.h>
#include <string.h>

typedef ARRAY(DIALOGUE_COMMAND) COMMAND_ARRAY;

// Where the edit is in one character's dialogue script: which box is open
// and which line of it. A span's key is "<character>.<box>.<line>".
typedef struct {
    int32_t character;
    int32_t box; // the box so far, from 0, or -1 before the first
    int32_t line; // the line within the box
    bool open; // a span has begun and not ended
} M_POSITION;

static DIALOGUE_COMMAND_KIND M_Kind(const void *const command)
{
    return ((const DIALOGUE_COMMAND *)command)->command.kind;
}

static bool M_IsGlyph(const void *const command)
{
    const DIALOGUE_COMMAND_KIND kind = M_Kind(command);
    return kind == DIALOGUE_TEXT || kind == DIALOGUE_GAIJI;
}

static bool M_IsBlockCommand(const void *const command)
{
    const DIALOGUE_COMMAND_KIND kind = M_Kind(command);
    return kind == DIALOGUE_GAIJI || kind == DIALOGUE_KEY;
}

static TRANSLATOR_STEP M_Step(
    void *const opaque, const void *const command, char *const key,
    const size_t key_size)
{
    M_POSITION *const position = opaque;
    const DIALOGUE_COMMAND_KIND kind = M_Kind(command);
    const bool ends = kind == DIALOGUE_LINE || kind == DIALOGUE_BOX
        || kind == DIALOGUE_WIPE || kind == DIALOGUE_KEY
        || kind == DIALOGUE_STOP;
    TRANSLATOR_STEP step = TRANSLATOR_STEP_NONE;
    if (position->open && ends) {
        position->open = false;
        position->line++;
        step = TRANSLATOR_STEP_END;
    }
    if (kind == DIALOGUE_BOX) {
        position->box++;
        position->line = 0;
    } else if (!position->open && M_IsGlyph(command)) {
        position->open = true;
        snprintf(
            key, key_size, "%d.%d.%d", position->character, position->box,
            position->line);
        step = TRANSLATOR_STEP_BEGIN;
    }
    return step;
}

static RESULT M_MakeGlyph(
    const TRANSLATOR_SCRIPT *const script, const char *const code_point,
    void *const command)
{
    DIALOGUE_COMMAND *const dialogue = command;
    if (strcmp(code_point, "\n") == 0) {
        dialogue->command.kind = DIALOGUE_LINE;
        return OK;
    }
    dialogue->command.kind = DIALOGUE_TEXT;
    return FontAssets_LoadGlyph(script->font, code_point, &dialogue->glyph);
}

// Fills a wait for a key, then a new box on the side of the current one.
static int32_t M_MakeBox(
    [[maybe_unused]] const void *const position, void *const commands)
{
    DIALOGUE_COMMAND *const box = commands;
    box[0].command.kind = DIALOGUE_KEY;
    box[1].command.kind = DIALOGUE_BOX;
    return 2;
}

static bool M_MakeCommand(
    const TRANSLATION_COMMAND *const block, void *const command)
{
    SCRIPT_COMMAND *const op = &((DIALOGUE_COMMAND *)command)->command;
    switch (block->kind) {
    case TRANSLATION_COMMAND_GAIJI:
        if (block->number < 0 || block->number > 255) {
            TranslationCommand_Warn(block, "a number outside 0 to 255");
            return false;
        }
        op->kind = DIALOGUE_GAIJI;
        op->value = (uint8_t)block->number;
        return true;
    case TRANSLATION_COMMAND_KEY:
        if (block->has_number) {
            TranslationCommand_Warn(block, "key takes no number in this file");
            return false;
        }
        op->kind = DIALOGUE_KEY;
        return true;
    default:
        TranslationCommand_Warn(
            block, "a command that this file does not take");
        return false;
    }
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
    TRANSLATOR_SCRIPT *const script, const int32_t character,
    DIALOGUE_SCRIPT *const dialogue)
{
    COMMAND_ARRAY out;
    Array_Create(&out, script->allocator);
    M_POSITION position = { .character = character, .box = -1 };
    MUST(TranslatorScript_Edit(
        &m_Kind, script, &position, dialogue->commands, dialogue->count,
        ARRAY_IMPL_OF(&out)));
    dialogue->commands = out.items;
    dialogue->count = out.count;
    return OK;
}

// Edits the script of each character in the data file path, whose scripts
// are scripts[character].
static RESULT M_EditFile(
    const TRANSLATION *const translation, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, const char *const path,
    DIALOGUE_SCRIPT *const scripts[CHARACTER_COUNT])
{
    const TRANSLATION_FILE *const file =
        Translation_FindFile(translation, path);
    if (file == nullptr) {
        return OK;
    }
    TRANSLATOR_SCRIPT script;
    TranslatorScript_Begin(&script, file, font, allocator);
    for (int32_t character = 0; character < CHARACTER_COUNT; character++) {
        MUST(M_Edit(&script, character, scripts[character]));
    }
    TranslatorScript_End(&script);
    return OK;
}

RESULT TranslatorDialogue_Apply(
    const TRANSLATION *const translation, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, DIALOGUE_ASSETS *const assets)
{
    char path[32];
    DIALOGUE_SCRIPT *scripts[CHARACTER_COUNT];
    for (int32_t stage = STAGE_ONE; stage <= STAGE_EXTRA; stage++) {
        for (int32_t character = 0; character < CHARACTER_COUNT; character++) {
            scripts[character] = &assets->scripts[character][stage];
        }
        snprintf(path, sizeof(path), "main/_DM0%d.TX2", stage);
        MUST(M_EditFile(translation, font, allocator, path, scripts));
    }
    for (int32_t survivor = 0; survivor < 2; survivor++) {
        for (int32_t character = 0; character < CHARACTER_COUNT; character++) {
            scripts[character] = &assets->survivors[character][survivor];
        }
        snprintf(path, sizeof(path), "main/_DM0%d.TX2", 8 + survivor);
        MUST(M_EditFile(translation, font, allocator, path, scripts));
    }
    return OK;
}
