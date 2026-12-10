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

// Resolves a bank load of stage's script, "STnn.BBk", to k - 1.
static RESULT M_Bank(
    const STAGE stage, const char *const name, uint8_t *const out)
{
    char expected[13] = {};
    for (uint8_t bank = 0; bank < 4; bank++) {
        snprintf(
            expected, sizeof(expected), "st0%d.bb%u", (int)stage, bank + 1u);
        if (Str_EqualIgnoreCase(expected, name)) {
            *out = bank;
            return OK;
        }
    }
    return FAIL("Dialogue loads a bank of another stage: %s", name);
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
    const TEXT_FONT *const font, const ALLOCATOR *const allocator,
    const uint8_t *const bytes, const size_t size, const STAGE stage,
    const CHARACTER character, DIALOGUE_SCRIPT *const script)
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
            MUST(M_Bank(stage, decoded[i].name, &command->bank));
        }
    }
    script->commands = commands;
    script->count = count;
    return OK;
}

// Loads every character's script of path, whose bank loads resolve
// against stage, into scripts[character].
static RESULT M_LoadFile(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, const char *const path, const STAGE stage,
    DIALOGUE_SCRIPT *const scripts[CHARACTER_COUNT])
{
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
                font, allocator, bytes, size, stage, character,
                scripts[character]),
            "%s", path);
    }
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
    DIALOGUE_SCRIPT *scripts[CHARACTER_COUNT] = {};
    for (STAGE stage = STAGE_ONE; stage <= STAGE_EXTRA; stage++) {
        snprintf(path, sizeof(path), "main/BSS%d.CD2", (int)stage);
        MUST(M_LoadSheet(files, path, allocator, &out->boss_faces[stage]));
        for (size_t i = 0; i < CHARACTER_COUNT; i++) {
            scripts[i] = &out->scripts[i][stage];
        }
        snprintf(path, sizeof(path), "main/_DM0%d.TX2", (int)stage);
        MUST(M_LoadFile(files, font, allocator, path, stage, scripts));
    }
    for (size_t survivor = 0; survivor < 2; survivor++) {
        for (size_t i = 0; i < CHARACTER_COUNT; i++) {
            scripts[i] = &out->survivors[i][survivor];
        }
        snprintf(path, sizeof(path), "main/_DM0%zu.TX2", 8 + survivor);
        MUST(M_LoadFile(files, font, allocator, path, STAGE_FOUR, scripts));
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
