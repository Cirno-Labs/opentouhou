#include "th05/assets/loaders/dialogue.h"

#include "core/base/cp932.h"
#include "core/base/memory.h"
#include "core/base/string.h"

#include <stdio.h>
#include <string.h>

static RESULT M_LoadSheet(
    VFS *const files, const char *const path, const ALLOCATOR *const allocator,
    SPRITE_BANK *const out)
{
    READER reader;
    MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
    const RESULT result = SpriteAssets_LoadCdg(&reader, allocator, out);
    Reader_Close(&reader);
    MUST(result, "%s", path);
    FAIL_IF(
        out->width != 128 || out->height != 128
            || out->layout != CDG_ALPHA_COLORS,
        "%s: invalid dialogue faces", path);
    return OK;
}

static RESULT M_Bank(
    VFS *const files, const ALLOCATOR *const allocator,
    DIALOGUE_ASSETS *const assets, const char *const name,
    const DIALOGUE_BANK **const out)
{
    for (DIALOGUE_BANK *bank = assets->banks; bank != nullptr;
         bank = bank->next) {
        if (Str_EqualIgnoreCase(bank->name, name)) {
            *out = bank;
            return OK;
        }
    }
    DIALOGUE_BANK *const bank = Allocator_AllocZ(allocator, sizeof(*bank));
    memcpy(bank->name, name, strlen(name) + 1);
    bank->next = assets->banks;
    assets->banks = bank;
    char path[32] = {};
    snprintf(path, sizeof(path), "main/%s", name);
    READER reader;
    MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
    const RESULT result =
        Bfnt_LoadPatterns(&reader, allocator, 0, 0, &bank->bank);
    Reader_Close(&reader);
    MUST(result, "%s", path);
    *out = bank;
    return OK;
}

static RESULT M_Glyph(
    const TEXT_FONT *const font, const uint8_t text[2], TEXT_GLYPH *const out)
{
    char *utf8 = nullptr;
    MUST(Cp932_Decode((const char *)text, 2, &utf8));
    const RESULT result = FontAssets_LoadGlyph(font, utf8, out);
    Mem_Free(utf8);
    return result;
}

static RESULT M_LoadScript(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, const uint8_t *const bytes,
    const size_t size, const CHARACTER character, DIALOGUE_ASSETS *const out,
    DIALOGUE_SCRIPT *const script)
{
    SCRIPT_COMMAND *decoded = nullptr;
    int32_t count = 0;
    MUST(Scripts_LoadDialogue(
        bytes, size, (uint8_t)character, allocator, &decoded, &count));
    DIALOGUE_COMMAND *const commands =
        Allocator_AllocZ(allocator, (size_t)(count + 1) * sizeof(*commands));
    for (int32_t i = 0; i < count; i++) {
        DIALOGUE_COMMAND *const command = &commands[i];
        command->command = decoded[i];
        if (decoded[i].kind == DIALOGUE_TEXT) {
            MUST(M_Glyph(font, decoded[i].text, &command->glyph));
        } else if (decoded[i].kind == DIALOGUE_LOAD_PATTERNS) {
            MUST(
                M_Bank(files, allocator, out, decoded[i].name, &command->bank));
        }
    }
    script->commands = commands;
    script->count = count;
    return OK;
}

static RESULT M_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, DIALOGUE_ASSETS *const out)
{
    char path[32] = {};
    for (CHARACTER character = CHARACTER_REIMU; character < CHARACTER_COUNT;
         character++) {
        snprintf(path, sizeof(path), "main/KAO%d.CD2", (int)character);
        MUST(
            M_LoadSheet(files, path, allocator, &out->player_faces[character]));
    }
    for (STAGE stage = STAGE_ONE; stage <= STAGE_EXTRA; stage++) {
        snprintf(path, sizeof(path), "main/BSS%d.CD2", (int)stage);
        MUST(M_LoadSheet(files, path, allocator, &out->boss_faces[stage]));
        snprintf(path, sizeof(path), "main/_DM0%d.TX2", (int)stage);
        READER reader;
        MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
        const size_t size = Reader_Size(&reader);
        uint8_t *const bytes = Reader_ReadAlloc(&reader, size, allocator);
        const RESULT read = Reader_Result(&reader);
        Reader_Close(&reader);
        MUST(read, "%s", path);
        for (CHARACTER character = CHARACTER_REIMU; character < CHARACTER_COUNT;
             character++) {
            MUST(
                M_LoadScript(
                    files, font, allocator, bytes, size, character, out,
                    &out->scripts[character][stage]),
                "%s", path);
        }
    }
    return OK;
}

RESULT DialogueAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, DIALOGUE_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    return M_Load(files, font, allocator, out);
}
