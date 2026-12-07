#include "th04/assets/loaders/cutscene.h"

#include "th04/assets/loaders/pictures.h"
#include "th04/assets/loaders/scripts.h"
#include "th04/audio.h"
#include "th04/display/draw.h"
#include "th04/display/palette.h"
#include "th04/display/video.h"

#include "core/base/array.h"
#include "core/base/assert.h"
#include "core/base/cp932.h"

#include <stdio.h>
#include <string.h>

typedef struct {
    READER reader;
    VFS *files;
    const TEXT_FONT *font;
    const ALLOCATOR *allocator;
    uint16_t number_default;
    int16_t x;
    int16_t y;
} CUT_LOADER;

static bool M_Separator(const uint8_t value)
{
    return value <= 32 || value == 127;
}

static uint8_t M_Lower(const uint8_t value)
{
    return value >= 'A' && value <= 'Z' ? value + 'a' - 'A' : value;
}

static uint8_t M_Peek(CUT_LOADER *const loader)
{
    if (Reader_Remaining(&loader->reader) == 0) {
        return 0;
    }
    const size_t at = Reader_Tell(&loader->reader);
    const uint8_t value = Reader_ReadU8(&loader->reader);
    Reader_Seek(&loader->reader, at);
    return value;
}

static uint16_t M_Number(CUT_LOADER *const loader)
{
    uint16_t number = 0;
    uint8_t digits = 0;
    while (digits < 3) {
        const uint8_t value = M_Peek(loader);
        if (value < '0' || value > '9') {
            break;
        }
        Reader_Skip(&loader->reader, 1);
        number = number * 10 + value - '0';
        digits++;
    }
    return digits == 0 ? loader->number_default : number;
}

static uint16_t M_First(CUT_LOADER *const loader, const uint16_t fallback)
{
    loader->number_default = fallback;
    return M_Number(loader);
}

static uint16_t M_Second(CUT_LOADER *const loader)
{
    if (M_Peek(loader) != ',') {
        return loader->number_default;
    }
    Reader_Skip(&loader->reader, 1);
    return M_Number(loader);
}

static RESULT M_Name(CUT_LOADER *const loader, char out[37])
{
    char bytes[12];
    size_t length = 0;
    while (length < sizeof(bytes)) {
        const uint8_t value = Reader_ReadU8(&loader->reader);
        MUST(Reader_Result(&loader->reader));
        if (M_Separator(value)) {
            break;
        }
        bytes[length++] = (char)value;
    }
    FAIL_IF(length == 0, "Empty cutscene resource name");
    char *text;
    MUST(Cp932_Decode(bytes, length, &text));
    memcpy(out, text, strlen(text) + 1);
    Mem_Free(text);
    return OK;
}

static void M_CompileBox(CUT_LOADER *const loader, CUT_COMMAND *const command)
{
    command->box = true;
    if (M_Peek(loader) == '-') {
        Reader_Skip(&loader->reader, 1);
        command->no_key = true;
    } else {
        command->values[0] = M_First(loader, 0);
    }
    loader->x = 80;
    loader->y = 320;
}

static void M_CompileAdvance(
    CUT_LOADER *const loader, CUT_COMMAND *const command)
{
    loader->x += 16;
    if (loader->x >= 560) {
        loader->y += 16;
        loader->x = 144;
        if (loader->y >= 384) {
            command->box = true;
            loader->x = 80;
            loader->y = 320;
        }
    }
}

static RESULT M_Opcode(CUT_LOADER *const loader, CUT_COMMAND *const command)
{
    const uint8_t op = M_Lower(Reader_ReadU8(&loader->reader));
    const uint8_t sub = M_Peek(loader);
    switch (op) {
    case 'n':
        loader->y += 16;
        loader->x = 80;
        command->kind = CUT_LINE;
        if (loader->y < 384) {
            break;
        }
        [[fallthrough]];
    case 's':
        command->kind = CUT_BOX;
        M_CompileBox(loader, command);
        break;
    case 'c':
        command->kind = CUT_COLOR;
        command->values[0] = M_First(loader, 15);
        break;
    case 'b':
        command->kind = CUT_WEIGHT;
        command->values[0] = M_First(loader, 2);
        break;
    case 'v':
        if (sub == 'p') {
            Reader_Skip(&loader->reader, 1);
            command->kind = CUT_PAGE;
            command->values[0] = M_First(loader, 0);
        } else {
            command->kind = CUT_INTERVAL;
            command->values[0] = M_First(loader, 1);
        }
        break;
    case 'w':
        if (M_Lower(sub) == 'i' || M_Lower(sub) == 'o') {
            Reader_Skip(&loader->reader, 1);
            command->kind = M_Lower(sub) == 'i' ? CUT_WHITE_IN : CUT_WHITE_OUT;
            command->values[0] = M_First(loader, 1);
        } else {
            command->box = true;
            loader->number_default = 64;
            if (M_Lower(sub) == 'm') {
                Reader_Skip(&loader->reader, 1);
                if (M_Peek(loader) == 'k') {
                    Reader_Skip(&loader->reader, 1);
                }
                command->kind = CUT_MEASURE;
                command->values[0] = M_Number(loader);
                command->values[1] = M_Second(loader);
            } else {
                if (M_Lower(sub) == 'k') {
                    Reader_Skip(&loader->reader, 1);
                }
                command->kind = CUT_DELAY;
                command->values[0] = M_Number(loader);
            }
        }
        break;
    case 't':
        command->kind = CUT_TONE;
        command->values[0] = M_First(loader, 100);
        break;
    case 'f':
        if (sub == 'i' || sub == 'o' || sub == 'm') {
            Reader_Skip(&loader->reader, 1);
            command->kind = sub == 'i' //
                ? CUT_BLACK_IN
                : sub == 'o' //
                    ? CUT_BLACK_OUT
                    : CUT_MUSIC_FADE;
            command->values[0] = M_First(loader, 1);
        }
        break;
    case 'g':
        if (sub == 'a') {
            Reader_Skip(&loader->reader, 1);
            command->kind = CUT_GAIJI;
            command->values[0] = M_First(loader, 0);
            M_CompileAdvance(loader, command);
        } else {
            command->kind = CUT_SHAKE;
            command->values[0] = M_First(loader, 8);
        }
        break;
    case 'k':
        command->kind = CUT_KEY;
        command->values[0] = M_First(loader, 0);
        break;
    case '@':
        command->kind = CUT_CLEAR;
        break;
    case 'p':
        if (sub == '=' || sub == '@' || sub == '-' || sub == 'p'
            || sub == ',') {
            Reader_Skip(&loader->reader, 1);
            command->kind = sub == '=' //
                ? CUT_PICTURE_SHOW_PALETTE
                : sub == '@' //
                    ? CUT_PICTURE_SHOW
                    : sub == '-' //
                        ? CUT_PICTURE_FREE
                        : sub == 'p' //
                            ? CUT_PICTURE_PALETTE
                            : CUT_PICTURE_LOAD;
            if (sub == ',') {
                MUST(M_Name(loader, command->name));
                char path[48];
                snprintf(path, sizeof(path), "op/%s", command->name);
                MUST(Pictures_Load(
                    loader->files, path, loader->allocator, &command->picture));
                FAIL_IF(
                    command->picture.width > VIDEO_WIDTH
                        || command->picture.height > VIDEO_HEIGHT,
                    "Cutscene picture exceeds 640 by 400: %s", path);
            }
        }
        break;
    case '=':
        loader->number_default = 4;
        if (sub == '=') {
            Reader_Skip(&loader->reader, 1);
            command->kind = CUT_QUARTER_MASKED;
            command->values[0] = M_Number(loader);
            loader->number_default = 1;
            command->values[1] = M_Second(loader);
        } else {
            command->kind = CUT_QUARTER;
            command->values[0] = M_Number(loader);
        }
        break;
    case 'm':
        if (sub == '$' || sub == '*' || sub == ',') {
            Reader_Skip(&loader->reader, 1);
            command->kind = sub == '$' //
                ? CUT_MUSIC_STOP
                : sub == '*' //
                    ? CUT_MUSIC_START
                    : CUT_MUSIC_LOAD;
            if (sub == ',') {
                MUST(M_Name(loader, command->name));
            }
        }
        break;
    case 'e':
        command->kind = CUT_EFFECT;
        command->values[0] = M_Number(loader);
        break;
    case '$':
        command->kind = CUT_STOP;
        break;
    }
    return Reader_Result(&loader->reader);
}

static RESULT M_Compile(CUT_LOADER *const loader, CUT_SCRIPT *const script)
{
    while (Reader_Remaining(&loader->reader) != 0) {
        CUT_COMMAND *const command = Array_AddOne(&script->commands);
        memset(command, 0, sizeof(*command));
        command->offset = (uint16_t)Reader_Tell(&loader->reader);
        const uint8_t value = Reader_ReadU8(&loader->reader);
        if (M_Separator(value)) {
            continue;
        }
        if (value == '\\') {
            MUST(M_Opcode(loader, command));
            if (command->kind == CUT_STOP) {
                return OK;
            }
        } else {
            const char unit[2] = {
                (char)value,
                (char)Reader_ReadU8(&loader->reader),
            };
            MUST(Reader_Result(&loader->reader));
            char *text;
            MUST(Cp932_Decode(unit, sizeof(unit), &text));
            const RESULT result = Fonts_LoadText(
                loader->font, text, loader->allocator, &command->text);
            Mem_Free(text);
            MUST(result);
            command->kind = CUT_TEXT;
            M_CompileAdvance(loader, command);
        }
    }
    return FAIL("Cutscene lacks a stop command");
}

static RESULT M_LoadScript(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, const char *const path,
    CUT_SCRIPT *const script)
{
    Array_Init(&script->commands, allocator);
    READER reader;
    MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
    SCRIPT_TEXT source;
    RESULT result = Scripts_LoadText(&reader, &g_HeapAllocator, &source);
    Reader_Close(&reader);
    MUST(result);
    char *bytes;
    result = Cp932_Encode(source.text, source.size, &bytes);
    Scripts_FreeText(&source, &g_HeapAllocator);
    MUST(result);
    const size_t size = strlen(bytes);
    if (size > 8192) {
        Mem_Free(bytes);
        return FAIL("Cutscene exceeds 8192 encoded bytes: %s", path);
    }
    CUT_LOADER loader = {
        .files = files,
        .font = font,
        .allocator = allocator,
        .x = 80,
        .y = 320,
    };
    Reader_OpenBuffer(&loader.reader, bytes, size, path);
    result = M_Compile(&loader, script);
    Reader_Close(&loader.reader);
    Mem_Free(bytes);
    return result;
}

static RESULT M_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, CUTSCENE_ASSETS *const out)
{
    CUTSCENE_DATA *const data = Allocator_AllocZ(allocator, sizeof(*data));
    out->data = data;
    for (size_t character = 0; character < CHARACTER_COUNT; character++) {
        for (size_t shot = 0; shot < SHOT_COUNT; shot++) {
            for (size_t ending = 0; ending < 2; ending++) {
                char path[32];
                snprintf(
                    path, sizeof(path), "op/_ED%zu%zu%zu.TXT", character, shot,
                    ending);
                MUST(M_LoadScript(
                    files, font, allocator, path,
                    &data->scripts[character][shot][ending]));
            }
        }
    }
    return OK;
}

RESULT CutsceneAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, CUTSCENE_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    const RESULT result = M_Load(files, font, allocator, out);
    if (!IS_OK(result)) {
        CutsceneAssets_Free(out, allocator);
    }
    return result;
}

void CutsceneAssets_Free(
    CUTSCENE_ASSETS *const assets, const ALLOCATOR *const allocator)
{
    CUTSCENE_DATA *const data = (CUTSCENE_DATA *)assets->data;
    if (data != nullptr) {
        for (size_t character = 0; character < CHARACTER_COUNT; character++) {
            for (size_t shot = 0; shot < SHOT_COUNT; shot++) {
                for (size_t ending = 0; ending < 2; ending++) {
                    CUT_COMMANDS *const commands =
                        &data->scripts[character][shot][ending].commands;
                    for (int32_t i = 0; i < commands->count; i++) {
                        Fonts_FreeText(&commands->items[i].text, allocator);
                        Pictures_Free(&commands->items[i].picture, allocator);
                    }
                    Array_Free(commands);
                }
            }
        }
        Allocator_Free(allocator, data, sizeof(*data));
    }
    memset(assets, 0, sizeof(*assets));
}
