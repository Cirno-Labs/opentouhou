#include "stg/translator/anm.h"

#include "core/base/array.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/io/reader.h"
#include "core/text/translation.h"
#include "core/toml.h"
#include "stg/anm_image.h"

#include <limits.h>
#include <math.h>
#include <string.h>

#define M_HEADER_SIZE 64
#define M_SPRITE_COUNT 0
#define M_SCRIPT_COUNT 4
#define M_WIDTH 12
#define M_HEIGHT 16
#define M_COLOR_KEY 24
#define M_NAME_OFFSET 28
#define M_ALPHA_OFFSET 36
#define M_VERSION 40
#define M_IMAGE_OFFSET 48
#define M_HAS_IMAGE 52
#define M_NEXT_OFFSET 56
#define M_V7_WIDTH 10
#define M_V7_HEIGHT 12
#define M_V7_FORMAT 14
#define M_V7_NAME_OFFSET 16
#define M_V7_IMAGE_OFFSET 28
#define M_V7_HAS_IMAGE 32
#define M_V7_NEXT_OFFSET 36
#define M_THTX_HEADER_SIZE 16
#define M_THTX_BGRA8 1
#define M_V0_END 0
#define M_V0_KEEP 15
#define M_END 0xffff
#define M_MAX_ARGS 64

typedef ARRAY(uint32_t) M_WORDS;
typedef ARRAY(uint8_t) M_BYTES;

typedef struct {
    const char *source;
    int32_t line;
} M_WHERE;

typedef struct {
    int32_t sprite;
    float rect[4];
    int32_t given;
    M_WHERE where;
} M_SPRITE_EDIT;

// The fields that an instruction edit names; the others keep the
// instruction's own.
enum {
    M_TIME = 1,
    M_OPCODE = 2,
    M_MASK = 4,
    M_ARGS = 8,
};

typedef struct {
    int32_t script;
    int32_t instr;
    bool deleted;
    uint32_t given;
    int32_t time;
    int32_t opcode;
    int32_t mask;
    M_WORDS args;
    M_WHERE where;
} M_INSTR_EDIT;

typedef struct {
    int32_t entry;
    int32_t width;
    int32_t height;
    const char *path;
    M_WHERE where;
} M_IMAGE_EDIT;

// A picture laid over an entry's image with its top left corner at x, y.
typedef struct {
    int32_t entry;
    int32_t piece;
    int32_t x;
    int32_t y;
    const char *path;
    M_WHERE where;
} M_PIECE_EDIT;

struct TRANSLATOR_ANM {
    ARRAY(M_SPRITE_EDIT) sprites;
    ARRAY(M_INSTR_EDIT) instrs;
    ARRAY(M_IMAGE_EDIT) images;
    ARRAY(M_PIECE_EDIT) pieces;
    ARRAY(char *) strings;
};

typedef struct {
    size_t base;
    size_t size;
    uint32_t sprite_count;
    uint32_t script_count;
    int32_t first_sprite;
    int32_t first_script;
    bool version7;
} M_ENTRY;

typedef ARRAY(M_ENTRY) M_ENTRIES;

typedef struct {
    size_t start;
    size_t size;
} M_SPAN;

typedef ARRAY(M_SPAN) M_SPANS;

static void M_Warn(const M_WHERE where, const char *const what)
{
    LOG_WARNING(
        "%s, line %d: edit skipped: %s", where.source, where.line, what);
}

static const char *M_Keep(TRANSLATOR_ANM *const edit, const char *const text)
{
    char *const copy = Str_Dup(text);
    Array_Append(&edit->strings, copy);
    return copy;
}

TRANSLATOR_ANM *TranslatorAnm_Create(void)
{
    TRANSLATOR_ANM *const edit = Mem_Alloc(sizeof(TRANSLATOR_ANM));
    Array_Create(&edit->sprites, &g_HeapAllocator);
    Array_Create(&edit->instrs, &g_HeapAllocator);
    Array_Create(&edit->images, &g_HeapAllocator);
    Array_Create(&edit->pieces, &g_HeapAllocator);
    Array_Create(&edit->strings, &g_HeapAllocator);
    return edit;
}

void TranslatorAnm_Free(TRANSLATOR_ANM *const edit)
{
    if (edit == nullptr) {
        return;
    }
    for (int32_t i = 0; i < edit->instrs.count; i++) {
        Array_Free(&edit->instrs.items[i].args);
    }
    for (int32_t i = 0; i < edit->strings.count; i++) {
        Mem_Free(edit->strings.items[i]);
    }
    Array_Free(&edit->sprites);
    Array_Free(&edit->instrs);
    Array_Free(&edit->images);
    Array_Free(&edit->pieces);
    Array_Free(&edit->strings);
    Mem_Free(edit);
}

bool TranslatorAnm_IsEmpty(const TRANSLATOR_ANM *const edit)
{
    return edit->sprites.count == 0 && edit->instrs.count == 0
        && edit->images.count == 0 && edit->pieces.count == 0;
}

static bool M_ToFloat(const TOML_VALUE *const value, float *const out)
{
    if (value->type == TOML_FLOAT) {
        *out = (float)value->floating;
        return true;
    }
    if (value->type == TOML_INTEGER) {
        *out = (float)value->integer;
        return true;
    }
    return false;
}

static bool M_ToInt(const TOML_VALUE *const value, int32_t *const out)
{
    if (value->type != TOML_INTEGER || value->integer < INT32_MIN
        || value->integer > INT32_MAX) {
        return false;
    }
    *out = (int32_t)value->integer;
    return true;
}

static bool M_ToWord(const TOML_VALUE *const value, uint32_t *const out)
{
    if (value->type == TOML_FLOAT) {
        const float number = (float)value->floating;
        memcpy(out, &number, sizeof(*out));
        return true;
    }
    if (value->type != TOML_INTEGER || value->integer < INT32_MIN
        || value->integer > UINT32_MAX) {
        return false;
    }
    *out = (uint32_t)value->integer;
    return true;
}

static M_SPRITE_EDIT *M_FindSprite(
    const TRANSLATOR_ANM *const edit, const int32_t sprite)
{
    for (int32_t i = 0; i < edit->sprites.count; i++) {
        if (edit->sprites.items[i].sprite == sprite) {
            return &edit->sprites.items[i];
        }
    }
    return nullptr;
}

static M_INSTR_EDIT *M_FindInstr(
    const TRANSLATOR_ANM *const edit, const int32_t script, const int32_t instr)
{
    for (int32_t i = 0; i < edit->instrs.count; i++) {
        M_INSTR_EDIT *const found = &edit->instrs.items[i];
        if (found->script == script && found->instr == instr) {
            return found;
        }
    }
    return nullptr;
}

static M_IMAGE_EDIT *M_FindImage(
    const TRANSLATOR_ANM *const edit, const int32_t entry)
{
    for (int32_t i = 0; i < edit->images.count; i++) {
        if (edit->images.items[i].entry == entry) {
            return &edit->images.items[i];
        }
    }
    return nullptr;
}

static M_PIECE_EDIT *M_FindPiece(
    const TRANSLATOR_ANM *const edit, const int32_t *const numbers)
{
    for (int32_t i = 0; i < edit->pieces.count; i++) {
        M_PIECE_EDIT *const found = &edit->pieces.items[i];
        if (found->entry == numbers[0] && found->piece == numbers[1]) {
            return found;
        }
    }
    return nullptr;
}

static void M_ReadSprite(
    TRANSLATOR_ANM *const edit, const TOML_VALUE *const value,
    const M_WHERE where)
{
    int32_t sprite = 0;
    if (!Translation_ParseKey(value->parts[1], 1, &sprite)) {
        M_Warn(where, "a sprite key is one number");
        return;
    }
    if (value->item < 0 || value->item_depth != 2 || value->item > 3) {
        M_Warn(where, "a sprite takes [x, y, width, height]");
        return;
    }
    M_SPRITE_EDIT *found = M_FindSprite(edit, sprite);
    if (found == nullptr) {
        found = Array_AddOne(&edit->sprites);
        *found = (M_SPRITE_EDIT) { .sprite = sprite, .where = where };
    }
    if (!M_ToFloat(value, &found->rect[value->item])) {
        M_Warn(where, "a sprite side that is not a number");
        return;
    }
    found->given |= 1 << value->item;
}

static M_INSTR_EDIT *M_AddInstr(
    TRANSLATOR_ANM *const edit, const int32_t *const numbers,
    const M_WHERE where)
{
    M_INSTR_EDIT *found = M_FindInstr(edit, numbers[0], numbers[1]);
    if (found == nullptr) {
        found = Array_AddOne(&edit->instrs);
        *found = (M_INSTR_EDIT) {
            .script = numbers[0],
            .instr = numbers[1],
            .where = where,
        };
        Array_Create(&found->args, &g_HeapAllocator);
    }
    return found;
}

static void M_ReadInstr(
    TRANSLATOR_ANM *const edit, const TOML_VALUE *const value,
    const M_WHERE where)
{
    int32_t numbers[2];
    if (!Translation_ParseKey(value->parts[1], 2, numbers)) {
        M_Warn(where, "an instruction key is <script>.<instruction>");
        return;
    }
    const bool empty = value->type == TOML_EMPTY_ARRAY;
    if (value->depth == 2 && value->item < 0 && !empty) {
        if (value->type != TOML_BOOLEAN || value->boolean) {
            M_Warn(where, "an instruction takes a list, a table or false");
            return;
        }
        M_AddInstr(edit, numbers, where)->deleted = true;
        return;
    }
    const char *const field = value->depth == 2 ? "args" : value->parts[2];
    if (strcmp(field, "args") == 0) {
        uint32_t word = 0;
        const bool item = value->item >= 0 && value->item_depth == value->depth
            && M_ToWord(value, &word);
        if (!item && !empty) {
            M_Warn(where, "args takes a list of numbers");
            return;
        }
        M_INSTR_EDIT *const instr = M_AddInstr(edit, numbers, where);
        if (item) {
            Array_Append(&instr->args, word);
        }
        instr->given |= M_ARGS;
        return;
    }
    uint32_t given = 0;
    if (strcmp(field, "time") == 0) {
        given = M_TIME;
    } else if (strcmp(field, "op") == 0) {
        given = M_OPCODE;
    } else if (strcmp(field, "mask") == 0) {
        given = M_MASK;
    }
    int32_t number = 0;
    if (given == 0) {
        M_Warn(where, "a field that an instruction lacks");
        return;
    }
    if (value->depth != 3 || value->item >= 0 || !M_ToInt(value, &number)) {
        M_Warn(where, "an instruction field that is not an integer");
        return;
    }
    M_INSTR_EDIT *const instr = M_AddInstr(edit, numbers, where);
    if (given == M_TIME) {
        instr->time = number;
    } else if (given == M_OPCODE) {
        instr->opcode = number;
    } else {
        instr->mask = number;
    }
    instr->given |= given;
}

// Reads a field of a piece, a table in the list of an entry's pieces.
static void M_ReadPiece(
    TRANSLATOR_ANM *const edit, const TOML_VALUE *const value,
    const M_WHERE where)
{
    int32_t numbers[2];
    if (!Translation_ParseKey(value->parts[1], 1, numbers)) {
        M_Warn(where, "a pieces key is one number");
        return;
    }
    if (value->depth != 3 || value->item < 0 || value->item_depth != 2) {
        M_Warn(where, "pieces take a list of tables of path, x and y");
        return;
    }
    numbers[1] = value->item;
    M_PIECE_EDIT *piece = M_FindPiece(edit, numbers);
    if (piece == nullptr) {
        piece = Array_AddOne(&edit->pieces);
        *piece = (M_PIECE_EDIT) {
            .entry = numbers[0],
            .piece = numbers[1],
            .where = where,
        };
    }
    const char *const field = value->parts[2];
    if (strcmp(field, "path") == 0 && value->type == TOML_STRING) {
        piece->path = M_Keep(edit, value->string);
        return;
    }
    const bool side = strcmp(field, "x") == 0 || strcmp(field, "y") == 0;
    int32_t number = 0;
    if (!side || !M_ToInt(value, &number) || number < 0) {
        M_Warn(where, "a piece takes a path, an x and a y");
        return;
    }
    *(field[0] == 'x' ? &piece->x : &piece->y) = number;
}

static void M_ReadImage(
    TRANSLATOR_ANM *const edit, const TOML_VALUE *const value,
    const M_WHERE where)
{
    int32_t entry = 0;
    if (!Translation_ParseKey(value->parts[1], 1, &entry)) {
        M_Warn(where, "an image key is one number");
        return;
    }
    if (value->depth != 3 || value->item >= 0) {
        M_Warn(where, "an image takes a table of width, height and path");
        return;
    }
    M_IMAGE_EDIT *image = M_FindImage(edit, entry);
    if (image == nullptr) {
        image = Array_AddOne(&edit->images);
        *image = (M_IMAGE_EDIT) {
            .entry = entry,
            .width = -1,
            .height = -1,
            .where = where,
        };
    }
    const char *const field = value->parts[2];
    if (strcmp(field, "path") == 0 && value->type == TOML_STRING) {
        image->path = M_Keep(edit, value->string);
        return;
    }
    const bool side =
        strcmp(field, "width") == 0 || strcmp(field, "height") == 0;
    int32_t number = 0;
    if (!side || !M_ToInt(value, &number) || number <= 0) {
        M_Warn(where, "an image takes a width, a height and a path");
        return;
    }
    *(field[0] == 'w' ? &image->width : &image->height) = number;
}

// Gives to the fields that from names their values in from, and frees
// from.
static void M_Overlay(M_INSTR_EDIT *const to, M_INSTR_EDIT *const from)
{
    if (from->given & M_TIME) {
        to->time = from->time;
    }
    if (from->given & M_OPCODE) {
        to->opcode = from->opcode;
    }
    if (from->given & M_MASK) {
        to->mask = from->mask;
    }
    if (from->given & M_ARGS) {
        Array_Free(&to->args);
        to->args = from->args;
    } else {
        Array_Free(&from->args);
    }
    to->given |= from->given;
    to->where = from->where;
}

// Moves the edits of from into edit, each replacing the edit of its unit;
// an instruction edit replaces only the fields it names, and pieces add to
// those before them.
static void M_Merge(TRANSLATOR_ANM *const edit, TRANSLATOR_ANM *const from)
{
    for (int32_t i = 0; i < from->sprites.count; i++) {
        const M_SPRITE_EDIT *const sprite = &from->sprites.items[i];
        if (sprite->given != 0xf) {
            M_Warn(sprite->where, "a sprite takes [x, y, width, height]");
            continue;
        }
        M_SPRITE_EDIT *const found = M_FindSprite(edit, sprite->sprite);
        *(found != nullptr ? found : Array_AddOne(&edit->sprites)) = *sprite;
    }
    for (int32_t i = 0; i < from->instrs.count; i++) {
        M_INSTR_EDIT *const instr = &from->instrs.items[i];
        M_INSTR_EDIT *const found =
            M_FindInstr(edit, instr->script, instr->instr);
        if (found == nullptr) {
            *Array_AddOne(&edit->instrs) = *instr;
        } else if (instr->deleted || found->deleted) {
            Array_Free(&found->args);
            *found = *instr;
        } else {
            M_Overlay(found, instr);
        }
    }
    for (int32_t i = 0; i < from->images.count; i++) {
        const M_IMAGE_EDIT *const image = &from->images.items[i];
        M_IMAGE_EDIT *const found = M_FindImage(edit, image->entry);
        *(found != nullptr ? found : Array_AddOne(&edit->images)) = *image;
    }
    for (int32_t i = 0; i < from->pieces.count; i++) {
        const M_PIECE_EDIT *const piece = &from->pieces.items[i];
        if (piece->path == nullptr) {
            M_Warn(piece->where, "a piece takes a path");
            continue;
        }
        *Array_AddOne(&edit->pieces) = *piece;
    }
    Array_AppendSlice(&edit->strings, from->strings.items, from->strings.count);
    from->instrs.count = 0;
    from->strings.count = 0;
    TranslatorAnm_Free(from);
}

void TranslatorAnm_Read(
    TRANSLATOR_ANM *const edit, const char *const text, const size_t size,
    const char *const source)
{
    TOML *toml = nullptr;
    const RESULT parsed = Toml_Parse(text, size, &g_HeapAllocator, &toml);
    if (!IS_OK(parsed)) {
        Result_Log(
            Result_Prefix(parsed, "%s skipped", source), LOG_LEVEL_WARNING);
        return;
    }
    TRANSLATOR_ANM *const read = TranslatorAnm_Create();
    const char *const kept = M_Keep(read, source);
    for (int32_t i = 0; i < toml->count; i++) {
        const TOML_VALUE *const value = &toml->values[i];
        const M_WHERE where = { kept, value->line };
        const char *const table = value->parts[0];
        if (value->depth < 2) {
            M_Warn(where, "a value outside the tables");
        } else if (strcmp(table, "sprites") == 0 && value->depth == 2) {
            M_ReadSprite(read, value, where);
        } else if (strcmp(table, "scripts") == 0 && value->depth <= 3) {
            M_ReadInstr(read, value, where);
        } else if (strcmp(table, "images") == 0) {
            M_ReadImage(read, value, where);
        } else if (strcmp(table, "pieces") == 0) {
            M_ReadPiece(read, value, where);
        } else {
            M_Warn(where, "a table that anm files lack");
        }
    }
    Toml_Free(toml);
    M_Merge(edit, read);
}

static uint32_t M_GetU32(const uint8_t *const at)
{
    READER reader;
    Reader_OpenBuffer(&reader, at, sizeof(uint32_t), nullptr);
    return Reader_ReadU32(&reader);
}

static uint16_t M_GetU16(const uint8_t *const at)
{
    READER reader;
    Reader_OpenBuffer(&reader, at, sizeof(uint16_t), nullptr);
    return Reader_ReadU16(&reader);
}

static bool M_IsVersion7(const uint8_t *const entry)
{
    // Legacy headers keep the word at 8 zero, even with seven sprites.
    return M_GetU32(entry) == 7 && M_GetU16(entry + M_V7_WIDTH) != 0;
}

static uint32_t M_GetImageOffset(
    const uint8_t *const entry, const M_ENTRY *const info)
{
    if (info->version7 && entry[M_V7_HAS_IMAGE] == 0) {
        return 0;
    }
    return M_GetU32(
        entry + (info->version7 ? M_V7_IMAGE_OFFSET : M_IMAGE_OFFSET));
}

static void M_PutU32(uint8_t *const at, const uint32_t value)
{
    memcpy(at, &value, sizeof(value));
}

static void M_PutU16(uint8_t *const at, const uint16_t value)
{
    memcpy(at, &value, sizeof(value));
}

static RESULT M_ReadEntries(
    const uint8_t *const anm, const size_t size, M_ENTRIES *const entries)
{
    size_t base = 0;
    int32_t sprites = 0;
    int32_t scripts = 0;
    while (true) {
        FAIL_IF(size - base < M_HEADER_SIZE, "ANM entry is outside the file");
        const uint8_t *const at = anm + base;
        const bool version7 = M_IsVersion7(at);
        const uint32_t next =
            M_GetU32(at + (version7 ? M_V7_NEXT_OFFSET : M_NEXT_OFFSET));
        FAIL_IF(
            next != 0 && (next < M_HEADER_SIZE || next > size - base),
            "ANM entry is outside the file");
        M_ENTRY entry = {
            .base = base,
            .size = next != 0 ? next : size - base,
            .sprite_count =
                version7 ? M_GetU16(at + 4) : M_GetU32(at + M_SPRITE_COUNT),
            .script_count =
                version7 ? M_GetU16(at + 6) : M_GetU32(at + M_SCRIPT_COUNT),
            .first_sprite = sprites,
            .first_script = scripts,
            .version7 = version7,
        };
        const uint64_t tables = M_HEADER_SIZE + (uint64_t)entry.sprite_count * 4
            + (uint64_t)entry.script_count * 8;
        FAIL_IF(tables > entry.size, "ANM tables run past their entry");
        FAIL_IF(
            entry.sprite_count > (uint32_t)(INT32_MAX - sprites)
                || entry.script_count > (uint32_t)(INT32_MAX - scripts),
            "too many ANM sprites or scripts");
        sprites += (int32_t)entry.sprite_count;
        scripts += (int32_t)entry.script_count;
        Array_Append(entries, entry);
        if (next == 0) {
            return OK;
        }
        base += next;
    }
}

// Splits the script at offset of entry, up to its end instruction, into
// the spans of its instructions.
static RESULT M_SplitScript(
    const uint8_t *const entry, const size_t size, size_t offset, const bool v0,
    M_SPANS *const spans)
{
    while (true) {
        FAIL_IF(
            offset > size || size - offset < (v0 ? 4u : 8u),
            "ANM script runs past its entry");
        const uint8_t *const at = entry + offset;
        const uint32_t opcode = v0 ? at[2] : (uint32_t)(at[0] | at[1] << 8);
        const size_t header = v0 ? 4 : 8;
        size_t length = v0 ? header + at[3] : (size_t)(at[2] | at[3] << 8);
        if (!v0 && opcode == M_END) {
            length = header;
        }
        FAIL_IF(
            length < header || length > size - offset,
            "ANM instruction runs past its entry");
        Array_Append(spans, ((M_SPAN) { offset, length }));
        offset += length;
        const bool end =
            v0 ? opcode == M_V0_END || opcode == M_V0_KEEP : opcode == M_END;
        if (end) {
            return OK;
        }
    }
}

static RESULT M_CheckVersion7Entry(
    const uint8_t *const entry, const M_ENTRY *const info)
{
    const size_t table_end = M_HEADER_SIZE + (size_t)info->sprite_count * 4
        + (size_t)info->script_count * 8;
    FAIL_IF(
        M_GetU16(entry + M_V7_WIDTH) == 0 || M_GetU16(entry + M_V7_HEIGHT) == 0
            || M_GetU16(entry + M_V7_FORMAT) > 5,
        "invalid ANM dimensions or format");
    for (uint32_t i = 0; i < info->sprite_count; i++) {
        const uint32_t offset = M_GetU32(entry + M_HEADER_SIZE + (size_t)i * 4);
        FAIL_IF(
            offset < table_end || (uint64_t)offset + 20 > info->size,
            "ANM sprite runs past its entry");
    }
    M_SPANS spans;
    Array_Create(&spans, &g_HeapAllocator);
    RESULT result = OK;
    const size_t scripts = M_HEADER_SIZE + (size_t)info->sprite_count * 4;
    for (uint32_t i = 0; i < info->script_count && IS_OK(result); i++) {
        const uint32_t offset = M_GetU32(entry + scripts + (size_t)i * 8 + 4);
        if (offset < table_end) {
            result = FAIL("ANM script starts inside its tables");
        } else {
            spans.count = 0;
            result = M_SplitScript(entry, info->size, offset, false, &spans);
        }
    }
    Array_Free(&spans);
    MUST(result);
    const uint32_t offset = M_GetImageOffset(entry, info);
    if (entry[M_V7_HAS_IMAGE] == 0) {
        const uint32_t name = M_GetU32(entry + M_V7_NAME_OFFSET);
        FAIL_IF(
            name < table_end || name >= info->size
                || memchr(entry + name, '\0', info->size - name) == nullptr,
            "ANM image name runs past its entry");
        return OK;
    }
    FAIL_IF(
        offset < table_end
            || (uint64_t)offset + M_THTX_HEADER_SIZE > info->size,
        "ANM image runs past its entry");
    FAIL_IF(
        memcmp(entry + offset, "THTX", 4) != 0,
        "ANM image is not a THTX image");
    const uint16_t format = M_GetU16(entry + offset + 6);
    const uint16_t width = M_GetU16(entry + offset + 8);
    const uint16_t height = M_GetU16(entry + offset + 10);
    const uint32_t length = M_GetU32(entry + offset + 12);
    const uint32_t pixel_size = format == 1 ? 4 : format == 4 ? 3 : 2;
    FAIL_IF(
        format < 1 || format > 5 || width == 0 || height == 0
            || width > M_GetU16(entry + M_V7_WIDTH)
            || height > M_GetU16(entry + M_V7_HEIGHT),
        "invalid ANM image dimensions or format");
    FAIL_IF(
        (uint64_t)width * height * pixel_size > length
            || (uint64_t)offset + M_THTX_HEADER_SIZE + length > info->size,
        "ANM image pixels run past their entry");
    return OK;
}

static void M_Encode(
    M_BYTES *const out, const bool v0, const M_INSTR_EDIT *const instr,
    const uint8_t *const args, const size_t args_size)
{
    uint8_t header[8];
    if (v0) {
        M_PutU16(header, (uint16_t)instr->time);
        header[2] = (uint8_t)instr->opcode;
        header[3] = (uint8_t)args_size;
    } else {
        M_PutU16(header, (uint16_t)instr->opcode);
        M_PutU16(header + 2, (uint16_t)(8 + args_size));
        M_PutU16(header + 4, (uint16_t)instr->time);
        M_PutU16(header + 6, (uint16_t)instr->mask);
    }
    Array_AppendSlice(out, header, v0 ? 4u : 8u);
    Array_AppendSlice(out, args, args_size);
}

// Returns edit with the fields it leaves out taken from the instruction
// at, of size bytes, or from zero without one, and points *args at its
// arguments.
static M_INSTR_EDIT M_Complete(
    const M_INSTR_EDIT *const edit, const uint8_t *const at, const size_t size,
    const bool v0, uint8_t *const words, const uint8_t **const args,
    size_t *const args_size)
{
    M_INSTR_EDIT full = {};
    *args = words;
    *args_size = 0;
    if (at != nullptr && v0) {
        full.time = at[0] | at[1] << 8;
        full.opcode = at[2];
        *args = at + 4;
        *args_size = at[3];
    } else if (at != nullptr) {
        full.opcode = at[0] | at[1] << 8;
        full.time = (int16_t)(at[4] | at[5] << 8);
        full.mask = at[6] | at[7] << 8;
        *args = at + 8;
        *args_size = size - 8; // the end's own size field may say 0
    }
    full.time = edit->given & M_TIME ? edit->time : full.time;
    full.opcode = edit->given & M_OPCODE ? edit->opcode : full.opcode;
    full.mask = edit->given & M_MASK ? edit->mask : full.mask;
    full.given = edit->given;
    if (edit->given & M_ARGS) {
        for (int32_t i = 0; i < edit->args.count; i++) {
            M_PutU32(words + (size_t)i * 4, edit->args.items[i]);
        }
        *args = words;
        *args_size = (size_t)edit->args.count * 4;
    }
    return full;
}

static bool M_FitsInstr(const M_INSTR_EDIT *const edit, const bool v0)
{
    if (v0) {
        return !(edit->given & M_MASK) && edit->opcode >= 0
            && edit->opcode <= 0xff && edit->time >= 0 && edit->time <= 0xffff;
    }
    return edit->opcode >= -1 && edit->opcode <= 0xffff
        && edit->time >= INT16_MIN && edit->time <= INT16_MAX && edit->mask >= 0
        && edit->mask <= 0xffff;
}

// Writes the script of spans in entry with the edits of script number
// script into *out.
static void M_EditScript(
    const TRANSLATOR_ANM *const edit, const int32_t script,
    const uint8_t *const entry, const M_SPANS *const spans, const bool v0,
    M_BYTES *const out)
{
    for (int32_t i = 0;; i++) {
        const M_INSTR_EDIT *const instr = M_FindInstr(edit, script, i);
        const bool original = i < spans->count;
        if (!original && instr == nullptr) {
            return;
        }
        if (instr != nullptr && !original
            && (instr->deleted || !(instr->given & M_OPCODE))) {
            M_Warn(instr->where, "an added instruction needs op");
            return;
        }
        if (instr != nullptr && instr->deleted) {
            continue;
        }
        const uint8_t *const at =
            original ? entry + spans->items[i].start : nullptr;
        const size_t size = original ? spans->items[i].size : 0;
        if (instr != nullptr && instr->args.count <= M_MAX_ARGS) {
            uint8_t words[M_MAX_ARGS * 4];
            const uint8_t *args = nullptr;
            size_t args_size = 0;
            const M_INSTR_EDIT full =
                M_Complete(instr, at, size, v0, words, &args, &args_size);
            if (M_FitsInstr(&full, v0)) {
                M_Encode(out, v0, &full, args, args_size);
                continue;
            }
        }
        if (instr != nullptr) {
            M_Warn(instr->where, "a number too large for the instruction");
        }
        if (original) {
            Array_AppendSlice(out, at, spans->items[i].size);
        }
    }
}

static bool M_HasScriptEdits(
    const TRANSLATOR_ANM *const edit, const int32_t script)
{
    for (int32_t i = 0; i < edit->instrs.count; i++) {
        if (edit->instrs.items[i].script == script) {
            return true;
        }
    }
    return false;
}

static void M_Align(M_BYTES *const out)
{
    static const uint8_t zeros[4] = {};
    Array_AppendSlice(out, zeros, (4 - (size_t)out->count % 4) % 4);
}

static RESULT M_EditScripts(
    const TRANSLATOR_ANM *const edit, const uint8_t *const entry,
    const M_ENTRY *const info, const size_t start, M_BYTES *const out)
{
    const bool v0 = !info->version7 && M_GetU32(entry + M_VERSION) == 0;
    const size_t table = M_HEADER_SIZE + (size_t)info->sprite_count * 4;
    M_SPANS spans;
    M_BYTES script;
    Array_Create(&spans, &g_HeapAllocator);
    Array_Create(&script, &g_HeapAllocator);
    RESULT result = OK;
    for (uint32_t i = 0; i < info->script_count && IS_OK(result); i++) {
        const int32_t number = info->first_script + (int32_t)i;
        if (!M_HasScriptEdits(edit, number)) {
            continue;
        }
        const size_t at = table + (size_t)i * 8 + 4;
        const uint32_t offset = M_GetU32(entry + at);
        spans.count = 0;
        script.count = 0;
        result = M_SplitScript(entry, info->size, offset, v0, &spans);
        if (!IS_OK(result)) {
            break;
        }
        M_EditScript(edit, number, entry, &spans, v0, &script);
        const M_SPAN *const last = &spans.items[spans.count - 1];
        const size_t old_size = last->start + last->size - offset;
        if ((size_t)script.count == old_size) {
            memcpy(out->items + start + offset, script.items, old_size);
            continue;
        }
        M_Align(out);
        M_PutU32(
            out->items + start + at, (uint32_t)((size_t)out->count - start));
        Array_AppendSlice(out, script.items, script.count);
    }
    Array_Free(&spans);
    Array_Free(&script);
    return result;
}

// Opens the picture at path for edits at where, warning when it fails.
static bool M_Open(
    const char *const path, const M_WHERE where,
    const TRANSLATOR_ANM_OPEN_PICTURE open_picture, void *const user,
    IMAGE *const out)
{
    const RESULT opened = open_picture(user, path, out);
    if (!IS_OK(opened)) {
        Result_Log(
            Result_Prefix(
                opened, "%s, line %d: picture skipped", where.source,
                where.line),
            LOG_LEVEL_WARNING);
    }
    return IS_OK(opened);
}

static void M_EditPicture(
    const M_IMAGE_EDIT *const image, const uint8_t *const entry,
    const M_ENTRY *const info, const size_t start,
    const TRANSLATOR_ANM_OPEN_PICTURE open_picture, void *const user,
    M_BYTES *const out)
{
    const uint32_t offset = M_GetImageOffset(entry, info);
    if (offset == 0 || (uint64_t)offset + M_THTX_HEADER_SIZE > info->size) {
        M_Warn(image->where, "the entry embeds no image");
        return;
    }
    uint16_t format;
    memcpy(&format, entry + offset + 6, sizeof(format));
    const int32_t pixel_size = AnmImage_GetPixelSize(format);
    if (pixel_size == 0) {
        M_Warn(image->where, "the entry's image has a format that takes none");
        return;
    }
    IMAGE picture;
    if (!M_Open(image->path, image->where, open_picture, user, &picture)) {
        return;
    }
    const uint64_t required =
        (uint64_t)picture.width * picture.height * pixel_size;
    if (picture.width <= 0 || picture.height <= 0 || picture.width > UINT16_MAX
        || picture.height > UINT16_MAX
        || required + (uint64_t)out->count + M_THTX_HEADER_SIZE + 3
            > INT32_MAX) {
        M_Warn(image->where, "the picture is too large for the ANM image");
        Image_Free(&picture);
        return;
    }
    const uint32_t pixels_size = (uint32_t)required;
    uint8_t header[M_THTX_HEADER_SIZE] = { 'T', 'H', 'T', 'X' };
    M_PutU16(header + 6, format);
    M_PutU16(header + 8, (uint16_t)picture.width);
    M_PutU16(header + 10, (uint16_t)picture.height);
    M_PutU32(header + 12, pixels_size);
    M_Align(out);
    const size_t at = (size_t)out->count;
    M_PutU32(
        out->items + start
            + (info->version7 ? M_V7_IMAGE_OFFSET : M_IMAGE_OFFSET),
        (uint32_t)(at - start));
    Array_AppendSlice(out, header, sizeof(header));
    Array_EnsureCapacity(out, out->count + (int32_t)pixels_size);
    memset(out->items + out->count, 0, pixels_size);
    out->count += (int32_t)pixels_size;
    const ANM_IMAGE target = {
        .pixels = out->items + at + M_THTX_HEADER_SIZE,
        .width = picture.width,
        .height = picture.height,
        .format = format,
    };
    AnmImage_Paint(&target, &picture);
    Image_Free(&picture);
}

// Returns the name at offset of the size bytes of entry, or nullptr.
static const char *M_GetName(
    const uint8_t *const entry, const size_t size, const uint32_t offset)
{
    if (offset == 0 || offset >= size
        || memchr(entry + offset, '\0', size - offset) == nullptr) {
        return nullptr;
    }
    return (const char *)entry + offset;
}

static RESULT M_CropFiles(const uint8_t *const entry, IMAGE *const image)
{
    const int32_t width = M_GetU16(entry + M_V7_WIDTH);
    const int32_t height = M_GetU16(entry + M_V7_HEIGHT);
    if (image->width == width && image->height == height) {
        return OK;
    }
    const int32_t x = (int16_t)M_GetU16(entry + 20);
    const int32_t y = (int16_t)M_GetU16(entry + 22);
    if (x < 0 || y < 0 || x >= image->width || y >= image->height
        || (uint64_t)width * height * 4 > INT32_MAX - M_THTX_HEADER_SIZE) {
        Image_Free(image);
        return FAIL("the ANM image rectangle is outside its picture");
    }
    const int32_t crop_width = MIN(width, image->width - x);
    const int32_t crop_height = MIN(height, image->height - y);
    IMAGE cropped;
    const RESULT crop = Image_Crop(
        image, x, y, crop_width, crop_height, &g_HeapAllocator, &cropped);
    Image_Free(image);
    MUST(crop);
    *image = Image_Create(width, height, &g_HeapAllocator);
    const RESULT pasted = Image_Paste(image, 0, 0, &cropped);
    Image_Free(&cropped);
    if (!IS_OK(pasted)) {
        Image_Free(image);
    }
    return pasted;
}

// Reads the entry's external picture, with its crop, color key and alpha
// file.
static bool M_ReadFiles(
    const uint8_t *const entry, const M_ENTRY *const info, const M_WHERE where,
    const TRANSLATOR_ANM_OPEN_PICTURE open_picture, void *const user,
    IMAGE *const out)
{
    const char *const name = M_GetName(
        entry, info->size,
        M_GetU32(entry + (info->version7 ? M_V7_NAME_OFFSET : M_NAME_OFFSET)));
    if (name == nullptr || name[0] == '@') {
        M_Warn(where, "the entry has no image to lay pieces over");
        return false;
    }
    if (!M_Open(name, where, open_picture, user, out)) {
        return false;
    }
    if (info->version7) {
        return Result_Log(
            Result_Prefix(
                M_CropFiles(entry, out), "%s, line %d: picture skipped",
                where.source, where.line),
            LOG_LEVEL_WARNING);
    }
    if (Image_IsOpaque(out)) {
        const uint32_t key = M_GetU32(entry + M_COLOR_KEY);
        if (key != 0) {
            Image_ColorKey(out, key & 0xffffff);
        }
        const char *const alpha =
            M_GetName(entry, info->size, M_GetU32(entry + M_ALPHA_OFFSET));
        IMAGE second;
        if (alpha != nullptr
            && M_Open(alpha, where, open_picture, user, &second)) {
            const RESULT merged = Image_AlphaFrom(out, &second);
            Image_Free(&second);
            Result_Log(Result_Prefix(merged, "%s", alpha), LOG_LEVEL_WARNING);
        }
    }
    return true;
}

// Embeds the image of the entry's files at the end of out, in BGRA8, for an
// entry that embeds none.
static bool M_EmbedFiles(
    const uint8_t *const entry, const M_ENTRY *const info, const size_t start,
    const M_WHERE where, const TRANSLATOR_ANM_OPEN_PICTURE open_picture,
    void *const user, M_BYTES *const out)
{
    IMAGE files;
    if (!M_ReadFiles(
            info->version7 ? out->items + start : entry, info, where,
            open_picture, user, &files)) {
        return false;
    }
    const uint64_t required = (uint64_t)files.width * files.height * 4;
    if (files.width <= 0 || files.height <= 0 || files.width > UINT16_MAX
        || files.height > UINT16_MAX
        || required + (uint64_t)out->count + M_THTX_HEADER_SIZE + 3
            > INT32_MAX) {
        M_Warn(where, "the picture is too large for the ANM image");
        Image_Free(&files);
        return false;
    }
    const uint32_t count = (uint32_t)files.width * (uint32_t)files.height;
    uint8_t header[M_THTX_HEADER_SIZE] = { 'T', 'H', 'T', 'X' };
    M_PutU16(header + 6, M_THTX_BGRA8);
    M_PutU16(header + 8, (uint16_t)files.width);
    M_PutU16(header + 10, (uint16_t)files.height);
    M_PutU32(header + 12, count * 4);
    M_Align(out);
    const size_t at = (size_t)out->count;
    M_PutU32(
        out->items + start
            + (info->version7 ? M_V7_IMAGE_OFFSET : M_IMAGE_OFFSET),
        (uint32_t)(at - start));
    out->items[start + (info->version7 ? M_V7_HAS_IMAGE : M_HAS_IMAGE)] = 1;
    Array_AppendSlice(out, header, sizeof(header));
    for (uint32_t i = 0; i < count; i++) {
        const uint8_t *const rgba = &files.pixels[(size_t)i * 4];
        const uint8_t bgra[4] = { rgba[2], rgba[1], rgba[0], rgba[3] };
        Array_AppendSlice(out, bgra, sizeof(bgra));
    }
    Image_Free(&files);
    return true;
}

// Lays the pieces of the image of the entry index over it, in their order:
// over the image that the entry embeds, else over that of its files, which
// it then embeds.
static void M_EditPieces(
    const TRANSLATOR_ANM *const edit, const int32_t index,
    const uint8_t *const entry, const M_ENTRY *const info, const size_t start,
    const TRANSLATOR_ANM_OPEN_PICTURE open_picture, void *const user,
    M_BYTES *const out)
{
    const M_PIECE_EDIT *first = nullptr;
    for (int32_t i = 0; i < edit->pieces.count && first == nullptr; i++) {
        if (edit->pieces.items[i].entry == index) {
            first = &edit->pieces.items[i];
        }
    }
    if (first == nullptr) {
        return;
    }
    if (M_GetImageOffset(out->items + start, info) == 0
        && !M_EmbedFiles(
            entry, info, start, first->where, open_picture, user, out)) {
        return;
    }
    const size_t offset = start + M_GetImageOffset(out->items + start, info);
    if (offset + M_THTX_HEADER_SIZE > (size_t)out->count) {
        M_Warn(first->where, "the entry's image runs past the file");
        return;
    }
    uint16_t format;
    uint16_t width;
    uint16_t height;
    memcpy(&format, out->items + offset + 6, sizeof(format));
    memcpy(&width, out->items + offset + 8, sizeof(width));
    memcpy(&height, out->items + offset + 10, sizeof(height));
    const ANM_IMAGE image = {
        .pixels = out->items + offset + M_THTX_HEADER_SIZE,
        .width = width,
        .height = height,
        .format = format,
    };
    const size_t pixels_size =
        (size_t)width * height * (size_t)AnmImage_GetPixelSize(format);
    if (pixels_size == 0
        || offset + M_THTX_HEADER_SIZE + pixels_size > (size_t)out->count) {
        M_Warn(first->where, "the entry's image takes no pieces");
        return;
    }
    for (int32_t i = 0; i < edit->pieces.count; i++) {
        const M_PIECE_EDIT *const piece = &edit->pieces.items[i];
        IMAGE picture;
        if (piece->entry == index
            && M_Open(
                piece->path, piece->where, open_picture, user, &picture)) {
            AnmImage_Paste(&image, &picture, piece->x, piece->y);
            Image_Free(&picture);
        }
    }
}

static RESULT M_EditEntry(
    const TRANSLATOR_ANM *const edit, const uint8_t *const anm,
    const M_ENTRY *const info, const int32_t index,
    const TRANSLATOR_ANM_OPEN_PICTURE open_picture, void *const user,
    M_BYTES *const out)
{
    const uint8_t *const entry = anm + info->base;
    if (info->version7) {
        MUST(M_CheckVersion7Entry(entry, info));
    }
    M_Align(out);
    const size_t start = (size_t)out->count;
    Array_AppendSlice(out, entry, info->size);
    for (uint32_t i = 0; i < info->sprite_count; i++) {
        const M_SPRITE_EDIT *const sprite =
            M_FindSprite(edit, info->first_sprite + (int32_t)i);
        if (sprite == nullptr) {
            continue;
        }
        const uint32_t offset = M_GetU32(entry + M_HEADER_SIZE + i * 4);
        FAIL_IF(
            (uint64_t)offset + 20 > info->size,
            "ANM sprite runs past its entry");
        memcpy(
            out->items + start + offset + 4, sprite->rect,
            sizeof(sprite->rect));
    }
    MUST(M_EditScripts(edit, entry, info, start, out));
    const M_IMAGE_EDIT *const image = M_FindImage(edit, index);
    const int32_t before_image = out->count;
    if (image != nullptr && image->width > 0) {
        if (info->version7 && image->width > UINT16_MAX) {
            M_Warn(image->where, "the width is too large for the ANM header");
        } else if (info->version7) {
            M_PutU16(out->items + start + M_V7_WIDTH, (uint16_t)image->width);
        } else {
            M_PutU32(out->items + start + M_WIDTH, (uint32_t)image->width);
        }
    }
    if (image != nullptr && image->height > 0) {
        if (info->version7 && image->height > UINT16_MAX) {
            M_Warn(image->where, "the height is too large for the ANM header");
        } else if (info->version7) {
            M_PutU16(out->items + start + M_V7_HEIGHT, (uint16_t)image->height);
        } else {
            M_PutU32(out->items + start + M_HEIGHT, (uint32_t)image->height);
        }
    }
    if (image != nullptr && image->path != nullptr) {
        M_EditPicture(image, entry, info, start, open_picture, user, out);
    }
    if (info->version7 && image != nullptr
        && out->items[start + M_V7_HAS_IMAGE] != 0) {
        const uint32_t image_offset =
            M_GetImageOffset(out->items + start, info);
        const uint8_t *const embedded = out->items + start + image_offset;
        if (M_GetU16(embedded + 8) > M_GetU16(out->items + start + M_V7_WIDTH)
            || M_GetU16(embedded + 10)
                > M_GetU16(out->items + start + M_V7_HEIGHT)) {
            M_Warn(image->where, "the image does not fit the ANM texture");
            M_PutU16(
                out->items + start + M_V7_WIDTH, M_GetU16(entry + M_V7_WIDTH));
            M_PutU16(
                out->items + start + M_V7_HEIGHT,
                M_GetU16(entry + M_V7_HEIGHT));
            M_PutU32(
                out->items + start + M_V7_IMAGE_OFFSET,
                M_GetU32(entry + M_V7_IMAGE_OFFSET));
            out->count = before_image;
        }
    }
    M_EditPieces(edit, index, entry, info, start, open_picture, user, out);
    return OK;
}

// Warns about each edit of a unit that none of entries has.
static void M_WarnUnknown(
    const TRANSLATOR_ANM *const edit, const M_ENTRIES *const entries)
{
    const M_ENTRY *const last = &entries->items[entries->count - 1];
    const int32_t sprites = last->first_sprite + (int32_t)last->sprite_count;
    const int32_t scripts = last->first_script + (int32_t)last->script_count;
    for (int32_t i = 0; i < edit->sprites.count; i++) {
        if (edit->sprites.items[i].sprite >= sprites) {
            M_Warn(edit->sprites.items[i].where, "the file has no such sprite");
        }
    }
    for (int32_t i = 0; i < edit->instrs.count; i++) {
        if (edit->instrs.items[i].script >= scripts) {
            M_Warn(edit->instrs.items[i].where, "the file has no such script");
        }
    }
    for (int32_t i = 0; i < edit->images.count; i++) {
        if (edit->images.items[i].entry >= entries->count) {
            M_Warn(edit->images.items[i].where, "the file has no such entry");
        }
    }
    for (int32_t i = 0; i < edit->pieces.count; i++) {
        if (edit->pieces.items[i].entry >= entries->count) {
            M_Warn(edit->pieces.items[i].where, "the file has no such entry");
        }
    }
}

RESULT TranslatorAnm_Apply(
    const TRANSLATOR_ANM *const edit, const uint8_t *const anm,
    const size_t size, const TRANSLATOR_ANM_OPEN_PICTURE open_picture,
    void *const user, uint8_t **const out, size_t *const out_size)
{
    M_ENTRIES entries;
    Array_Create(&entries, &g_HeapAllocator);
    M_BYTES edited;
    Array_Create(&edited, &g_HeapAllocator);
    RESULT result = M_ReadEntries(anm, size, &entries);
    if (IS_OK(result) && TranslatorAnm_IsEmpty(edit)) {
        for (int32_t i = 0; i < entries.count && IS_OK(result); i++) {
            if (entries.items[i].version7) {
                result = M_CheckVersion7Entry(
                    anm + entries.items[i].base, &entries.items[i]);
            }
        }
        if (IS_OK(result)) {
            *out = Mem_Dup(anm, size);
            *out_size = size;
        }
        Array_Free(&entries);
        Array_Free(&edited);
        return result;
    }
    if (IS_OK(result)) {
        M_WarnUnknown(edit, &entries);
    }
    size_t previous = 0;
    for (int32_t i = 0; i < entries.count && IS_OK(result); i++) {
        const size_t start =
            (size_t)edited.count + (4 - (size_t)edited.count % 4) % 4;
        if (i > 0) {
            const size_t next_offset = entries.items[i - 1].version7
                ? M_V7_NEXT_OFFSET
                : M_NEXT_OFFSET;
            M_PutU32(
                edited.items + previous + next_offset,
                (uint32_t)(start - previous));
        }
        result = M_EditEntry(
            edit, anm, &entries.items[i], i, open_picture, user, &edited);
        previous = start;
    }
    Array_Free(&entries);
    if (!IS_OK(result)) {
        Array_Free(&edited);
        return result;
    }
    *out_size = (size_t)edited.count;
    *out = Mem_Alloc(*out_size);
    memcpy(*out, edited.items, *out_size);
    Array_Free(&edited);
    return OK;
}
