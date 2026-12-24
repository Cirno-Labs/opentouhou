#include "th04/assets/loaders/dialogue.h"

#include "th04/assets/loaders/scripts.h"
#include "th04/assets/loaders/sprite_assets.h"
#include "th04/audio.h"
#include "th04/display/draw.h"
#include "th04/display/text.h"
#include "th04/display/video.h"
#include "th04/transition.h"

#include "core/base/array.h"
#include "core/base/assert.h"
#include "core/base/cp932.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/text/text_overlay.h"
#include "pc98/zun/bfnt.h"
#include "pc98/zun/glyphs.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/text_runs.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#define M_KEY_SIZE 32

typedef struct {
    READER reader;
    VFS *files;
    const TEXT_FONT *font;
    const ALLOCATOR *allocator;
    DIALOGUE_DATA *data;
    COMMAND_ARRAY commands;
    uint16_t scenes;
    bool box;
    // Counts the boxes begun; the text runs of the current box are its
    // lines, keyed "<box>.<line>" for the overlay.
    int32_t boxes;
    TEXT_RUNS runs;
} DIALOGUE_LOADER;

// Where the characters of a run's overlay text compile to.
typedef struct {
    DIALOGUE_LOADER *loader;
    uint16_t offset;
} M_OVERRIDE;

static const char *const m_FacePaths[] = {
    "main/KAO0.CD2", "main/KAO1.CD2", "main/KAO2.CD2", "main/KAO3.CD2",
    "main/BSS0.CD2", "main/BSS1.CD2", "main/BSS2.CD2", "main/BSS4.CD2",
    "main/BSS5.CD2", "main/BSS6.CD2", "main/BSS7.CD2", "main/BSS8.CD2",
};

static uint8_t M_Peek(READER *const reader)
{
    if (Reader_Remaining(reader) == 0) {
        return 0;
    }
    const size_t at = Reader_Tell(reader);
    const uint8_t value = Reader_ReadU8(reader);
    Reader_Seek(reader, at);
    return value;
}

static bool M_Separator(const uint8_t value)
{
    return value <= 32 || value == 127;
}

static DIALOGUE_PARAMETER M_Number(READER *const reader)
{
    DIALOGUE_PARAMETER parameter = {};
    for (uint8_t digits = 0; digits < 3; digits++) {
        const uint8_t value = M_Peek(reader);
        if (value < '0' || value > '9') {
            break;
        }
        Reader_Skip(reader, 1);
        parameter.value = parameter.value * 10 + value - '0';
        parameter.present = true;
    }
    return parameter;
}

static void M_First(
    DIALOGUE_LOADER *const loader, DIALOGUE_COMMAND *const command,
    const int16_t fallback)
{
    command->set_default = true;
    command->fallback = fallback;
    command->parameters[0] = M_Number(&loader->reader);
}

static RESULT M_Filename(READER *const reader, char out[DIALOGUE_NAME_SIZE])
{
    char bytes[DIALOGUE_NAME_BYTES];
    size_t length = 0;
    while (length < DIALOGUE_NAME_BYTES) {
        const uint8_t value = Reader_ReadU8(reader);
        MUST(Reader_Result(reader));
        if (M_Separator(value)) {
            break;
        }
        bytes[length++] = (char)value;
    }
    FAIL_IF(length == 0, "Empty dialogue resource name");
    char *text;
    MUST(Cp932_Decode(bytes, length, &text));
    memcpy(out, text, strlen(text) + 1);
    Mem_Free(text);
    return OK;
}

static RESULT M_Patterns(
    DIALOGUE_LOADER *const loader, DIALOGUE_COMMAND *const command)
{
    char name[DIALOGUE_NAME_SIZE];
    MUST(M_Filename(&loader->reader, name));
    for (DIALOGUE_BANK *bank = loader->data->banks; bank != nullptr;
         bank = bank->next) {
        if (Str_EqualIgnoreCase(bank->name, name)) {
            command->bank = bank;
            return OK;
        }
    }
    DIALOGUE_BANK *const bank =
        Allocator_AllocZ(loader->allocator, sizeof(*bank));
    memcpy(bank->name, name, strlen(name) + 1);
    bank->next = loader->data->banks;
    loader->data->banks = bank;
    char path[48];
    snprintf(path, sizeof(path), "main/%s", name);
    READER reader;
    MUST(Vfs_Open(loader->files, path, VFS_STREAM, &reader));
    const RESULT result =
        Bfnt_LoadPatterns(&reader, loader->allocator, 0, 0, &bank->bank);
    Reader_Close(&reader);
    MUST(result);
    FAIL_IF(
        bank->bank.count > 128 || bank->bank.width > 2040
            || bank->bank.height > 255,
        "Dialogue pattern bank exceeds stage slots or packed dimensions");
    command->bank = bank;
    return OK;
}

static RESULT M_Opcode(
    DIALOGUE_LOADER *const loader, DIALOGUE_COMMAND *const command)
{
    uint8_t opcode = Reader_ReadU8(&loader->reader);
    MUST(Reader_Result(&loader->reader));
    if (opcode >= 'A' && opcode <= 'Z') {
        opcode += 'a' - 'A';
    }
    switch (opcode) {
    case 'n':
        command->kind = DIALOGUE_LINE;
        break;
    case 't':
        command->kind = DIALOGUE_TONE;
        M_First(loader, command, 100);
        break;
    case 'f':
    case 'w': {
        const uint8_t direction = M_Peek(&loader->reader);
        if (direction == 'i' || direction == 'o') {
            Reader_Skip(&loader->reader, 1);
            command->kind = opcode == 'f'
                ? (direction == 'i' ? DIALOGUE_BLACK_IN : DIALOGUE_BLACK_OUT)
                : (direction == 'i' ? DIALOGUE_WHITE_IN : DIALOGUE_WHITE_OUT);
            M_First(loader, command, 1);
        }
        break;
    }
    case 'g':
        if (M_Peek(&loader->reader) == 'a') {
            Reader_Skip(&loader->reader, 1);
            command->kind = DIALOGUE_GAIJI;
            M_First(loader, command, 0);
        } else {
            command->kind = DIALOGUE_SHAKE;
            M_First(loader, command, 8);
        }
        break;
    case 'k':
        command->kind = DIALOGUE_KEY;
        M_First(loader, command, 0);
        break;
    case '=':
        command->kind = DIALOGUE_FACE;
        M_First(loader, command, 1);
        break;
    case 'b':
        command->kind = DIALOGUE_SPRITE;
        M_First(loader, command, 0);
        for (size_t i = 1; i < 3; i++) {
            if (M_Peek(&loader->reader) == ',') {
                Reader_Skip(&loader->reader, 1);
                command->parameters[i] = M_Number(&loader->reader);
            }
        }
        break;
    case 'm':
        if (M_Peek(&loader->reader) == ',') {
            Reader_Skip(&loader->reader, 1);
            command->kind = DIALOGUE_MUSIC_LOAD;
            MUST(M_Filename(&loader->reader, command->name));
        } else if (M_Peek(&loader->reader) == '$') {
            Reader_Skip(&loader->reader, 1);
            command->kind = DIALOGUE_MUSIC_STOP;
        } else if (M_Peek(&loader->reader) == '*') {
            Reader_Skip(&loader->reader, 1);
            command->kind = DIALOGUE_MUSIC_START;
        }
        break;
    case 'e':
        command->kind = DIALOGUE_EFFECT;
        command->parameters[0] = M_Number(&loader->reader);
        break;
    case 'c':
        command->kind = DIALOGUE_CLEAR_PATTERNS;
        break;
    case 'l':
        if (M_Peek(&loader->reader) == ',') {
            Reader_Skip(&loader->reader, 1);
            command->kind = DIALOGUE_LOAD_PATTERNS;
            MUST(M_Patterns(loader, command));
        }
        break;
    case 'd':
        command->kind = DIALOGUE_FREE_IMAGES;
        break;
    case '$':
    case '#':
        command->kind = opcode == '$' ? DIALOGUE_STOP_WAIT : DIALOGUE_STOP;
        if (loader->box) {
            loader->box = false;
        } else {
            loader->scenes++;
        }
        break;
    default:
        break;
    }
    return OK;
}

// Compiles a character of a run's overlay text: a glyph command, or a
// line break for "\n".
static RESULT M_CompileOverride(
    void *const user, const char *const text, const size_t size)
{
    const M_OVERRIDE *const override = user;
    DIALOGUE_LOADER *const loader = override->loader;
    DIALOGUE_COMMAND *const command = Array_AddOne(&loader->commands);
    memset(command, 0, sizeof(*command));
    command->poll = true;
    command->offset = override->offset;
    command->kind = DIALOGUE_LINE;
    if (text[0] != '\n') {
        char character[8] = {};
        memcpy(character, text, size < 8 ? size : 7);
        MUST(FontAssets_LoadText(
            loader->font, character, loader->allocator, &command->text));
        command->kind = DIALOGUE_TEXT;
    }
    return OK;
}

static RESULT M_Compile(
    DIALOGUE_LOADER *const loader, const uint16_t expected_scenes)
{
    while (Reader_Remaining(&loader->reader) != 0) {
        DIALOGUE_COMMAND *const command = Array_AddOne(&loader->commands);
        memset(command, 0, sizeof(*command));
        command->poll = loader->box;
        const uint8_t value = Reader_ReadU8(&loader->reader);
        if (M_Separator(value)) {
            command->kind = DIALOGUE_SKIP;
        } else if (value == '\\') {
            MUST(M_Opcode(loader, command));
            const DIALOGUE_COMMAND_KIND kind = command->kind;
            if (kind == DIALOGUE_LINE || kind == DIALOGUE_STOP_WAIT
                || kind == DIALOGUE_STOP) {
                TextRuns_End(&loader->runs);
            }
        } else if (loader->box) {
            char unit[2];
            unit[0] = (char)value;
            unit[1] = (char)Reader_ReadU8(&loader->reader);
            MUST(Reader_Result(&loader->reader));
            const uint16_t offset = (uint16_t)Reader_Tell(&loader->reader);
            command->offset = offset;
            if (TextRuns_AtStart(&loader->runs)) {
                char key[M_KEY_SIZE];
                snprintf(
                    key, sizeof(key), "%" PRId32 ".%" PRId32, loader->boxes - 1,
                    loader->runs.ended);
                M_OVERRIDE override = { loader, offset };
                MUST(TextRuns_Begin(
                    &loader->runs, key, M_CompileOverride, &override));
            }
            if (loader->runs.replacing) {
                continue;
            }
            char *text;
            MUST(Cp932_Decode(unit, sizeof(unit), &text));
            const RESULT result = FontAssets_LoadText(
                loader->font, text, loader->allocator, &command->text);
            Mem_Free(text);
            MUST(result);
            command->kind = DIALOGUE_TEXT;
        } else if (value == '0' || value == '1') {
            command->kind = DIALOGUE_BOX;
            command->parameters[0].value = value - '0';
            loader->box = true;
            loader->boxes++;
            TextRuns_Init(&loader->runs, loader->runs.overlay);
        }
        command->offset = (uint16_t)Reader_Tell(&loader->reader);
    }
    FAIL_IF(
        loader->box || loader->scenes < expected_scenes,
        "Dialogue lacks complete outer stop commands");
    return Reader_Result(&loader->reader);
}

static RESULT M_LoadScript(
    DIALOGUE_LOADER *const loader, const char *const path,
    DIALOGUE_SCRIPT *const script, const uint16_t expected_scenes)
{
    READER reader;
    MUST(Vfs_Open(loader->files, path, VFS_STREAM, &reader));
    SCRIPT_TEXT source;
    RESULT result = Scripts_LoadText(&reader, &g_HeapAllocator, &source);
    Reader_Close(&reader);
    MUST(result);
    char *bytes;
    result = Cp932_Encode(source.text, source.size, &bytes);
    Scripts_FreeText(&source, &g_HeapAllocator);
    MUST(result);
    const size_t size = strlen(bytes);
    if (size > UINT16_MAX) {
        Mem_Free(bytes);
        return FAIL("Dialogue exceeds 65535 encoded bytes");
    }
    TEXT_OVERLAY *overlay = nullptr;
    result = TextOverlay_Load(loader->files, path, &g_HeapAllocator, &overlay);
    if (!IS_OK(result)) {
        Mem_Free(bytes);
        return result;
    }
    Array_Create(&loader->commands, loader->allocator);
    loader->scenes = 0;
    loader->box = false;
    loader->boxes = 0;
    TextRuns_Init(&loader->runs, overlay);
    Reader_OpenBuffer(&loader->reader, bytes, size, path);
    result = M_Compile(loader, expected_scenes);
    Reader_Close(&loader->reader);
    TextOverlay_Free(overlay);
    TextRuns_Init(&loader->runs, nullptr);
    Mem_Free(bytes);
    script->commands = loader->commands.items;
    script->count = loader->commands.count;
    script->capacity = loader->commands.capacity;
    return result;
}

static RESULT M_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, DIALOGUE_ASSETS *const out)
{
    DIALOGUE_DATA *const data = Allocator_AllocZ(allocator, sizeof(*data));
    out->data = data;
    for (size_t i = 0; i < ARRAY_SIZE(m_FacePaths); i++) {
        READER reader;
        MUST(Vfs_Open(files, m_FacePaths[i], VFS_STREAM, &reader));
        const RESULT result =
            SpriteAssets_LoadCdg(&reader, allocator, &data->faces[i]);
        Reader_Close(&reader);
        MUST(result);
        const size_t max_faces = i < 2 //
            ? 6
            : i >= 9 //
                ? 3
                : 4;
        FAIL_IF(
            data->faces[i].width != 128 || data->faces[i].height != 128
                || data->faces[i].layout != CDG_ALPHA_COLORS
                || data->faces[i].count > max_faces,
            "Invalid dialogue portrait dimensions, layout or count");
    }
    DIALOGUE_LOADER loader = {
        .files = files,
        .font = font,
        .allocator = allocator,
        .data = data,
    };
    for (CHARACTER character = CHARACTER_REIMU; character < CHARACTER_COUNT;
         character++) {
        for (STAGE stage = STAGE_ONE; stage <= STAGE_EXTRA; stage++) {
            DIALOGUE_SCRIPT *const script = &data->scripts[character][stage];
            script->character = character;
            script->stage = stage;
            char path[32];
            snprintf(path, sizeof(path), "main/_DM%d%d.TXT", character, stage);
            MUST(M_LoadScript(
                &loader, path, script,
                stage == STAGE_EXTRA //
                    ? 3
                    : stage == STAGE_SIX //
                        ? 1
                        : 2));
            out->stage[character][stage] = script;
        }
        DIALOGUE_SCRIPT *const script = &data->scripts[character][7];
        script->character = character;
        script->stage = STAGE_FIVE;
        char path[32];
        snprintf(path, sizeof(path), "main/_DM%d4B.TXT", character);
        MUST(M_LoadScript(&loader, path, script, 1));
        out->bad[character] = script;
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
