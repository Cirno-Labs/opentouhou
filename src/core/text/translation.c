#include "core/text/translation.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "core/io/reader.h"
#include "core/toml.h"
#include "core/vfs/mount.h"

#include <inttypes.h>
#include <string.h>

#define M_EXTENSION ".toml"

// The folders below the translation's folder that hold a text file per
// data file.
static const char *const m_TextFolders[] = { "msg", "end", "text" };

// One line of strings.toml. source and line say where it was written.
typedef struct {
    const char *key;
    const char *text;
    const char *source;
    int32_t line;
} M_STRING;

// Tells what a section holds.
typedef enum {
    M_KIND_TEXT, // a text file's edits
    M_KIND_IMAGES, // the images that images.toml gives under a data path
    M_KIND_TABLE, // a table file's lines, each a REPLACE
} M_KIND;

typedef struct {
    TRANSLATION_FILE file;
    M_KIND kind;
    bool used; // whether game code asked for it
} M_SECTION;

typedef ARRAY(char *) M_TEXTS;
typedef ARRAY(M_SECTION) M_SECTIONS;
typedef ARRAY(M_STRING) M_STRINGS;

struct TRANSLATION {
    const ALLOCATOR *allocator;
    M_TEXTS texts;
    M_SECTIONS sections;
    M_STRINGS strings;
};

// Tells what a file of the translation holds.
typedef enum {
    M_FILE_STRINGS, // strings.toml
    M_FILE_IMAGES, // images.toml
    M_FILE_TABLE, // any other file of the root
    M_FILE_TEXT, // a file of m_TextFolders
} M_FILE;

typedef struct {
    TRANSLATION *translation;
    const char *path; // the path of the files being read
    const char *name; // their name without folder and extension
    M_FILE file;
    int32_t read; // the number of copies read so far, of every file
} M_LOAD;

// One copy of a file being read.
typedef struct {
    M_LOAD *load;
    const char *where; // path and source, for warnings
    int32_t section; // the section that the file's values go to, or -1
    // The array being read, by its first value, and the edit it adds to.
    const TOML_VALUE *array;
    int32_t edit;
} M_READ;

static const char *const m_CommandNames[] = {
    [TRANSLATION_COMMAND_TEXT] = "text",
    [TRANSLATION_COMMAND_BOX] = "box",
    [TRANSLATION_COMMAND_COLOR] = "color",
    [TRANSLATION_COMMAND_GAIJI] = "gaiji",
    [TRANSLATION_COMMAND_DELAY] = "delay",
    [TRANSLATION_COMMAND_KEY] = "key",
};

static char *M_Keep(TRANSLATION *const translation, const char *const text)
{
    char *const copy = Str_DupWith(translation->allocator, text);
    Array_Append(&translation->texts, copy);
    return copy;
}

// Keeps text, a buffer that the caller allocated, and releases it.
static const char *M_KeepFreed(TRANSLATION *const translation, char *const text)
{
    const char *const kept = M_Keep(translation, text);
    Mem_Free(text);
    return kept;
}

static void M_Warn(
    const M_READ *const read, const TOML_VALUE *const value,
    const char *const problem)
{
    char *const key = TomlValue_Key(value, 0);
    LOG_WARNING(
        "%s, line %d: %s skipped: %s", read->where, value->line, key, problem);
    Mem_Free(key);
}

// Returns the key of value from its part first on, up to the parts that
// name the array that holds it, if any.
static const char *M_Key(
    M_READ *const read, const TOML_VALUE *const value, const int32_t first)
{
    TOML_VALUE named = *value;
    if (value->item >= 0) {
        named.depth = value->item_depth;
    }
    return M_KeepFreed(read->load->translation, TomlValue_Key(&named, first));
}

// Returns whether name ends in M_EXTENSION, in any case.
static bool M_IsToml(const char *const name)
{
    const size_t length = strlen(name);
    const size_t extension = strlen(M_EXTENSION);
    return length > extension
        && Str_EqualIgnoreCase(name + length - extension, M_EXTENSION);
}

// Returns the part of path after its last '/' or '\\' and before the '.'
// after that, if any, which the caller releases with Mem_Free.
static char *M_BaseName(const char *const path)
{
    const char *base = path;
    for (const char *c = path; *c != '\0'; c++) {
        if (*c == '/' || *c == '\\') {
            base = c + 1;
        }
    }
    const char *const dot = strrchr(base, '.');
    const int length = dot != nullptr ? (int)(dot - base) : (int)strlen(base);
    return Str_Format("%.*s", length, base);
}

// Returns whether a and b are the same path, in any case, with '\\' as
// '/'.
static bool M_SamePath(const char *a, const char *b)
{
    for (;; a++, b++) {
        const char x = *a == '\\' ? '/' : *a;
        const char y = *b == '\\' ? '/' : *b;
        const bool same = x == y || (x >= 'A' && x <= 'Z' && x - 'A' + 'a' == y)
            || (y >= 'A' && y <= 'Z' && y - 'A' + 'a' == x);
        if (!same) {
            return false;
        }
        if (x == '\0') {
            return true;
        }
    }
}

static int32_t M_FindSection(
    const TRANSLATION *const translation, const M_KIND kind,
    const char *const path)
{
    for (int32_t i = 0; i < translation->sections.count; i++) {
        const M_SECTION *const section = &translation->sections.items[i];
        if (section->kind == kind && M_SamePath(section->file.path, path)) {
            return i;
        }
    }
    return -1;
}

// Returns the section of kind named path, which it adds when there is none,
// first named in value.
static int32_t M_Section(
    M_READ *const read, const M_KIND kind, const char *const path,
    const TOML_VALUE *const value)
{
    TRANSLATION *const translation = read->load->translation;
    const int32_t found = M_FindSection(translation, kind, path);
    if (found >= 0) {
        return found;
    }
    M_SECTION *const section = Array_AddOne(&translation->sections);
    *section = (M_SECTION) {
        .file = {
            .path = M_Keep(translation, path),
            .source = read->where,
            .line = value->line,
        },
        .kind = kind,
    };
    Array_Create(&section->file.edits, translation->allocator);
    return translation->sections.count - 1;
}

// Returns edit's block, or nullptr when its kind holds none.
static TRANSLATION_COMMANDS *M_Block(TRANSLATION_EDIT *const edit)
{
    switch (edit->kind) {
    case TRANSLATION_EDIT_REPLACE:
        return &edit->replace.commands;
    case TRANSLATION_EDIT_INSERT_BEFORE:
    case TRANSLATION_EDIT_INSERT_AFTER:
        return &edit->commands;
    case TRANSLATION_EDIT_DELETE:
    case TRANSLATION_EDIT_IMAGE:
        break;
    }
    return nullptr;
}

static TRANSLATION_EDITS *M_Edits(const M_READ *const read, int32_t section)
{
    return &read->load->translation->sections.items[section].file.edits;
}

// Adds an edit of kind for key to section, written at value, and returns
// its index there.
static int32_t M_AddEdit(
    M_READ *const read, const int32_t section, const TRANSLATION_EDIT_KIND kind,
    const char *const key, const TOML_VALUE *const value)
{
    TRANSLATION_EDITS *const edits = M_Edits(read, section);
    TRANSLATION_EDIT *const edit = Array_AddOne(edits);
    memset(edit, 0, sizeof(*edit));
    edit->kind = kind;
    edit->key = key;
    edit->source = read->where;
    edit->line = value->line;
    TRANSLATION_COMMANDS *const block = M_Block(edit);
    if (block != nullptr) {
        Array_Create(block, read->load->translation->allocator);
    }
    return edits->count - 1;
}

static TRANSLATION_EDIT *M_Edit(const M_READ *const read, const int32_t edit)
{
    return &M_Edits(read, read->section)->items[edit];
}

// Returns whether value is an element of read's array: the next element,
// or another key of the inline table that is the current one.
static bool M_InArray(const M_READ *const read, const TOML_VALUE *const value)
{
    const TOML_VALUE *const array = read->array;
    if (array == nullptr || value->item < 0
        || value->item_depth != array->item_depth) {
        return false;
    }
    for (int32_t i = 0; i < value->item_depth; i++) {
        if (strcmp(value->parts[i], array->parts[i]) != 0) {
            return false;
        }
    }
    return true;
}

// Reads value, a line of strings.toml: a key, alone or in a table of its
// family, whose name and the key joined by '_' make the string's id.
static void M_String(M_READ *const read, const TOML_VALUE *const value)
{
    if (value->item >= 0) {
        M_Warn(read, value, "a list, which this file does not take");
        return;
    }
    if (value->depth > 2) {
        M_Warn(read, value, "a key more than one table deep");
        return;
    }
    if (value->type != TOML_STRING) {
        M_Warn(read, value, "a value that is not a string");
        return;
    }
    TRANSLATION *const translation = read->load->translation;
    char *const key = value->depth == 2
        ? Str_Format("%s_%s", value->parts[0], value->parts[1])
        : Str_Dup(value->parts[0]);
    const M_STRING entry = {
        .key = M_KeepFreed(translation, key),
        .text = M_Keep(translation, value->string),
        .source = read->where,
        .line = value->line,
    };
    Array_Append(&translation->strings, entry);
}

// Reads value, a field of an image of images.toml: { path = "a.png", x =
// 1, y = 2 } in the list under the data file's path.
static void M_Image(M_READ *const read, const TOML_VALUE *const value)
{
    if (value->item < 0 || value->item_depth != 1 || value->depth != 2) {
        M_Warn(read, value, "an image that is not a table in a list");
        return;
    }
    if (!M_InArray(read, value) || value->item != read->array->item) {
        read->section = M_Section(read, M_KIND_IMAGES, value->parts[0], value);
        read->array = value;
        read->edit =
            M_AddEdit(read, read->section, TRANSLATION_EDIT_IMAGE, "", value);
    }
    TRANSLATION_EDIT *const edit = M_Edit(read, read->edit);
    const char *const field = value->parts[1];
    if (strcmp(field, "path") == 0 && value->type == TOML_STRING) {
        // The path is relative to the folder of images.toml.
        const char *const file = read->load->path;
        const char *const slash = strrchr(file, '/');
        const int length = slash != nullptr ? (int)(slash - file + 1) : 0;
        char *const path = Str_Format("%.*s%s", length, file, value->string);
        edit->image.path = M_KeepFreed(read->load->translation, path);
        return;
    }
    const bool x = strcmp(field, "x") == 0;
    if (!x && strcmp(field, "y") != 0) {
        M_Warn(read, value, "a field that an image lacks");
        return;
    }
    const bool fits = value->type == TOML_INTEGER && value->integer >= INT32_MIN
        && value->integer <= INT32_MAX;
    if (!fits) {
        M_Warn(read, value, "a position that is not a number");
        return;
    }
    *(x ? &edit->image.x : &edit->image.y) = (int32_t)value->integer;
}

// Drops, with a warning, each image of read's copy that names no path.
static void M_DropPathless(M_READ *const read)
{
    TRANSLATION *const translation = read->load->translation;
    for (int32_t i = 0; i < translation->sections.count; i++) {
        TRANSLATION_EDITS *const edits = M_Edits(read, i);
        for (int32_t j = edits->count - 1; j >= 0; j--) {
            const TRANSLATION_EDIT *const edit = &edits->items[j];
            const bool pathless = edit->kind == TRANSLATION_EDIT_IMAGE
                && edit->image.path == nullptr;
            if (edit->source == read->where && pathless) {
                LOG_WARNING(
                    "%s, line %d: %s skipped: an image with no path",
                    edit->source, edit->line,
                    translation->sections.items[i].file.path);
                Array_OrderedRemove(edits, j);
            }
        }
    }
}

// Reads value, a line of a table file, as a REPLACE of its whole key with
// its text: a string as it is, an integer in decimal, a boolean as "true"
// or "false".
static void M_TableLine(M_READ *const read, const TOML_VALUE *const value)
{
    if (value->item >= 0) {
        M_Warn(read, value, "a list, which this file does not take");
        return;
    }
    TRANSLATION *const translation = read->load->translation;
    const char *text = nullptr;
    switch (value->type) {
    case TOML_STRING:
        text = M_Keep(translation, value->string);
        break;
    case TOML_INTEGER:
        text = M_KeepFreed(translation, Str_Format("%" PRId64, value->integer));
        break;
    case TOML_BOOLEAN:
        text = value->boolean ? "true" : "false";
        break;
    }
    const char *const key = M_Key(read, value, 0);
    const int32_t edit =
        M_AddEdit(read, read->section, TRANSLATION_EDIT_REPLACE, key, value);
    M_Edit(read, edit)->replace.text = text;
}

// Adds value, an element of a block or a key of an inline table in it, to
// the block of read's edit as a command.
static void M_Command(M_READ *const read, const TOML_VALUE *const value)
{
    TRANSLATION_COMMAND command = {
        .text = "",
        .source = read->where,
        .line = value->line,
    };
    if (value->depth == value->item_depth) {
        if (value->type != TOML_STRING) {
            M_Warn(read, value, "a command that is not a string or a table");
            return;
        }
        command.kind = TRANSLATION_COMMAND_TEXT;
        command.text = M_Keep(read->load->translation, value->string);
        Array_Append(M_Block(M_Edit(read, read->edit)), command);
        return;
    }
    const int32_t count = (int32_t)ARRAY_SIZE(m_CommandNames);
    const char *const name = value->parts[value->item_depth];
    int32_t kind = 0;
    while (kind < count && strcmp(name, m_CommandNames[kind]) != 0) {
        kind++;
    }
    if (value->depth != value->item_depth + 1 || kind == count) {
        M_Warn(read, value, "a command that the format lacks");
        return;
    }
    command.kind = (TRANSLATION_COMMAND_KIND)kind;
    const bool is_true = value->type == TOML_BOOLEAN && value->boolean;
    const bool is_number = value->type == TOML_INTEGER
        && value->integer >= INT32_MIN && value->integer <= INT32_MAX;
    const char *problem = nullptr;
    switch (command.kind) {
    case TRANSLATION_COMMAND_TEXT:
        if (value->type != TOML_STRING) {
            problem = "text takes a string";
            break;
        }
        command.text = M_Keep(read->load->translation, value->string);
        break;
    case TRANSLATION_COMMAND_BOX:
        if (!is_true) {
            problem = "box takes true";
        }
        break;
    case TRANSLATION_COMMAND_COLOR:
    case TRANSLATION_COMMAND_GAIJI:
    case TRANSLATION_COMMAND_DELAY:
        if (!is_number) {
            problem = "it takes a number";
        }
        break;
    case TRANSLATION_COMMAND_KEY:
        if (!is_number && !is_true) {
            problem = "key takes a number or true";
        }
        break;
    }
    if (problem != nullptr) {
        M_Warn(read, value, problem);
        return;
    }
    command.has_number = is_number;
    command.number = is_number ? (int32_t)value->integer : 0;
    Array_Append(M_Block(M_Edit(read, read->edit)), command);
}

// Reads into numbers the unit and line that value, in the table of unit
// N, names: line 0 for its title, line M for rows.M. Returns false when
// value's key, of key_depth parts, names neither.
static bool M_UnitLine(
    const TOML_VALUE *const value, const int32_t key_depth,
    int32_t *const numbers)
{
    const char *const *const parts = value->parts;
    numbers[1] = 0;
    if (key_depth == 2) {
        return strcmp(parts[1], "title") == 0;
    }
    return key_depth == 3 && strcmp(parts[1], "rows") == 0
        && Translation_ParseKey(parts[2], 1, &numbers[1]);
}

// Returns the key of the unit that value edits: "N.M" for line, the unit
// and line of a unit's table, or its key after the table's name when line
// is nullptr.
static const char *M_LineKey(
    M_READ *const read, const TOML_VALUE *const value,
    const int32_t *const line)
{
    if (line == nullptr) {
        return M_Key(read, value, 1);
    }
    char *const key = Str_Format("%d.%d", line[0], line[1]);
    return M_KeepFreed(read->load->translation, key);
}

// Reads value, a line of a text file: under [lines], a string that
// replaces the unit, false that deletes it, or a block whose first string
// replaces it and whose other elements follow; under [before] or [after],
// a block, or a string as a block of one text. Under [N], the table of
// unit N, title and rows.M are lines N.0 and N.M as under [lines].
static void M_TextLine(M_READ *const read, const TOML_VALUE *const value)
{
    const char *const table = value->parts[0];
    TRANSLATION_EDIT_KIND kind = TRANSLATION_EDIT_REPLACE;
    int32_t numbers[2];
    const bool unit = Translation_ParseKey(table, 1, &numbers[0]);
    if (strcmp(table, "before") == 0) {
        kind = TRANSLATION_EDIT_INSERT_BEFORE;
    } else if (strcmp(table, "after") == 0) {
        kind = TRANSLATION_EDIT_INSERT_AFTER;
    } else if (!unit && strcmp(table, "lines") != 0) {
        M_Warn(read, value, "a table that the format lacks");
        return;
    }
    const int32_t key_depth =
        value->item >= 0 ? value->item_depth : value->depth;
    if (key_depth < 2) {
        M_Warn(read, value, "no key");
        return;
    }
    if (unit && !M_UnitLine(value, key_depth, numbers)) {
        M_Warn(read, value, "a key that a unit's table lacks");
        return;
    }
    const int32_t *const line = unit ? numbers : nullptr;
    if (value->item >= 0) {
        if (!M_InArray(read, value)) {
            read->array = value;
            const char *const key = M_LineKey(read, value, line);
            read->edit = M_AddEdit(read, read->section, kind, key, value);
            if (kind == TRANSLATION_EDIT_REPLACE) {
                M_Edit(read, read->edit)->replace.text = "";
                if (value->item == 0 && value->depth == value->item_depth
                    && value->type == TOML_STRING) {
                    M_Edit(read, read->edit)->replace.text =
                        M_Keep(read->load->translation, value->string);
                    return;
                }
            }
        }
        M_Command(read, value);
        return;
    }
    read->array = nullptr;
    const bool deletes = kind == TRANSLATION_EDIT_REPLACE
        && value->type == TOML_BOOLEAN && !value->boolean;
    if (!deletes && value->type != TOML_STRING) {
        M_Warn(read, value, "a line that is not a string, false or a list");
        return;
    }
    const char *const key = M_LineKey(read, value, line);
    if (deletes) {
        M_AddEdit(read, read->section, TRANSLATION_EDIT_DELETE, key, value);
        return;
    }
    const char *const text = M_Keep(read->load->translation, value->string);
    const int32_t edit = M_AddEdit(read, read->section, kind, key, value);
    if (kind == TRANSLATION_EDIT_REPLACE) {
        M_Edit(read, edit)->replace.text = text;
        return;
    }
    const TRANSLATION_COMMAND command = {
        .kind = TRANSLATION_COMMAND_TEXT,
        .text = text,
        .source = read->where,
        .line = value->line,
    };
    Array_Append(M_Block(M_Edit(read, edit)), command);
}

static void M_ReadValues(M_READ *const read, const TOML *const toml)
{
    const M_LOAD *const load = read->load;
    for (int32_t i = 0; i < toml->count; i++) {
        const TOML_VALUE *const value = &toml->values[i];
        if (i == 0 && load->file == M_FILE_TEXT) {
            read->section = M_Section(read, M_KIND_TEXT, load->name, value);
        } else if (i == 0 && load->file == M_FILE_TABLE) {
            read->section = M_Section(read, M_KIND_TABLE, load->name, value);
        }
        switch (load->file) {
        case M_FILE_STRINGS:
            M_String(read, value);
            break;
        case M_FILE_IMAGES:
            M_Image(read, value);
            break;
        case M_FILE_TABLE:
            M_TableLine(read, value);
            break;
        case M_FILE_TEXT:
            M_TextLine(read, value);
            break;
        }
    }
    if (load->file == M_FILE_IMAGES) {
        M_DropPathless(read);
    }
}

static RESULT M_ReadCopy(
    void *const user, const char *const source_name, READER *const file)
{
    M_LOAD *const load = user;
    TRANSLATION *const translation = load->translation;
    char *const where = Str_Format("%s in %s", load->path, source_name);
    M_READ read = {
        .load = load,
        .where = M_KeepFreed(translation, where),
        .section = -1,
    };
    load->read++;
    const size_t size = Reader_Remaining(file);
    const char *const text = Reader_Borrow(file, size);
    MUST(Reader_Result(file));
    TOML *toml = nullptr;
    const RESULT parsed = Toml_Parse(text, size, translation->allocator, &toml);
    if (!IS_OK(parsed)) {
        Result_Log(
            Result_Prefix(parsed, "%s skipped", read.where), LOG_LEVEL_WARNING);
        return OK;
    }
    M_ReadValues(&read, toml);
    Toml_Free(toml);
    return OK;
}

typedef ARRAY(char *) M_NAMES;

static void M_AddName(void *const user, const char *const name)
{
    if (M_IsToml(name)) {
        Array_Append((M_NAMES *)user, Str_Dup(name));
    }
}

// Reads every copy of each *.toml file in folder, a path below files,
// with "" for the root.
static RESULT M_ReadFolder(
    M_LOAD *const load, VFS *const files, const char *const folder,
    const M_FILE file)
{
    M_NAMES names;
    Array_Create(&names, &g_HeapAllocator);
    Vfs_List(files, folder, M_AddName, &names);
    RESULT result = OK;
    for (int32_t i = 0; i < names.count; i++) {
        char *const path = folder[0] != '\0'
            ? Str_Format("%s/%s", folder, names.items[i])
            : Str_Dup(names.items[i]);
        char *const name = M_BaseName(path);
        load->path = path;
        load->name = name;
        load->file = file;
        if (file == M_FILE_TABLE && Str_EqualIgnoreCase(name, "strings")) {
            load->file = M_FILE_STRINGS;
        } else if (
            file == M_FILE_TABLE && Str_EqualIgnoreCase(name, "images")) {
            load->file = M_FILE_IMAGES;
        }
        if (IS_OK(result)) {
            result = Vfs_OpenEach(files, path, VFS_IN_MEMORY, M_ReadCopy, load);
        }
        Mem_Free(name);
        Mem_Free(path);
        Mem_Free(names.items[i]);
    }
    Array_Free(&names);
    return result;
}

RESULT Translation_Load(
    VFS *const files, const char *const path, const ALLOCATOR *const allocator,
    TRANSLATION **const out)
{
    *out = nullptr;
    TRANSLATION *const translation =
        Allocator_AllocZ(allocator, sizeof(*translation));
    translation->allocator = allocator;
    Array_Create(&translation->texts, allocator);
    Array_Create(&translation->sections, allocator);
    Array_Create(&translation->strings, allocator);
    M_LOAD load = { .translation = translation };
    RESULT result = M_ReadFolder(&load, files, path, M_FILE_TABLE);
    for (size_t i = 0; IS_OK(result) && i < ARRAY_SIZE(m_TextFolders); i++) {
        char *const folder = path[0] != '\0'
            ? Str_Format("%s/%s", path, m_TextFolders[i])
            : Str_Dup(m_TextFolders[i]);
        result = M_ReadFolder(&load, files, folder, M_FILE_TEXT);
        Mem_Free(folder);
    }
    if (!IS_OK(result) || load.read == 0) {
        Translation_Free(translation);
        return result;
    }
    *out = translation;
    return OK;
}

void Translation_Free(TRANSLATION *const translation)
{
    if (translation == nullptr) {
        return;
    }
    const ALLOCATOR *const allocator = translation->allocator;
    for (int32_t i = 0; i < translation->sections.count; i++) {
        TRANSLATION_FILE *const file = &translation->sections.items[i].file;
        for (int32_t j = 0; j < file->edits.count; j++) {
            TRANSLATION_COMMANDS *const block = M_Block(&file->edits.items[j]);
            if (block != nullptr) {
                Array_Free(block);
            }
        }
        Array_Free(&file->edits);
    }
    for (int32_t i = 0; i < translation->texts.count; i++) {
        char *const text = translation->texts.items[i];
        Allocator_Free(allocator, text, strlen(text) + 1);
    }
    Array_Free(&translation->texts);
    Array_Free(&translation->sections);
    Array_Free(&translation->strings);
    Allocator_Free(allocator, translation, sizeof(*translation));
}

// Returns whether path has an extension: a '.' after its last '/'.
static bool M_HasExtension(const char *const path)
{
    const char *const dot = strrchr(path, '.');
    return dot != nullptr && strchr(dot, '/') == nullptr
        && strchr(dot, '\\') == nullptr;
}

const TRANSLATION_FILE *Translation_FindFile(
    const TRANSLATION *const translation, const char *const path)
{
    if (translation == nullptr) {
        return nullptr;
    }
    int32_t index = M_FindSection(translation, M_KIND_IMAGES, path);
    if (index < 0) {
        char *const name = M_BaseName(path);
        index = M_FindSection(translation, M_KIND_TEXT, name);
        Mem_Free(name);
    }
    if (index < 0 && !M_HasExtension(path)) {
        index = M_FindSection(translation, M_KIND_TABLE, path);
    }
    if (index < 0) {
        return nullptr;
    }
    M_SECTION *const section = &translation->sections.items[index];
    section->used = true;
    return &section->file;
}

// Returns the position of key in keys, in any case, or -1.
static int32_t M_FindKey(
    const char *const *const keys, const int32_t count, const char *const key)
{
    for (int32_t i = 0; i < count; i++) {
        if (Str_EqualIgnoreCase(keys[i], key)) {
            return i;
        }
    }
    return -1;
}

void Translation_LoadStrings(
    const TRANSLATION *const translation, const char *const *const keys,
    const char *const *const defaults, const int32_t count,
    const char **const texts)
{
    Translation_FreeStrings(defaults, count, texts);
    if (translation == nullptr) {
        return;
    }
    for (int32_t i = 0; i < translation->strings.count; i++) {
        const M_STRING *const entry = &translation->strings.items[i];
        const int32_t index = M_FindKey(keys, count, entry->key);
        const char *problem = nullptr;
        if (index < 0) {
            problem = "a key that the game does not have";
        } else if (!Str_TakesSameArguments(defaults[index], entry->text)) {
            problem = "other printf conversions than the game's text";
        }
        if (problem != nullptr) {
            LOG_WARNING(
                "%s, line %d: %s skipped: %s", entry->source, entry->line,
                entry->key, problem);
            continue;
        }
        if (texts[index] != defaults[index]) {
            Mem_Free((char *)texts[index]);
        }
        texts[index] = Str_Dup(entry->text);
    }
}

void Translation_FreeStrings(
    const char *const *const defaults, const int32_t count,
    const char **const texts)
{
    for (int32_t i = 0; i < count; i++) {
        if (texts[i] != defaults[i]) {
            Mem_Free((char *)texts[i]);
            texts[i] = defaults[i];
        }
    }
}

void Translation_WarnUnused(const TRANSLATION *const translation)
{
    if (translation == nullptr) {
        return;
    }
    for (int32_t i = 0; i < translation->sections.count; i++) {
        const M_SECTION *const section = &translation->sections.items[i];
        if (!section->used) {
            LOG_WARNING(
                "%s, line %d: %s skipped: the game translates no data file "
                "by that name",
                section->file.source, section->file.line, section->file.path);
        }
    }
}

bool Translation_ParseKey(
    const char *const key, const int32_t count, int32_t *const numbers)
{
    const char *c = key;
    for (int32_t i = 0; i < count; i++) {
        if (i > 0 && *c++ != '.') {
            return false;
        }
        if (*c < '0' || *c > '9'
            || (c[0] == '0' && c[1] >= '0' && c[1] <= '9')) {
            return false;
        }
        int32_t number = 0;
        while (*c >= '0' && *c <= '9') {
            if (number > (INT32_MAX - 9) / 10) {
                return false;
            }
            number = number * 10 + (*c++ - '0');
        }
        numbers[i] = number;
    }
    return *c == '\0';
}

const TRANSLATION_EDIT *TranslationFile_FindEdit(
    const TRANSLATION_FILE *const file, const char *const key)
{
    const TRANSLATION_EDIT *found = nullptr;
    for (int32_t i = 0; file != nullptr && i < file->edits.count; i++) {
        const TRANSLATION_EDIT *const edit = &file->edits.items[i];
        const bool line = edit->kind == TRANSLATION_EDIT_REPLACE
            || edit->kind == TRANSLATION_EDIT_DELETE;
        if (line && strcmp(edit->key, key) == 0) {
            found = edit;
        }
    }
    return found;
}

const TRANSLATION_EDIT *TranslationFile_NextInsert(
    const TRANSLATION_FILE *const file, const char *const key,
    const TRANSLATION_EDIT_KIND kind, int32_t *const cursor)
{
    const int32_t count = file != nullptr ? file->edits.count : 0;
    for (int32_t i = *cursor + 1; i < count; i++) {
        const TRANSLATION_EDIT *const edit = &file->edits.items[i];
        if (edit->kind == kind && strcmp(edit->key, key) == 0) {
            *cursor = i;
            return edit;
        }
    }
    *cursor = count;
    return nullptr;
}

void TranslationFile_WarnUnknown(
    const TRANSLATION_FILE *const file, const void *const structure,
    bool (*const has_key)(const void *structure, const char *key))
{
    for (int32_t i = 0; file != nullptr && i < file->edits.count; i++) {
        const TRANSLATION_EDIT *const edit = &file->edits.items[i];
        if (edit->kind == TRANSLATION_EDIT_IMAGE) {
            TranslationEdit_Warn(edit, "the game takes no image here");
        } else if (!has_key(structure, edit->key)) {
            TranslationEdit_Warn(edit, "the data file has no such unit");
        }
    }
}

void TranslationEdit_Warn(
    const TRANSLATION_EDIT *const edit, const char *const problem)
{
    static const char *const names[] = {
        [TRANSLATION_EDIT_REPLACE] = "lines.",
        [TRANSLATION_EDIT_DELETE] = "lines.",
        [TRANSLATION_EDIT_INSERT_BEFORE] = "before.",
        [TRANSLATION_EDIT_INSERT_AFTER] = "after.",
        [TRANSLATION_EDIT_IMAGE] = "image ",
    };
    const char *const what =
        edit->kind == TRANSLATION_EDIT_IMAGE ? edit->image.path : edit->key;
    LOG_WARNING(
        "%s, line %d: %s%s skipped: %s", edit->source, edit->line,
        names[edit->kind], what, problem);
}

void TranslationCommand_Warn(
    const TRANSLATION_COMMAND *const command, const char *const problem)
{
    LOG_WARNING(
        "%s, line %d: %s skipped: %s", command->source, command->line,
        m_CommandNames[command->kind], problem);
}
