#include "th05/assets/translator/cutscene.h"

#include "th05/assets/translator/script.h"

#include "core/base/cp932.h"
#include "core/base/memory.h"
#include "core/base/utils.h"

#include <stdio.h>
#include <string.h>

// Where the edit is in a cutscene script: how many spans have begun. A
// span's key is its number.
typedef struct {
    int32_t spans; // the spans begun so far
    bool open; // a span has begun and not ended
} M_POSITION;

static bool M_IsGlyph(const void *const command)
{
    const CUT_COMMAND_KIND kind = ((const CUT_COMMAND *)command)->kind;
    return kind == CUT_TEXT || kind == CUT_GAIJI;
}

static bool M_IsBlockCommand(const void *const command)
{
    switch (((const CUT_COMMAND *)command)->kind) {
    case CUT_COLOR:
    case CUT_GAIJI:
    case CUT_DELAY:
    case CUT_KEY:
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
    const CUT_COMMAND_KIND kind = ((const CUT_COMMAND *)command)->kind;
    if (!position->open && M_IsGlyph(command)) {
        position->open = true;
        snprintf(key, key_size, "%d", position->spans++);
        return TRANSLATOR_STEP_BEGIN;
    }
    const bool ends = kind == CUT_LINE || kind == CUT_BOX || kind == CUT_STOP;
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
    CUT_COMMAND *const cut = command;
    if (strcmp(code_point, "\n") == 0) {
        cut->kind = CUT_LINE;
        return OK;
    }
    cut->kind = CUT_TEXT;
    // The color map matches glyphs by their Shift-JIS code; a code_point
    // that CP932 lacks matches none.
    char *bytes;
    if (Result_Ignore(Cp932_Encode(code_point, strlen(code_point), &bytes))) {
        if (strlen(bytes) == 2) {
            cut->code = (uint16_t)((uint8_t)bytes[0] << 8 | (uint8_t)bytes[1]);
        }
        Mem_Free(bytes);
    }
    return FontAssets_LoadText(
        script->font, code_point, script->allocator, &cut->text);
}

static int32_t M_MakeBox(
    [[maybe_unused]] const void *const position, void *const commands)
{
    CUT_COMMAND *const box = commands;
    box->kind = CUT_BOX;
    return 1;
}

static bool M_MakeCommand(
    const TRANSLATION_COMMAND *const block, void *const command)
{
    CUT_COMMAND *const cut = command;
    switch (block->kind) {
    case TRANSLATION_COMMAND_COLOR:
        cut->kind = CUT_COLOR;
        break;
    case TRANSLATION_COMMAND_GAIJI:
        if (block->number < 0 || block->number > 255) {
            TranslationCommand_Warn(block, "a number outside 0 to 255");
            return false;
        }
        cut->kind = CUT_GAIJI;
        break;
    case TRANSLATION_COMMAND_DELAY:
        cut->kind = CUT_DELAY;
        break;
    case TRANSLATION_COMMAND_KEY:
        if (!block->has_number) {
            TranslationCommand_Warn(block, "key needs a number in this file");
            return false;
        }
        cut->kind = CUT_KEY;
        break;
    default:
        TranslationCommand_Warn(
            block, "a command that this file does not take");
        return false;
    }
    cut->values[0] = (uint16_t)block->number;
    cut->box = cut->kind == CUT_DELAY || cut->kind == CUT_KEY;
    return true;
}

static const TRANSLATOR_SCRIPT_KIND m_Kind = {
    .command_size = sizeof(CUT_COMMAND),
    .step = M_Step,
    .is_glyph = M_IsGlyph,
    .is_block_command = M_IsBlockCommand,
    .make_glyph = M_MakeGlyph,
    .make_box = M_MakeBox,
    .make_command = M_MakeCommand,
};

static RESULT M_Edit(
    TRANSLATOR_SCRIPT *const script, CUT_SCRIPT *const cutscene)
{
    CUT_COMMANDS out;
    Array_Create(&out, script->allocator);
    M_POSITION position = {};
    const CUT_COMMANDS *const commands = &cutscene->commands;
    MUST(TranslatorScript_Edit(
        &m_Kind, script, &position, commands->items, commands->count,
        ARRAY_IMPL_OF(&out)));
    Array_Free(&cutscene->commands);
    cutscene->commands = out;
    CutsceneAssets_LayOut(cutscene);
    return OK;
}

RESULT TranslatorCutscene_Apply(
    const TRANSLATION *const translation, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, CUTSCENE_ASSETS *const assets)
{
    for (int32_t ending = 0; ending < CUT_ENDING_COUNT; ending++) {
        for (int32_t character = 0; character < CHARACTER_COUNT; character++) {
            char path[32];
            snprintf(path, sizeof(path), "op/_ED%d%d.TXT", ending, character);
            const TRANSLATION_FILE *const file =
                Translation_FindFile(translation, path);
            if (file != nullptr) {
                CUT_SCRIPT *const cutscene =
                    &assets->scripts[ending][character];
                TRANSLATOR_SCRIPT script;
                TranslatorScript_Begin(&script, file, font, allocator);
                MUST(M_Edit(&script, cutscene));
                TranslatorScript_End(&script);
            }
        }
    }
    return OK;
}
