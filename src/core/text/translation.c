#include "core/text/translation.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "core/io/reader.h"
#include "core/vfs/mount.h"

#include <stdlib.h>
#include <string.h>

#define M_INCLUDE_DEPTH 16

// One line of a [strings] section. copy is the copy of the file that gave
// it, counted from 0, the lowest; source and line say where it was written.
typedef struct {
    const char *key;
    const char *text;
    int32_t copy;
    const char *source;
    int32_t line;
} M_STRING;

typedef ARRAY(char *) M_TEXTS;
typedef ARRAY(TRANSLATION_FILE) M_FILES;
typedef ARRAY(M_STRING) M_STRINGS;

struct TRANSLATION {
    const ALLOCATOR *allocator;
    M_TEXTS texts;
    M_FILES files;
    bool *used; // per file: whether game code asked for it
    M_STRINGS strings;
};

// Says which section the statements belong to.
typedef enum {
    M_SECTION_NONE,
    M_SECTION_SKIPPED, // a section header that was skipped
    M_SECTION_STRINGS,
    M_SECTION_FILE,
} M_SECTION;

typedef struct {
    TRANSLATION *translation;
    VFS *files;
    // The source that the root copy came from; includes read from it too.
    const char *source_name;
    // The copy being read, counted from 0, the lowest.
    int32_t copy;
    // The paths being read, from the root copy down.
    const char *reading[M_INCLUDE_DEPTH];
    int32_t depth;
} M_LOAD;

typedef struct {
    M_LOAD *load;
    const char *path; // the path being read
    const char *where; // path and source, for warnings
    int32_t line;
    M_SECTION section;
    int32_t file; // the TRANSLATION_FILE of M_SECTION_FILE
    bool in_block; // indented lines add to the last edit
} M_READ;

typedef struct {
    const M_READ *parent;
    const char *path;
    bool found;
} M_INCLUDE;

// Returns the size of the used flags, with one to spare so that a
// translation without data files still allocates them.
static size_t M_UsedSize(const TRANSLATION *const translation)
{
    return (size_t)(translation->files.count + 1) * sizeof(bool);
}

static RESULT M_ReadFile(
    M_LOAD *load, const M_READ *parent, const char *path, READER *file);

static char *M_Keep(TRANSLATION *const translation, const char *const text)
{
    char *const copy = Str_DupWith(translation->allocator, text);
    Array_Append(&translation->texts, copy);
    return copy;
}

static void M_Warn(
    const M_READ *const read, const char *const statement,
    const char *const problem)
{
    LOG_WARNING(
        "%s, line %d: %s skipped: %s", read->where, read->line, statement,
        problem);
}

static bool M_IsBlank(const char c)
{
    return c == ' ' || c == '\t';
}

// Cuts line at its comment and trims its ends, in place.
static char *M_Trim(char *const line)
{
    char *start = line;
    while (M_IsBlank(*start)) {
        start++;
    }
    char *end = start;
    for (char *c = start; *c != '\0'; c++) {
        if (*c == '#' && (c == start || M_IsBlank(c[-1]))) {
            break;
        }
        if (*c == '\\' && c[1] != '\0') {
            c++;
        }
        if (!M_IsBlank(*c)) {
            end = c + 1;
        }
    }
    *end = '\0';
    return start;
}

// Splits the first word off text, in place, and returns the rest with
// its leading blanks skipped.
static char *M_SplitWord(char *const text)
{
    char *c = text;
    while (*c != '\0' && !M_IsBlank(*c)) {
        c++;
    }
    if (*c == '\0') {
        return c;
    }
    *c++ = '\0';
    while (M_IsBlank(*c)) {
        c++;
    }
    return c;
}

// Splits text at its first '=', in place, trimming the blanks before it,
// and returns the rest with its leading blanks skipped, or nullptr when
// text has no '='.
static char *M_SplitAtEquals(char *const text)
{
    char *const equals = strchr(text, '=');
    if (equals == nullptr) {
        return nullptr;
    }
    char *end = equals;
    while (end > text && M_IsBlank(end[-1])) {
        end--;
    }
    *end = '\0';
    char *rest = equals + 1;
    while (M_IsBlank(*rest)) {
        rest++;
    }
    return rest;
}

// Tells whether statement starts with the word of a directive.
static bool M_IsDirective(const char *const statement)
{
    static const char *const directives[] = { "include", "game", "language" };
    const size_t length = strcspn(statement, " \t");
    for (size_t i = 0; i < ARRAY_SIZE(directives); i++) {
        const bool match = strlen(directives[i]) == length
            && strncmp(statement, directives[i], length) == 0;
        if (match) {
            return true;
        }
    }
    return false;
}

// Replaces the escapes of text in place, and tells whether each was one
// of the format's.
static bool M_Unescape(char *const text)
{
    char *out = text;
    for (const char *c = text; *c != '\0'; c++) {
        if (*c != '\\') {
            *out++ = *c;
            continue;
        }
        c++;
        switch (*c) {
        case 'n':
            *out++ = '\n';
            break;
        case 't':
            *out++ = '\t';
            break;
        case 'r':
            *out++ = '\r';
            break;
        case 's':
            *out++ = ' ';
            break;
        case '#':
        case '\\':
            *out++ = *c;
            break;
        default:
            return false;
        }
    }
    *out = '\0';
    return true;
}

// Returns the directory part of path, with its trailing '/', in a buffer
// that the caller frees.
static char *M_Directory(const char *const path)
{
    const char *const slash = strrchr(path, '/');
    const int length = slash != nullptr ? (int)(slash - path + 1) : 0;
    return Str_Format("%.*s", length, path);
}

static char *M_Relative(M_READ *const read, const char *const name)
{
    char *const directory = M_Directory(read->path);
    char *const joined = Str_Format("%s%s", directory, name);
    Mem_Free(directory);
    char *const kept = M_Keep(read->load->translation, joined);
    Mem_Free(joined);
    return kept;
}

static int32_t M_FindFile(
    const TRANSLATION *const translation, const char *const path)
{
    for (int32_t i = 0; i < translation->files.count; i++) {
        if (Str_EqualIgnoreCase(translation->files.items[i].path, path)) {
            return i;
        }
    }
    return -1;
}

static void M_Section(M_READ *const read, char *const statement)
{
    TRANSLATION *const translation = read->load->translation;
    const size_t length = strlen(statement);
    read->section = M_SECTION_SKIPPED;
    if (length < 3 || statement[length - 1] != ']') {
        M_Warn(read, statement, "a section with no name or no ']'");
        return;
    }
    statement[length - 1] = '\0';
    char *const name = statement + 1;
    if (strcmp(name, "strings") == 0) {
        read->section = M_SECTION_STRINGS;
        return;
    }
    for (char *c = name; *c != '\0'; c++) {
        if (*c == '\\') {
            *c = '/';
        }
    }
    read->section = M_SECTION_FILE;
    read->file = M_FindFile(translation, name);
    if (read->file < 0) {
        read->file = translation->files.count;
        TRANSLATION_FILE *const file = Array_AddOne(&translation->files);
        file->path = M_Keep(translation, name);
        file->source = read->where;
        file->line = read->line;
        Array_Create(&file->edits, translation->allocator);
    }
}

static RESULT M_VisitInclude(
    void *const user, const char *const source_name, READER *const file)
{
    M_INCLUDE *const include = user;
    M_LOAD *const load = include->parent->load;
    if (include->found || strcmp(source_name, load->source_name) != 0) {
        return OK;
    }
    include->found = true;
    return M_ReadFile(load, include->parent, include->path, file);
}

static RESULT M_Include(M_READ *const read, char *const name)
{
    M_LOAD *const load = read->load;
    if (*name == '\0') {
        M_Warn(read, "include", "no path");
        return OK;
    }
    const char *const path = M_Relative(read, name);
    for (int32_t i = 0; i < load->depth; i++) {
        if (Str_EqualIgnoreCase(load->reading[i], path)) {
            M_Warn(read, path, "an include of a file being read");
            return OK;
        }
    }
    if (load->depth == M_INCLUDE_DEPTH) {
        M_Warn(read, path, "includes nested too deep");
        return OK;
    }
    M_INCLUDE include = { read, path, false };
    if (Vfs_Exists(load->files, path)) {
        MUST(Vfs_OpenEach(
            load->files, path, VFS_IN_MEMORY, M_VisitInclude, &include));
    }
    if (!include.found) {
        M_Warn(read, path, "a missing include");
    }
    return OK;
}

static void M_String(M_READ *const read, char *const line)
{
    TRANSLATION *const translation = read->load->translation;
    char *const key = line;
    char *const text = M_SplitAtEquals(line);
    if (text == nullptr) {
        M_Warn(read, line, "no '='");
        return;
    }
    if (*key == '\0') {
        M_Warn(read, "=", "no key");
        return;
    }
    if (!M_Unescape(text)) {
        M_Warn(read, key, "an escape that the format lacks");
        return;
    }
    const M_STRING entry = {
        .key = M_Keep(translation, key),
        .text = M_Keep(translation, text),
        .copy = read->load->copy,
        .source = read->where,
        .line = read->line,
    };
    Array_Append(&translation->strings, entry);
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

static TRANSLATION_EDIT *M_AddEdit(
    M_READ *const read, const TRANSLATION_EDIT_KIND kind, const char *const key)
{
    TRANSLATION *const translation = read->load->translation;
    TRANSLATION_FILE *const file = &translation->files.items[read->file];
    TRANSLATION_EDIT *const edit = Array_AddOne(&file->edits);
    memset(edit, 0, sizeof(*edit));
    edit->kind = kind;
    edit->key = M_Keep(translation, key);
    edit->source = read->where;
    edit->line = read->line;
    TRANSLATION_COMMANDS *const block = M_Block(edit);
    if (block != nullptr) {
        Array_Create(block, translation->allocator);
    }
    return edit;
}

// Reads text, which has no blanks around it, as "X Y": two numbers with
// blanks between them. Returns false when text is anything else.
static bool M_ParsePosition(
    const char *const text, int32_t *const x, int32_t *const y)
{
    char *end;
    const long long first = strtoll(text, &end, 0);
    if (end == text || !M_IsBlank(*end)) {
        return false;
    }
    const char *const rest = end;
    const long long second = strtoll(rest, &end, 0);
    if (end == rest || *end != '\0') {
        return false;
    }
    const bool fits = first >= INT32_MIN && first <= INT32_MAX
        && second >= INT32_MIN && second <= INT32_MAX;
    *x = (int32_t)first;
    *y = (int32_t)second;
    return fits;
}

static void M_Edit(M_READ *const read, char *const word, char *const rest)
{
    TRANSLATION *const translation = read->load->translation;
    if (strcmp(word, "image") == 0) {
        if (*rest == '\0') {
            M_Warn(read, word, "no path");
            return;
        }
        char *const position = M_SplitWord(rest);
        int32_t x = 0;
        int32_t y = 0;
        if (*position != '\0' && !M_ParsePosition(position, &x, &y)) {
            M_Warn(read, position, "a position that is not two numbers");
            return;
        }
        TRANSLATION_EDIT *const edit =
            M_AddEdit(read, TRANSLATION_EDIT_IMAGE, "");
        edit->image.path = M_Relative(read, rest);
        edit->image.x = x;
        edit->image.y = y;
        return;
    }
    char *const key = rest;
    char *const text = M_SplitWord(rest);
    if (*key == '\0') {
        M_Warn(read, word, "no key");
        return;
    }
    if (strcmp(word, "line") == 0) {
        if (!M_Unescape(text)) {
            M_Warn(read, key, "an escape that the format lacks");
            return;
        }
        TRANSLATION_EDIT *const edit =
            M_AddEdit(read, TRANSLATION_EDIT_REPLACE, key);
        edit->replace.text = M_Keep(translation, text);
        read->in_block = true;
        return;
    }
    TRANSLATION_EDIT_KIND kind;
    if (strcmp(word, "delete") == 0) {
        kind = TRANSLATION_EDIT_DELETE;
    } else if (strcmp(word, "after") == 0) {
        kind = TRANSLATION_EDIT_INSERT_AFTER;
    } else if (strcmp(word, "before") == 0) {
        kind = TRANSLATION_EDIT_INSERT_BEFORE;
    } else {
        M_Warn(read, word, "a statement that the format lacks");
        return;
    }
    if (*text != '\0') {
        M_Warn(read, key, "text after the key");
        return;
    }
    M_AddEdit(read, kind, key);
    read->in_block = kind != TRANSLATION_EDIT_DELETE;
}

// The name of each block command, as a block writes it.
static const char *const m_CommandNames[] = {
    [TRANSLATION_COMMAND_TEXT] = "text",
    [TRANSLATION_COMMAND_BOX] = "box",
    [TRANSLATION_COMMAND_COLOR] = "color",
    [TRANSLATION_COMMAND_GAIJI] = "gaiji",
    [TRANSLATION_COMMAND_DELAY] = "delay",
    [TRANSLATION_COMMAND_KEY] = "key",
};

// Reads text, which has no blanks around it, as one number into *out.
// Returns false when text is anything else.
static bool M_ParseNumber(const char *const text, int32_t *const out)
{
    if (*text == '\0') {
        return false;
    }
    char *end;
    const long long number = strtoll(text, &end, 0);
    if (*end != '\0' || number < INT32_MIN || number > INT32_MAX) {
        return false;
    }
    *out = (int32_t)number;
    return true;
}

static void M_Command(M_READ *const read, char *const word, char *const rest)
{
    TRANSLATION *const translation = read->load->translation;
    TRANSLATION_FILE *const file = &translation->files.items[read->file];
    TRANSLATION_EDIT *const edit = &file->edits.items[file->edits.count - 1];
    const int32_t count = (int32_t)ARRAY_SIZE(m_CommandNames);
    int32_t kind = 0;
    while (kind < count && strcmp(word, m_CommandNames[kind]) != 0) {
        kind++;
    }
    if (kind == count) {
        M_Warn(read, word, "a command that the format lacks");
        return;
    }
    if (!M_Unescape(rest)) {
        M_Warn(read, word, "an escape that the format lacks");
        return;
    }
    TRANSLATION_COMMAND command = {
        .kind = (TRANSLATION_COMMAND_KIND)kind,
        .text = "",
        .source = read->where,
        .line = read->line,
    };
    switch (command.kind) {
    case TRANSLATION_COMMAND_TEXT:
        command.text = M_Keep(translation, rest);
        break;
    case TRANSLATION_COMMAND_BOX:
        if (*rest != '\0') {
            M_Warn(read, word, "box takes no argument");
            return;
        }
        break;
    case TRANSLATION_COMMAND_COLOR:
    case TRANSLATION_COMMAND_GAIJI:
    case TRANSLATION_COMMAND_DELAY:
        command.has_number = M_ParseNumber(rest, &command.number);
        if (!command.has_number) {
            M_Warn(read, word, "it needs one number");
            return;
        }
        break;
    case TRANSLATION_COMMAND_KEY:
        command.has_number = M_ParseNumber(rest, &command.number);
        if (!command.has_number && *rest != '\0') {
            M_Warn(read, word, "it takes at most one number");
            return;
        }
        break;
    }
    Array_Append(M_Block(edit), command);
}

static RESULT M_Directive(M_READ *const read, char *const word, char *rest)
{
    if (strcmp(word, "include") == 0) {
        return M_Include(read, rest);
    }
    if (*rest == '\0') {
        M_Warn(read, word, "no value");
    }
    return OK;
}

static RESULT M_Statement(M_READ *const read, char *const line)
{
    const bool indented = M_IsBlank(line[0]);
    char *const statement = M_Trim(line);
    if (*statement == '\0') {
        return OK;
    }
    if (indented && read->in_block) {
        char *const rest = M_SplitWord(statement);
        M_Command(read, statement, rest);
        return OK;
    }
    read->in_block = false;
    if (indented) {
        M_Warn(read, statement, "an indented line outside a block");
        return OK;
    }
    if (statement[0] == '[') {
        M_Section(read, statement);
        return OK;
    }
    if (M_IsDirective(statement)) {
        char *const rest = M_SplitWord(statement);
        return M_Directive(read, statement, rest);
    }
    switch (read->section) {
    case M_SECTION_NONE:
        M_SplitWord(statement);
        M_Warn(read, statement, "a statement outside a section");
        break;
    case M_SECTION_SKIPPED:
        break;
    case M_SECTION_STRINGS:
        M_String(read, statement);
        break;
    case M_SECTION_FILE: {
        char *const rest = M_SplitWord(statement);
        M_Edit(read, statement, rest);
        break;
    }
    }
    return OK;
}

// Moves file past the UTF-8 BOM at its position, if one is there.
static void M_SkipBom(READER *const file)
{
    static const uint8_t bom[] = { 0xEF, 0xBB, 0xBF };
    const size_t bom_size = sizeof(bom);
    if (Reader_Remaining(file) >= bom_size
        && memcmp(Reader_Borrow(file, bom_size), bom, bom_size) != 0) {
        Reader_Seek(file, Reader_Tell(file) - bom_size);
    }
}

// Reads file at path, in the section of parent when it is an include.
static RESULT M_ReadFile(
    M_LOAD *const load, const M_READ *const parent, const char *const path,
    READER *const file)
{
    char *const where = Str_Format("%s in %s", path, load->source_name);
    M_READ read = {
        .load = load,
        .path = path,
        .where = M_Keep(load->translation, where),
    };
    if (parent != nullptr) {
        read.section = parent->section;
        read.file = parent->file;
    }
    Mem_Free(where);
    M_SkipBom(file);
    const size_t size = Reader_Remaining(file);
    char *const text = Mem_Alloc(size + 1);
    Reader_ReadBytes(file, text, size);
    text[size] = '\0';
    load->reading[load->depth++] = path;
    RESULT result = OK;
    char *line = text;
    while (IS_OK(result) && line < text + size) {
        char *const end = strchr(line, '\n');
        char *const next = end != nullptr ? end + 1 : text + size;
        if (end != nullptr) {
            *end = '\0';
        }
        const size_t length = strlen(line);
        if (length > 0 && line[length - 1] == '\r') {
            line[length - 1] = '\0';
        }
        read.line++;
        result = M_Statement(&read, line);
        line = next;
    }
    load->depth--;
    Mem_Free(text);
    MUST(result);
    return Reader_Result(file);
}

static RESULT M_ReadCopy(
    void *const user, const char *const source_name, READER *const file)
{
    M_LOAD *const load = user;
    load->source_name = source_name;
    const char *const path = load->reading[0];
    load->depth = 0;
    const RESULT result = M_ReadFile(load, nullptr, path, file);
    load->copy++;
    return result;
}

RESULT Translation_Load(
    VFS *const files, const char *const path, const ALLOCATOR *const allocator,
    TRANSLATION **const out)
{
    *out = nullptr;
    if (!Vfs_Exists(files, path)) {
        return OK;
    }
    TRANSLATION *const translation =
        Allocator_AllocZ(allocator, sizeof(*translation));
    translation->allocator = allocator;
    Array_Create(&translation->texts, allocator);
    Array_Create(&translation->files, allocator);
    Array_Create(&translation->strings, allocator);
    M_LOAD load = {
        .translation = translation,
        .files = files,
        .reading = { path },
    };
    const RESULT result =
        Vfs_OpenEach(files, path, VFS_IN_MEMORY, M_ReadCopy, &load);
    if (!IS_OK(result)) {
        Translation_Free(translation);
        return result;
    }
    translation->used = Allocator_AllocZ(allocator, M_UsedSize(translation));
    *out = translation;
    return OK;
}

void Translation_Free(TRANSLATION *const translation)
{
    if (translation == nullptr) {
        return;
    }
    const ALLOCATOR *const allocator = translation->allocator;
    for (int32_t i = 0; i < translation->files.count; i++) {
        TRANSLATION_FILE *const file = &translation->files.items[i];
        for (int32_t j = 0; j < file->edits.count; j++) {
            TRANSLATION_EDIT *const edit = &file->edits.items[j];
            TRANSLATION_COMMANDS *const block = M_Block(edit);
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
    Allocator_Free(allocator, translation->used, M_UsedSize(translation));
    Array_Free(&translation->files);
    Array_Free(&translation->strings);
    Allocator_Free(allocator, translation, sizeof(*translation));
}

const TRANSLATION_FILE *Translation_FindFile(
    const TRANSLATION *const translation, const char *const path)
{
    if (translation == nullptr) {
        return nullptr;
    }
    const int32_t index = M_FindFile(translation, path);
    if (index < 0) {
        return nullptr;
    }
    translation->used[index] = true;
    return &translation->files.items[index];
}

// Returns the position of key in keys, or -1.
static int32_t M_FindKey(
    const char *const *const keys, const int32_t count, const char *const key)
{
    for (int32_t i = 0; i < count; i++) {
        if (strcmp(keys[i], key) == 0) {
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
    // The copy that gave each text, so that a copy keeps its first line.
    int32_t *const given = Mem_AllocArr((size_t)count, sizeof(*given));
    for (int32_t i = 0; i < count; i++) {
        given[i] = -1;
    }
    for (int32_t i = 0; i < translation->strings.count; i++) {
        const M_STRING *const entry = &translation->strings.items[i];
        const int32_t index = M_FindKey(keys, count, entry->key);
        const char *problem = nullptr;
        if (index < 0) {
            problem = "a key that the game does not have";
        } else if (given[index] == entry->copy) {
            problem = "a key that this copy gave before";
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
        given[index] = entry->copy;
    }
    Mem_Free(given);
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
    for (int32_t i = 0; i < translation->files.count; i++) {
        const TRANSLATION_FILE *const file = &translation->files.items[i];
        if (!translation->used[i]) {
            LOG_WARNING(
                "%s, line %d: [%s] skipped: the game translates no data file "
                "by that name",
                file->source, file->line, file->path);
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
        [TRANSLATION_EDIT_REPLACE] = "line",
        [TRANSLATION_EDIT_DELETE] = "delete",
        [TRANSLATION_EDIT_INSERT_BEFORE] = "before",
        [TRANSLATION_EDIT_INSERT_AFTER] = "after",
        [TRANSLATION_EDIT_IMAGE] = "image",
    };
    const char *const what =
        edit->kind == TRANSLATION_EDIT_IMAGE ? edit->image.path : edit->key;
    LOG_WARNING(
        "%s, line %d: %s %s skipped: %s", edit->source, edit->line,
        names[edit->kind], what, problem);
}

void TranslationCommand_Warn(
    const TRANSLATION_COMMAND *const command, const char *const problem)
{
    LOG_WARNING(
        "%s, line %d: %s skipped: %s", command->source, command->line,
        m_CommandNames[command->kind], problem);
}
