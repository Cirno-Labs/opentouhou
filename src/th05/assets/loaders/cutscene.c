#include "th05/assets/loaders/cutscene.h"

#include "th05/display/video.h"

#include "core/base/array.h"
#include "core/base/cp932.h"
#include "core/text/text_overlay.h"
#include "pc98/zun/glyphs.h"
#include "pc98/zun/text_runs.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#define M_KEY_SIZE 32
// The text box: its left edge and the indent of a wrapped line, the right
// edge that wraps, its top and the row past its bottom, and the step of a
// glyph and a line.
#define M_TEXT_LEFT 80
#define M_TEXT_INDENT 144
#define M_TEXT_RIGHT 560
#define M_TEXT_TOP 320
#define M_TEXT_BOTTOM 384
#define M_TEXT_STEP 16

// Compiles the ending scripts into commands, tracking the text cursor to
// mark the text box flips that a full box forces.

typedef struct {
    READER reader;
    VFS *files;
    const TEXT_FONT *font;
    const ALLOCATOR *allocator;
    uint16_t number_default;
    int16_t x;
    int16_t y;
    uint8_t colors;
    // The script's text runs, keyed by number for its overlay.
    TEXT_RUNS runs;
} CUT_LOADER;

// Where the characters of a run's overlay text compile to.
typedef struct {
    CUT_LOADER *loader;
    CUT_SCRIPT *script;
    uint16_t offset;
} M_OVERRIDE;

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

// Starts a new box at its top left.
static void M_ResetBox(CUT_LOADER *const loader, CUT_COMMAND *const command)
{
    command->box = true;
    loader->x = M_TEXT_LEFT;
    loader->y = M_TEXT_TOP;
}

static void M_CompileBox(CUT_LOADER *const loader, CUT_COMMAND *const command)
{
    if (M_Peek(loader) == '-') {
        Reader_Skip(&loader->reader, 1);
        command->no_key = true;
    } else {
        command->values[0] = M_First(loader, 0);
    }
    M_ResetBox(loader, command);
}

static void M_CompileAdvance(
    CUT_LOADER *const loader, CUT_COMMAND *const command)
{
    loader->x += M_TEXT_STEP;
    if (loader->x >= M_TEXT_RIGHT) {
        loader->y += M_TEXT_STEP;
        loader->x = M_TEXT_INDENT;
        if (loader->y >= M_TEXT_BOTTOM) {
            M_ResetBox(loader, command);
        }
    }
}

// Compiles a line break, and tells whether it passed the last row.
static bool M_CompileLine(CUT_LOADER *const loader, CUT_COMMAND *const command)
{
    loader->y += M_TEXT_STEP;
    loader->x = M_TEXT_LEFT;
    command->kind = CUT_LINE;
    return loader->y >= M_TEXT_BOTTOM;
}

// Compiles a line break that the overlay adds. Past the last row it flips
// the box, as "\\n" does in this game, with no key code.
static void M_CompileAddedLine(
    CUT_LOADER *const loader, CUT_COMMAND *const command)
{
    if (M_CompileLine(loader, command)) {
        M_ResetBox(loader, command);
    }
}

// Compiles a character of a run's overlay text: a glyph command, or a
// line break for "\n". The glyphs carry no code, so the color map leaves
// them alone.
static RESULT M_CompileOverride(
    void *const user, const char *const text, const size_t size)
{
    const M_OVERRIDE *const override = user;
    CUT_LOADER *const loader = override->loader;
    CUT_COMMAND *const command = Array_AddOne(&override->script->commands);
    memset(command, 0, sizeof(*command));
    command->offset = override->offset;
    if (text[0] == '\n') {
        M_CompileAddedLine(loader, command);
        return OK;
    }
    char character[8] = {};
    memcpy(character, text, size < 8 ? size : 7);
    MUST(FontAssets_LoadText(
        loader->font, character, loader->allocator, &command->text));
    command->kind = CUT_TEXT;
    M_CompileAdvance(loader, command);
    return OK;
}

// Tells whether command ends a text run: a line break, a page, a box end
// or the stop.
static bool M_EndsRun(const CUT_COMMAND *const command)
{
    switch (command->kind) {
    case CUT_LINE:
    case CUT_PAGE:
    case CUT_CLEAR:
    case CUT_STOP:
        return true;
    default:
        return command->box;
    }
}

static RESULT M_Opcode(CUT_LOADER *const loader, CUT_COMMAND *const command)
{
    const uint8_t op = M_Lower(Reader_ReadU8(&loader->reader));
    const uint8_t sub = M_Peek(loader);
    switch (op) {
    case 'n':
        if (M_CompileLine(loader, command)) {
            M_CompileBox(loader, command);
        }
        break;
    case 's':
        command->kind = CUT_BOX;
        M_CompileBox(loader, command);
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
    M_CompileAdvance(loader, command);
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
            if (M_EndsRun(command)) {
                TextRuns_End(&loader->runs);
            }
            if (command->kind == CUT_STOP) {
                return OK;
            }
        } else if (value == '@') {
            command->kind = CUT_GAIJI;
            command->values[0] = M_InlineGaiji(loader);
            M_CompileAdvance(loader, command);
        } else {
            if (TextRuns_AtStart(&loader->runs)) {
                char key[M_KEY_SIZE];
                snprintf(key, sizeof(key), "%" PRId32, loader->runs.ended);
                M_OVERRIDE override = { loader, script, command->offset };
                MUST(TextRuns_Begin(
                    &loader->runs, key, M_CompileOverride, &override));
            }
            if (loader->runs.replacing) {
                Reader_Skip(&loader->reader, 1);
                MUST(Reader_Result(&loader->reader));
                continue;
            }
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
    TEXT_OVERLAY *overlay = nullptr;
    result = TextOverlay_Load(files, path, &g_HeapAllocator, &overlay);
    if (!IS_OK(result)) {
        Mem_Free(bytes);
        return result;
    }
    CUT_LOADER loader = {
        .files = files,
        .font = font,
        .allocator = allocator,
        .x = M_TEXT_LEFT,
        .y = M_TEXT_TOP,
    };
    TextRuns_Init(&loader.runs, overlay);
    Reader_OpenBuffer(&loader.reader, bytes, size, path);
    result = M_Compile(&loader, script);
    Reader_Close(&loader.reader);
    TextOverlay_Free(overlay);
    Mem_Free(bytes);
    return result;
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
