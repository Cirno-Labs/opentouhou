#include "th03/assets/translator/cutscene.h"

#include "th03/assets/translator/script.h"
#include "th03/session.h"

#include "core/base/utils.h"

#include <stdio.h>
#include <string.h>

typedef ARRAY(CUTSCENE_COMMAND) COMMAND_ARRAY;

// Where the edit is in a campaign script: how many spans have begun. A
// span's key is its number.
typedef struct {
    int32_t spans; // the spans begun so far
    bool open; // a span has begun and not ended
} M_POSITION;

static bool M_IsGlyph(const void *const command)
{
    const CUTSCENE_COMMAND_KIND kind =
        ((const CUTSCENE_COMMAND *)command)->kind;
    return kind == CUTSCENE_GLYPH || kind == CUTSCENE_GAIJI;
}

static bool M_IsBlockCommand(const void *const command)
{
    switch (((const CUTSCENE_COMMAND *)command)->kind) {
    case CUTSCENE_COLOR:
    case CUTSCENE_DELAY:
    case CUTSCENE_KEY:
        return true;
    default:
        return false;
    }
}

static bool M_EndsSpan(const CUTSCENE_COMMAND_KIND kind)
{
    switch (kind) {
    case CUTSCENE_LINE:
    case CUTSCENE_PAGE:
    case CUTSCENE_CLEAR_TEXT:
    case CUTSCENE_CLEAR:
    case CUTSCENE_END:
        return true;
    default:
        return false;
    }
}

static TRANSLATOR_STEP M_Step(
    void *const opaque, const void *const command, char *const key,
    const size_t key_size)
{
    M_POSITION *const position = opaque;
    const CUTSCENE_COMMAND_KIND kind =
        ((const CUTSCENE_COMMAND *)command)->kind;
    if (!position->open && M_IsGlyph(command)) {
        position->open = true;
        snprintf(key, key_size, "%d", position->spans++);
        return TRANSLATOR_STEP_BEGIN;
    }
    if (position->open && M_EndsSpan(kind)) {
        position->open = false;
        return TRANSLATOR_STEP_END;
    }
    return TRANSLATOR_STEP_NONE;
}

static RESULT M_MakeGlyph(
    const TRANSLATOR_SCRIPT *const script, const char *const code_point,
    void *const command)
{
    CUTSCENE_COMMAND *const cut = command;
    if (strcmp(code_point, "\n") == 0) {
        cut->kind = CUTSCENE_LINE;
        return OK;
    }
    cut->kind = CUTSCENE_GLYPH;
    return FontAssets_LoadGlyph(script->font, code_point, &cut->data.glyph);
}

static int32_t M_MakeBox(
    [[maybe_unused]] const void *const position, void *const commands)
{
    CUTSCENE_COMMAND *const box = commands;
    box->kind = CUTSCENE_PAGE;
    return 1;
}

static bool M_MakeCommand(
    const TRANSLATION_COMMAND *const block, void *const command)
{
    CUTSCENE_COMMAND *const cut = command;
    switch (block->kind) {
    case TRANSLATION_COMMAND_COLOR:
        cut->kind = CUTSCENE_COLOR;
        break;
    case TRANSLATION_COMMAND_DELAY:
        cut->kind = CUTSCENE_DELAY;
        break;
    case TRANSLATION_COMMAND_KEY:
        if (block->has_number) {
            TranslationCommand_Warn(block, "key takes no number in this file");
            return false;
        }
        cut->kind = CUTSCENE_KEY;
        return true;
    default:
        TranslationCommand_Warn(
            block, "a command that this file does not take");
        return false;
    }
    if (block->number < 0 || block->number > UINT16_MAX) {
        TranslationCommand_Warn(block, "a number outside 0 to 65535");
        return false;
    }
    cut->value = (uint16_t)block->number;
    return true;
}

static const TRANSLATOR_SCRIPT_KIND m_Kind = {
    .command_size = sizeof(CUTSCENE_COMMAND),
    .step = M_Step,
    .is_glyph = M_IsGlyph,
    .is_block_command = M_IsBlockCommand,
    .make_glyph = M_MakeGlyph,
    .make_box = M_MakeBox,
    .make_command = M_MakeCommand,
};

// Edits the script that the data file path holds, if translation has a
// section for it.
static RESULT M_EditFile(
    const TRANSLATION *const translation, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, const char *const path,
    CUTSCENE_SCRIPT *const cutscene)
{
    const TRANSLATION_FILE *const file =
        Translation_FindFile(translation, path);
    if (file == nullptr) {
        return OK;
    }
    TRANSLATOR_SCRIPT script;
    TranslatorScript_Begin(&script, file, font, allocator);
    COMMAND_ARRAY out;
    Array_Create(&out, allocator);
    M_POSITION position = {};
    MUST(TranslatorScript_Edit(
        &m_Kind, &script, &position, cutscene->commands, cutscene->count,
        ARRAY_IMPL_OF(&out)));
    cutscene->commands = out.items;
    cutscene->count = out.count;
    TranslatorScript_End(&script);
    return OK;
}

RESULT TranslatorCutscene_Apply(
    const TRANSLATION *const translation, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, CUTSCENE_ASSETS *const assets)
{
    char path[16];
    for (int32_t character = 0; character < CHARACTER_COUNT; character++) {
        for (int32_t part = 0; part < 2; part++) {
            snprintf(path, sizeof(path), "@%02dDM%d.TXT", character, part);
            CUTSCENE_SCRIPT *const dialogue =
                &assets->dialogue[character][part];
            MUST(M_EditFile(translation, font, allocator, path, dialogue));
        }
        snprintf(path, sizeof(path), "@%02dED.TXT", character);
        CUTSCENE_SCRIPT *const ending = &assets->endings[character];
        MUST(M_EditFile(translation, font, allocator, path, ending));
    }
    return M_EditFile(
        translation, font, allocator, "@99ED.TXT", &assets->bonus);
}
