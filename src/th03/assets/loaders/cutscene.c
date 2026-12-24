#include "th03/assets/loaders/cutscene.h"

#include "th03/assets/loaders/pictures.h"
#include "th03/session.h"

#include "core/base/array.h"
#include "core/base/cp932.h"
#include "core/base/string.h"
#include "core/text/text_overlay.h"
#include "pc98/zun/glyphs.h"
#include "pc98/zun/text_runs.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#define M_KEY_SIZE 32

typedef struct {
    char name[13];
    PI_IMAGE *image;
} CUTSCENE_PICTURE;

typedef ARRAY(CUTSCENE_PICTURE) PICTURE_ARRAY;
typedef ARRAY(CUTSCENE_COMMAND) COMMAND_ARRAY;

typedef struct {
    READER *reader;
    VFS *files;
    const TEXT_FONT *font;
    const TEXT_GLYPH *gaiji;
    const ALLOCATOR *allocator;
    PICTURE_ARRAY *pictures;
    uint16_t number_default;
    bool carry;
    // The script's text runs, keyed by number for its overlay.
    TEXT_RUNS runs;
} SCRIPT_LOADER;

// Where the characters of a run's overlay text compile to.
typedef struct {
    SCRIPT_LOADER *loader;
    COMMAND_ARRAY *commands;
} M_OVERRIDE;

static uint8_t M_Peek(READER *const reader)
{
    if (Reader_Remaining(reader) == 0) {
        return 0;
    }
    const size_t position = Reader_Tell(reader);
    const uint8_t value = Reader_ReadU8(reader);
    Reader_Seek(reader, position);
    return value;
}

static bool M_Digit(const uint8_t value)
{
    return value >= '0' && value <= '9';
}

static uint16_t M_Number(SCRIPT_LOADER *const loader)
{
    uint16_t value = 0;
    uint8_t digits = 0;
    while (digits < 3 && M_Digit(M_Peek(loader->reader))) {
        value = value * 10 + Reader_ReadU8(loader->reader) - '0';
        digits++;
    }
    loader->carry = digits >= 2;
    return digits == 0 ? loader->number_default : value;
}

static uint16_t M_First(SCRIPT_LOADER *const loader, const uint16_t fallback)
{
    loader->number_default = fallback;
    return M_Number(loader);
}

static uint16_t M_Second(SCRIPT_LOADER *const loader)
{
    if (M_Peek(loader->reader) != ',') {
        return loader->number_default;
    }
    Reader_Skip(loader->reader, 1);
    return M_Number(loader);
}

static RESULT M_Filename(READER *const reader, char out[13])
{
    size_t length = 0;
    while (length < 12) {
        const uint8_t value = Reader_ReadU8(reader);
        MUST(Reader_Result(reader));
        if (value <= 32 || value == 127) {
            break;
        }
        FAIL_IF(value >= 128, "Invalid cutscene resource name");
        out[length++] = (char)value;
    }
    out[length] = '\0';
    FAIL_IF(length == 0, "Empty cutscene resource name");
    return OK;
}

static RESULT M_Picture(SCRIPT_LOADER *const loader, const PI_IMAGE **const out)
{
    char name[13];
    MUST(M_Filename(loader->reader, name));
    for (int32_t i = 0; i < loader->pictures->count; i++) {
        const CUTSCENE_PICTURE *const picture = &loader->pictures->items[i];
        if (Str_EqualIgnoreCase(picture->name, name)) {
            *out = picture->image;
            return OK;
        }
    }
    CUTSCENE_PICTURE picture = {};
    memcpy(picture.name, name, strlen(name) + 1);
    picture.image = Allocator_AllocZ(loader->allocator, sizeof(*picture.image));
    MUST(Pictures_Load(loader->files, name, loader->allocator, picture.image));
    FAIL_IF(
        picture.image->width != 640 || picture.image->height != 400,
        "Invalid cutscene picture geometry: %s", name);
    Array_Append(loader->pictures, picture);
    *out = picture.image;
    return OK;
}

static uint8_t M_Lower(const uint8_t value)
{
    return value >= 'A' && value <= 'Z' ? value + 'a' - 'A' : value;
}

static RESULT M_LoadCommand(
    SCRIPT_LOADER *const loader, CUTSCENE_COMMAND *const op)
{
    READER *const reader = loader->reader;
    const uint8_t command = M_Lower(Reader_ReadU8(reader));
    switch (command) {
    case 'n':
        op->kind = CUTSCENE_LINE;
        break;
    case 's':
        if (M_Peek(reader) == '-') {
            Reader_Skip(reader, 1);
            op->kind = CUTSCENE_CLEAR_TEXT;
        } else {
            op->kind = CUTSCENE_PAGE;
            op->value = M_First(loader, 0);
        }
        break;
    case 'c':
        op->kind = CUTSCENE_COLOR;
        op->value = M_First(loader, 15);
        break;
    case 'b':
        op->kind = CUTSCENE_WEIGHT;
        op->value = M_First(loader, 2);
        break;
    case 'w': {
        const uint8_t kind = M_Lower(M_Peek(reader));
        if (kind == 'i' || kind == 'o') {
            Reader_Skip(reader, 1);
            op->kind = kind == 'i' ? CUTSCENE_WHITE_IN : CUTSCENE_WHITE_OUT;
            op->value = M_First(loader, 1);
            break;
        }
        bool key = kind == 'k';
        if (kind == 'm') {
            Reader_Skip(reader, 1);
            key = M_Peek(reader) == 'k';
        }
        if (key) {
            Reader_Skip(reader, 1);
        }
        op->value = M_First(loader, 64);
        if (kind == 'm') {
            op->kind = key ? CUTSCENE_MEASURE_OK : CUTSCENE_MEASURE;
            op->second = M_Second(loader);
        } else {
            op->kind = key ? CUTSCENE_WAIT_OK : CUTSCENE_DELAY;
        }
        break;
    }
    case 'v':
        if (M_Peek(reader) == 'p') {
            Reader_Skip(reader, 1);
            op->kind = CUTSCENE_SHOW_PAGE;
            op->value = M_First(loader, 0);
        } else {
            op->kind = CUTSCENE_INTERVAL;
            op->value = M_First(loader, 1);
        }
        break;
    case 't':
        op->kind = CUTSCENE_TONE;
        op->value = M_First(loader, 100);
        break;
    case 'f': {
        const uint8_t kind = Reader_ReadU8(reader);
        FAIL_IF(
            kind != 'i' && kind != 'o' && kind != 'm', "Invalid cutscene fade");
        op->kind = kind == 'm' //
            ? CUTSCENE_MUSIC_FADE
            : kind == 'i' //
                ? CUTSCENE_BLACK_IN
                : CUTSCENE_BLACK_OUT;
        op->value = M_First(loader, 1);
        break;
    }
    case 'g':
        if (M_Peek(reader) == 'a') {
            Reader_Skip(reader, 1);
            const uint16_t id = M_First(loader, 0);
            const uint16_t back = (uint16_t)(id - 1 + loader->carry);
            FAIL_IF(id >= 256 || back >= 256, "Invalid cutscene gaiji");
            op->kind = CUTSCENE_GAIJI;
            op->data.gaiji[0] = &loader->gaiji[id];
            op->data.gaiji[1] = &loader->gaiji[back];
        } else {
            op->kind = CUTSCENE_SHAKE;
            op->value = M_First(loader, 8);
        }
        break;
    case 'k':
        op->kind = CUTSCENE_KEY;
        M_First(loader, 0);
        break;
    case '@':
        op->kind = CUTSCENE_CLEAR;
        break;
    case 'p': {
        const uint8_t kind = Reader_ReadU8(reader);
        switch (kind) {
        case ',':
            op->kind = CUTSCENE_PICTURE_SELECT;
            MUST(M_Picture(loader, &op->data.picture));
            break;
        case '=':
            op->kind = CUTSCENE_PICTURE_SHOW;
            break;
        case '@':
            op->kind = CUTSCENE_PICTURE_KEEP_PALETTE;
            break;
        case '-':
            op->kind = CUTSCENE_PICTURE_RELEASE;
            break;
        case 'p':
            op->kind = CUTSCENE_PICTURE_PALETTE;
            break;
        default:
            return FAIL("Invalid cutscene picture command");
        }
        break;
    }
    case '=':
        if (M_Peek(reader) == '=') {
            Reader_Skip(reader, 1);
            op->kind = CUTSCENE_MASKED_QUARTER;
            op->value = M_First(loader, 4);
            loader->number_default = 1;
            op->second = M_Second(loader);
            FAIL_IF(op->value >= 4, "Invalid masked cutscene quarter");
        } else {
            op->kind = CUTSCENE_QUARTER;
            op->value = M_First(loader, 4);
        }
        break;
    case 'm': {
        const uint8_t kind = Reader_ReadU8(reader);
        if (kind == ',') {
            char path[13];
            MUST(M_Filename(reader, path));
            op->kind = CUTSCENE_MUSIC_SWITCH;
            MUST(Data_FindMusic(path, &op->data.song));
        } else {
            FAIL_IF(
                kind != '$' && kind != '*', "Invalid cutscene music command");
            op->kind = kind == '$' ? CUTSCENE_MUSIC_STOP : CUTSCENE_MUSIC_START;
        }
        break;
    }
    case 'e':
        op->kind = CUTSCENE_EFFECT;
        op->value = M_Number(loader);
        break;
    case '$':
        op->kind = CUTSCENE_END;
        break;
    default:
        return FAIL("Unknown cutscene command: %c", command);
    }
    return Reader_Result(reader);
}

// Compiles a character of a run's overlay text: a glyph command, or a
// line break for "\n".
static RESULT M_CompileOverride(
    void *const user, const char *const text, const size_t size)
{
    const M_OVERRIDE *const override = user;
    CUTSCENE_COMMAND command = { .kind = CUTSCENE_LINE };
    if (text[0] != '\n') {
        char character[8] = {};
        memcpy(character, text, size < 8 ? size : 7);
        command.kind = CUTSCENE_GLYPH;
        MUST(FontAssets_LoadGlyph(
            override->loader->font, character, &command.data.glyph));
    }
    Array_Append(override->commands, command);
    return OK;
}

// Tells whether kind ends a text run: a line break, a page, a clear or
// the stop.
static bool M_EndsRun(const CUTSCENE_COMMAND_KIND kind)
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

static RESULT M_Parse(
    SCRIPT_LOADER *const loader, COMMAND_ARRAY *const commands)
{
    READER *const reader = loader->reader;
    while (Reader_Remaining(reader) != 0) {
        const uint8_t value = Reader_ReadU8(reader);
        MUST(Reader_Result(reader));
        if (value <= 32 || value == 127) {
            continue;
        }
        CUTSCENE_COMMAND command = {};
        if (value == '\\') {
            MUST(M_LoadCommand(loader, &command));
            if (M_EndsRun(command.kind)) {
                TextRuns_End(&loader->runs);
            }
        } else {
            const char bytes[2] = { (char)value, (char)Reader_ReadU8(reader) };
            MUST(Reader_Result(reader));
            if (TextRuns_AtStart(&loader->runs)) {
                char key[M_KEY_SIZE];
                snprintf(key, sizeof(key), "%" PRId32, loader->runs.ended);
                M_OVERRIDE override = { loader, commands };
                MUST(TextRuns_Begin(
                    &loader->runs, key, M_CompileOverride, &override));
            }
            if (loader->runs.replacing) {
                continue;
            }
            char *text;
            MUST(Cp932_Decode(bytes, sizeof(bytes), &text));
            command.kind = CUTSCENE_GLYPH;
            const RESULT result =
                FontAssets_LoadGlyph(loader->font, text, &command.data.glyph);
            Mem_Free(text);
            MUST(result);
        }
        Array_Append(commands, command);
        if (command.kind == CUTSCENE_END) {
            return OK;
        }
    }
    return FAIL("Missing cutscene stop command");
}

static RESULT M_LoadScript(
    SCRIPT_LOADER *const loader, const char *const path,
    CUTSCENE_SCRIPT *const out)
{
    READER reader;
    MUST(Vfs_Open(loader->files, path, VFS_IN_MEMORY, &reader));
    TEXT_OVERLAY *overlay = nullptr;
    RESULT result =
        TextOverlay_Load(loader->files, path, &g_HeapAllocator, &overlay);
    if (!IS_OK(result)) {
        Reader_Close(&reader);
        return result;
    }
    loader->reader = &reader;
    loader->number_default = 0;
    TextRuns_Init(&loader->runs, overlay);
    COMMAND_ARRAY commands;
    Array_Create(&commands, &g_HeapAllocator);
    result = M_Parse(loader, &commands);
    TextOverlay_Free(overlay);
    TextRuns_Init(&loader->runs, nullptr);
    if (IS_OK(result)) {
        CUTSCENE_COMMAND *const storage = Allocator_Alloc(
            loader->allocator, commands.count * sizeof(*storage));
        memcpy(storage, commands.items, commands.count * sizeof(*storage));
        out->commands = storage;
        out->count = commands.count;
    }
    Array_Free(&commands);
    Reader_Close(&reader);
    return Result_Prefix(result, "%s", path);
}

static RESULT M_LoadAll(SCRIPT_LOADER *const loader, CUTSCENE_ASSETS *const out)
{
    for (size_t character = 0; character < CHARACTER_COUNT; character++) {
        char path[16];
        for (size_t part = 0; part < 2; part++) {
            snprintf(path, sizeof(path), "@%02zuDM%zu.TXT", character, part);
            MUST(M_LoadScript(loader, path, &out->dialogue[character][part]));
        }
        snprintf(path, sizeof(path), "@%02zuED.TXT", character);
        MUST(M_LoadScript(loader, path, &out->endings[character]));
    }
    return M_LoadScript(loader, "@99ED.TXT", &out->bonus);
}

RESULT CutsceneAssets_Load(
    VFS *const files, const TEXT_FONT *const font, const TEXT_GLYPH gaiji[256],
    const ALLOCATOR *const allocator, CUTSCENE_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    PICTURE_ARRAY pictures;
    Array_Create(&pictures, &g_HeapAllocator);
    SCRIPT_LOADER loader = {
        .files = files,
        .font = font,
        .gaiji = gaiji,
        .allocator = allocator,
        .pictures = &pictures,
    };
    const RESULT result = M_LoadAll(&loader, out);
    Array_Free(&pictures);
    return result;
}
