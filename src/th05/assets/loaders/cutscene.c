#include "th05/assets/loaders/cutscene.h"

#include "th05/display/video.h"

#include "core/base/array.h"
#include "core/base/cp932.h"
#include "pc98/translator/pi.h"
#include "pc98/zun/glyphs.h"

#include <stdio.h>
#include <string.h>

// Compiles the ending scripts into commands, tracking the text cursor to
// mark the text box flips that a full box forces.

// Holds where the next glyph of a cutscene box goes, in pixels.
typedef struct {
    int16_t x;
    int16_t y;
} M_PEN;

typedef struct {
    READER reader;
    VFS *files;
    const TEXT_FONT *font;
    const ALLOCATOR *allocator;
    uint16_t number_default;
    M_PEN pen;
    uint8_t colors;
} CUT_LOADER;

static const M_PEN m_BoxStart = { .x = CUT_BOX_LEFT, .y = CUT_BOX_TOP };

static const TEXT_GLYPH m_WideCell = { .advance = 16 };

// Moves pen past command as the cutscene draws it. A glyph moves to the
// next row at the right edge, or when the word that follows it, word
// pixels wide, does not fit before the edge. A glyph or a line break past
// the last line of the box opens a new box.
static void M_MovePenBefore(
    M_PEN *const pen, CUT_COMMAND *const command, const int32_t word)
{
    if (command->kind == CUT_TEXT || command->kind == CUT_GAIJI) {
        const TEXT_GLYPH *const cell = CutsceneAssets_GetCell(command);
        command->box = false;
        pen->x += cell->advance;
        const bool wrap = Glyphs_ShouldWrapAfter(
            cell, pen->x, word, CUT_NAME_LEFT, CUT_BOX_RIGHT);
        if (pen->x >= CUT_BOX_RIGHT || wrap) {
            pen->y += 16;
            pen->x = CUT_NAME_LEFT;
        }
    } else if (command->kind == CUT_LINE) {
        command->box = false;
        pen->y += 16;
        pen->x = CUT_BOX_LEFT;
    }
    if (pen->y >= CUT_BOX_BOTTOM || command->kind == CUT_BOX) {
        command->box = true;
        *pen = m_BoxStart;
    }
}

// Moves pen past command while the script is still loading, before the
// words that follow it are known: a glyph moves to the next row only at the
// right edge. CutsceneAssets_LayOut lays out the words once the script is
// whole.
static void M_MovePen(M_PEN *const pen, CUT_COMMAND *const command)
{
    M_MovePenBefore(pen, command, 0);
}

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
    if (M_Peek(loader) == '-') {
        Reader_Skip(&loader->reader, 1);
        command->no_key = true;
    } else {
        command->values[0] = M_First(loader, 0);
    }
}

static RESULT M_Opcode(CUT_LOADER *const loader, CUT_COMMAND *const command)
{
    const uint8_t op = M_Lower(Reader_ReadU8(&loader->reader));
    const uint8_t sub = M_Peek(loader);
    switch (op) {
    case 'n':
        command->kind = CUT_LINE;
        M_MovePen(&loader->pen, command);
        if (command->box) {
            M_CompileBox(loader, command);
        }
        break;
    case 's':
        command->kind = CUT_BOX;
        M_CompileBox(loader, command);
        M_MovePen(&loader->pen, command);
        break;
    case 'c':
        if (sub == '=') {
            Reader_Skip(&loader->reader, 1);
            const uint8_t high = Reader_ReadU8(&loader->reader);
            const uint8_t low = Reader_ReadU8(&loader->reader);
            Reader_Skip(&loader->reader, 1);
            FAIL_IF(
                ++loader->colors > 8, "Cutscene color map overflows at byte %u",
                command->offset);
            command->kind = CUT_COLOR_MAP;
            command->code = (uint16_t)(high << 8 | low);
        } else {
            command->kind = CUT_COLOR;
        }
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
            command->values[0] = M_First(loader, 2);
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
        command->kind = CUT_SHAKE;
        command->values[0] = M_First(loader, 8);
        break;
    case 'k':
        command->kind = CUT_KEY;
        command->box = true;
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
                MUST(Pi_LoadFile(
                    loader->files, path, loader->allocator, &command->picture));
                TranslatorPi_Edits(path, &command->picture);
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

static uint16_t M_InlineGaiji(CUT_LOADER *const loader)
{
    const uint8_t value = M_Lower(M_Peek(loader));
    switch (value) {
    case 't':
        Reader_Skip(&loader->reader, 1);
        return 9;
    case 'h':
        Reader_Skip(&loader->reader, 1);
        return 6;
    case '?':
        Reader_Skip(&loader->reader, 1);
        return 8;
    case '!':
        Reader_Skip(&loader->reader, 1);
        switch (M_Peek(loader)) {
        case '!':
            Reader_Skip(&loader->reader, 1);
            return 10;
        case '?':
            Reader_Skip(&loader->reader, 1);
            return 11;
        default:
            return 7;
        }
    default:
        return M_First(loader, 3);
    }
}

static RESULT M_CompileText(
    CUT_LOADER *const loader, const uint8_t first, CUT_COMMAND *const command)
{
    const char unit[2] = {
        (char)first,
        (char)Reader_ReadU8(&loader->reader),
    };
    MUST(Reader_Result(&loader->reader));
    char *text;
    MUST(Cp932_Decode(unit, sizeof(unit), &text));
    const RESULT result = FontAssets_LoadText(
        loader->font, text, loader->allocator, &command->text);
    Mem_Free(text);
    MUST(result);
    command->kind = CUT_TEXT;
    command->code = (uint16_t)((uint8_t)unit[0] << 8 | (uint8_t)unit[1]);
    M_MovePen(&loader->pen, command);
    return OK;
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
        } else if (value == '@') {
            command->kind = CUT_GAIJI;
            command->values[0] = M_InlineGaiji(loader);
            M_MovePen(&loader->pen, command);
        } else {
            MUST(M_CompileText(loader, value, command));
        }
    }
    return FAIL("Cutscene lacks a stop command");
}

static RESULT M_LoadScript(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, const char *const path,
    CUT_SCRIPT *const script)
{
    Array_Create(&script->commands, allocator);
    READER reader;
    MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
    const size_t size = Reader_Size(&reader);
    if (size > 8192) {
        Reader_Close(&reader);
        return FAIL("Cutscene exceeds 8192 bytes: %s", path);
    }
    uint8_t *const bytes = Reader_ReadAlloc(&reader, size, &g_HeapAllocator);
    RESULT result = Reader_Result(&reader);
    Reader_Close(&reader);
    if (!IS_OK(result)) {
        Mem_Free(bytes);
        return result;
    }
    CUT_LOADER loader = {
        .files = files,
        .font = font,
        .allocator = allocator,
        .pen = m_BoxStart,
    };
    Reader_OpenBuffer(&loader.reader, bytes, size, path);
    result = M_Compile(&loader, script);
    Reader_Close(&loader.reader);
    Mem_Free(bytes);
    return result;
}

int32_t CutsceneAssets_GetWordWidth(
    const CUT_SCRIPT *const script, const int32_t first)
{
    int32_t width = 0;
    for (int32_t i = first; i < script->commands.count; i++) {
        const CUT_COMMAND *const command = &script->commands.items[i];
        const CUT_COMMAND_KIND kind = command->kind;
        if (kind == CUT_TEXT) {
            if (!Glyphs_ExtendWord(&width, CutsceneAssets_GetCell(command))) {
                break;
            }
        } else if (
            kind != CUT_SKIP && kind != CUT_COLOR && kind != CUT_COLOR_MAP
            && kind != CUT_DELAY) {
            break;
        }
    }
    return width;
}

const TEXT_GLYPH *CutsceneAssets_GetCell(const CUT_COMMAND *const command)
{
    const bool single = command->kind == CUT_TEXT && command->text.count == 1;
    return single ? &command->text.glyphs[0] : &m_WideCell;
}

void CutsceneAssets_LayOut(CUT_SCRIPT *const script)
{
    M_PEN pen = m_BoxStart;
    for (int32_t i = 0; i < script->commands.count; i++) {
        const int32_t word = CutsceneAssets_GetWordWidth(script, i + 1);
        M_MovePenBefore(&pen, &script->commands.items[i], word);
    }
}

RESULT CutsceneAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, CUTSCENE_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    for (size_t ending = 0; ending < CUT_ENDING_COUNT; ending++) {
        for (size_t character = 0; character < CHARACTER_COUNT; character++) {
            char path[32];
            snprintf(path, sizeof(path), "op/_ED%zu%zu.TXT", ending, character);
            MUST(M_LoadScript(
                files, font, allocator, path,
                &out->scripts[ending][character]));
        }
    }
    return OK;
}
