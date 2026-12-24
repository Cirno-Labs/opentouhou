#include "th05/assets/loaders/dialogue.h"

#include "core/base/array.h"
#include "core/base/cp932.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/text/text_overlay.h"
#include "pc98/zun/glyphs.h"
#include "pc98/zun/text_runs.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#define M_KEY_SIZE 48

typedef ARRAY(DIALOGUE_COMMAND) M_COMMANDS;

// Compiles one character's script. Counts the boxes begun; the text runs
// of the current box are its lines, keyed "<character>.<box>.<line>" for
// the overlay.
typedef struct {
    const TEXT_FONT *font;
    M_COMMANDS *commands;
    CHARACTER character;
    int32_t boxes;
    TEXT_RUNS runs;
} M_LOADER;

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

// Compiles a character of a run's overlay text: a glyph command, or a
// line break for "\n".
static RESULT M_CompileOverride(
    void *const user, const char *const text, const size_t size)
{
    const M_LOADER *const loader = user;
    DIALOGUE_COMMAND *const command = Array_AddOne(loader->commands);
    memset(command, 0, sizeof(*command));
    command->command.kind = DIALOGUE_LINE;
    if (text[0] != '\n') {
        char character[8] = {};
        memcpy(character, text, size < 8 ? size : 7);
        MUST(FontAssets_LoadGlyph(loader->font, character, &command->glyph));
        command->command.kind = DIALOGUE_TEXT;
    }
    return OK;
}

// Follows the runs past command, and tells whether the overlay replaces
// it. At the first glyph of a replaced run, compiles the override.
static RESULT M_Run(
    M_LOADER *const loader, const SCRIPT_COMMAND *const command,
    bool *const replaced)
{
    *replaced = false;
    switch (command->kind) {
    case DIALOGUE_BOX:
        loader->boxes++;
        TextRuns_Init(&loader->runs, loader->runs.overlay);
        return OK;
    case DIALOGUE_LINE:
    case DIALOGUE_WIPE:
    case DIALOGUE_KEY:
    case DIALOGUE_STOP:
        TextRuns_End(&loader->runs);
        return OK;
    case DIALOGUE_TEXT:
        break;
    default:
        return OK;
    }
    if (TextRuns_AtStart(&loader->runs)) {
        char key[M_KEY_SIZE];
        snprintf(
            key, sizeof(key), "%d.%" PRId32 ".%" PRId32, (int)loader->character,
            loader->boxes - 1, loader->runs.ended);
        MUST(TextRuns_Begin(&loader->runs, key, M_CompileOverride, loader));
    }
    *replaced = loader->runs.replacing;
    return OK;
}

static RESULT M_Compile(
    const TEXT_FONT *const font, const TEXT_OVERLAY *const overlay,
    const SCRIPT_COMMAND *const decoded, const int32_t count, const STAGE stage,
    const CHARACTER character, M_COMMANDS *const commands)
{
    M_LOADER loader = {
        .font = font,
        .commands = commands,
        .character = character,
    };
    TextRuns_Init(&loader.runs, overlay);
    for (int32_t i = 0; i < count; i++) {
        bool replaced;
        MUST(M_Run(&loader, &decoded[i], &replaced));
        if (replaced) {
            continue;
        }
        DIALOGUE_COMMAND *const command = Array_AddOne(commands);
        memset(command, 0, sizeof(*command));
        command->command = decoded[i];
        if (decoded[i].kind == DIALOGUE_TEXT) {
            MUST(M_Glyph(font, decoded[i].text, &command->glyph));
        } else if (decoded[i].kind == DIALOGUE_LOAD_PATTERNS) {
            MUST(M_Bank(stage, decoded[i].name, &command->bank));
        }
    }
    return OK;
}

static RESULT M_LoadScript(
    const TEXT_FONT *const font, const ALLOCATOR *const allocator,
    const TEXT_OVERLAY *const overlay, const uint8_t *const bytes,
    const size_t size, const STAGE stage, const CHARACTER character,
    DIALOGUE_SCRIPT *const script)
{
    SCRIPT_COMMAND *decoded = nullptr;
    int32_t count = 0;
    MUST(Scripts_LoadDialogue(
        bytes, size, (uint8_t)character, allocator, &decoded, &count));
    M_COMMANDS compiled;
    Array_Create(&compiled, &g_HeapAllocator);
    const RESULT result =
        M_Compile(font, overlay, decoded, count, stage, character, &compiled);
    if (!IS_OK(result)) {
        Array_Free(&compiled);
        return result;
    }
    const size_t bytes_size = (size_t)compiled.count * sizeof(*compiled.items);
    DIALOGUE_COMMAND *const commands =
        Allocator_AllocZ(allocator, bytes_size + sizeof(*commands));
    if (bytes_size > 0) {
        memcpy(commands, compiled.items, bytes_size);
    }
    script->commands = commands;
    script->count = compiled.count;
    Array_Free(&compiled);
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
    uint8_t *const bytes = Reader_ReadAlloc(&reader, size, &g_HeapAllocator);
    RESULT result = Reader_Result(&reader);
    Reader_Close(&reader);
    TEXT_OVERLAY *overlay = nullptr;
    if (IS_OK(result)) {
        result = TextOverlay_Load(files, path, &g_HeapAllocator, &overlay);
    }
    for (CHARACTER character = CHARACTER_REIMU;
         IS_OK(result) && character < CHARACTER_COUNT; character++) {
        result = M_LoadScript(
            font, allocator, overlay, bytes, size, stage, character,
            scripts[character]);
    }
    TextOverlay_Free(overlay);
    Allocator_Free(&g_HeapAllocator, bytes, size);
    MUST(result, "%s", path);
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
