#include "core/text/string_table.h"

#include "core/base/array.h"
#include "core/base/log.h"
#include "core/base/string.h"
#include "core/io/reader.h"
#include "core/vfs/mount.h"

#include <string.h>

struct STRING_TABLE {
    const ALLOCATOR *allocator;
    const char *const *keys;
    int32_t count;
    // Holds the text of each key in the lowest copy, nullptr until it gives
    // it.
    char **lowest;
    // Holds the text of each key in the highest copy above that gives it,
    // or nullptr.
    char **texts;
};

// Says how a field of a line ended.
typedef enum {
    M_END_TAB,
    M_END_LINE,
    M_END_FILE,
} M_END;

typedef struct {
    STRING_TABLE *table;
    // Counts the copies read so far; copy 0 is the lowest.
    int32_t copies;
    // Marks the keys that the copy being read has given.
    bool *given;
    STRING_TABLE_FIELD key;
    STRING_TABLE_FIELD text;
} M_LOAD;

static void M_FreeText(const STRING_TABLE *const table, char *const text)
{
    if (text != nullptr) {
        Allocator_Free(table->allocator, text, strlen(text) + 1);
    }
}

// Returns the byte that the escape "\<byte>" stands for, or 0 for an escape
// that the format does not have.
static char M_Unescape(const uint8_t byte)
{
    switch (byte) {
    case 'n':
        return '\n';
    case 't':
        return '\t';
    case 'r':
        return '\r';
    case '\\':
        return '\\';
    default:
        return 0;
    }
}

// Reads the bytes of a field into field, up to a tab when tab_ends is set,
// and up to the end of the line. With unescape, replaces the escapes and
// sets bad_escape on one that the format does not have. Drops the '\r' of
// a "\r\n" line end, and ends field with a '\0'.
static M_END M_ReadField(
    READER *const file, const bool tab_ends, const bool unescape,
    STRING_TABLE_FIELD *const field, bool *const bad_escape)
{
    Array_Clear(field);
    M_END end = M_END_FILE;
    bool after_cr = false;
    while (Reader_Remaining(file) > 0) {
        const uint8_t byte = Reader_ReadU8(file);
        if (byte == '\n') {
            field->count -= after_cr ? 1 : 0;
            end = M_END_LINE;
            break;
        }
        after_cr = byte == '\r';
        if (byte == '\t' && tab_ends) {
            end = M_END_TAB;
            break;
        }
        if (byte == '\\' && unescape) {
            const uint8_t next =
                Reader_Remaining(file) > 0 ? Reader_ReadU8(file) : (uint8_t)0;
            const char unescaped = M_Unescape(next);
            *bad_escape = *bad_escape || unescaped == 0;
            Array_Append(field, unescaped);
            after_cr = false;
            continue;
        }
        Array_Append(field, (char)byte);
    }
    Array_Append(field, '\0');
    return end;
}

// Returns the position of key in the keys of table, or -1.
static int32_t M_FindKey(const STRING_TABLE *const table, const char *const key)
{
    for (int32_t i = 0; i < table->count; i++) {
        if (strcmp(table->keys[i], key) == 0) {
            return i;
        }
    }
    return -1;
}

// Stores the text of the entry on line of a copy, or skips it with a
// warning. Only the lowest copy fails.
static RESULT M_Store(
    M_LOAD *const load, const char *const source_name, const int32_t line,
    const bool bad_escape)
{
    STRING_TABLE *const table = load->table;
    const bool lowest = load->copies == 0;
    const char *const key = load->key.items;
    const char *const text = load->text.items;
    const int32_t index = M_FindKey(table, key);
    const char *problem = nullptr;
    if (bad_escape) {
        problem = "an escape other than \\n, \\t, \\r or \\\\";
    } else if (index < 0) {
        problem = "a key that the game does not have";
    } else if (load->given[index]) {
        problem = "a key that the copy gave before";
    } else if (!lowest && !Str_TakesSameArguments(table->lowest[index], text)) {
        problem = "other printf conversions than the program's text";
    }
    if (problem == nullptr) {
        char **const texts = lowest ? table->lowest : table->texts;
        M_FreeText(table, texts[index]);
        texts[index] = Str_DupWith(table->allocator, text);
        load->given[index] = true;
        return OK;
    }
    FAIL_IF(
        lowest, "%s in %s, line %d: %s, %s", STRING_TABLE_PATH, source_name,
        line, key, problem);
    LOG_WARNING(
        "%s in %s, line %d: %s skipped: %s", STRING_TABLE_PATH, source_name,
        line, key, problem);
    return OK;
}

static RESULT M_ReadCopy(
    void *const user, const char *const source_name, READER *const file)
{
    M_LOAD *const load = user;
    STRING_TABLE *const table = load->table;
    memset(load->given, 0, (size_t)table->count * sizeof(*load->given));
    StringTable_SkipBom(file);
    int32_t line = 0;
    while (Reader_Remaining(file) > 0) {
        line++;
        const STRING_TABLE_LINE kind =
            StringTable_ReadLine(file, &load->key, &load->text);
        if (kind == STRING_TABLE_LINE_BLANK) {
            continue;
        }
        const char *const key = load->key.items;
        if (kind == STRING_TABLE_LINE_NO_TAB) {
            FAIL_IF(
                load->copies == 0, "%s in %s, line %d: %s has no tab",
                STRING_TABLE_PATH, source_name, line, key);
            LOG_WARNING(
                "%s in %s, line %d: %s skipped: no tab", STRING_TABLE_PATH,
                source_name, line, key);
            continue;
        }
        const bool bad_escape = kind == STRING_TABLE_LINE_BAD_ESCAPE;
        MUST(M_Store(load, source_name, line, bad_escape));
    }
    MUST(Reader_Result(file), "%s in %s", STRING_TABLE_PATH, source_name);
    for (int32_t i = 0; load->copies == 0 && i < table->count; i++) {
        FAIL_IF(
            table->lowest[i] == nullptr, "%s in %s: no text for %s",
            STRING_TABLE_PATH, source_name, table->keys[i]);
    }
    load->copies++;
    return OK;
}

void StringTable_SkipBom(READER *const file)
{
    static const uint8_t bom[] = { 0xEF, 0xBB, 0xBF };
    const size_t bom_size = sizeof(bom);
    if (Reader_Remaining(file) >= bom_size
        && memcmp(Reader_Borrow(file, bom_size), bom, bom_size) != 0) {
        Reader_Seek(file, Reader_Tell(file) - bom_size);
    }
}

STRING_TABLE_LINE StringTable_ReadLine(
    READER *const file, STRING_TABLE_FIELD *const key,
    STRING_TABLE_FIELD *const text)
{
    bool bad_escape = false;
    const M_END end = M_ReadField(file, true, false, key, &bad_escape);
    const bool comment = key->items[0] == '#';
    if (comment || (key->items[0] == '\0' && end != M_END_TAB)) {
        if (end == M_END_TAB) {
            M_ReadField(file, false, false, text, &bad_escape);
        }
        return STRING_TABLE_LINE_BLANK;
    }
    if (end != M_END_TAB) {
        return STRING_TABLE_LINE_NO_TAB;
    }
    M_ReadField(file, false, true, text, &bad_escape);
    return bad_escape ? STRING_TABLE_LINE_BAD_ESCAPE : STRING_TABLE_LINE_ENTRY;
}

RESULT StringTable_Load(
    VFS *const files, const char *const *const keys, const int32_t count,
    const ALLOCATOR *const allocator, const char **const texts,
    STRING_TABLE **const storage)
{
    STRING_TABLE *const table = Allocator_AllocZ(allocator, sizeof(*table));
    table->allocator = allocator;
    table->keys = keys;
    table->count = count;
    const size_t texts_size = (size_t)count * sizeof(*table->texts);
    table->lowest = Allocator_AllocZ(allocator, texts_size);
    table->texts = Allocator_AllocZ(allocator, texts_size);

    const size_t given_size = (size_t)count * sizeof(bool);
    M_LOAD load = {
        .table = table,
        .given = Allocator_AllocZ(allocator, given_size),
    };
    Array_Create(&load.key, allocator);
    Array_Create(&load.text, allocator);
    RESULT result = Vfs_OpenEach(
        files, STRING_TABLE_PATH, VFS_IN_MEMORY, M_ReadCopy, &load);
    Array_Free(&load.key);
    Array_Free(&load.text);
    Allocator_Free(allocator, load.given, given_size);
    if (IS_OK(result) && load.copies == 0) {
        result = FAIL("%s: not found", STRING_TABLE_PATH);
    }
    if (!IS_OK(result)) {
        StringTable_Free(table);
        *storage = nullptr;
        return result;
    }
    for (int32_t i = 0; i < count; i++) {
        texts[i] =
            table->texts[i] != nullptr ? table->texts[i] : table->lowest[i];
    }
    *storage = table;
    return OK;
}

void StringTable_Set(
    STRING_TABLE *const storage, const STRING_TABLE_OVERRIDE *const entry,
    const char **const texts)
{
    const int32_t index = M_FindKey(storage, entry->key);
    const char *problem = nullptr;
    if (index < 0) {
        problem = "a key that the game does not have";
    } else if (!Str_TakesSameArguments(storage->lowest[index], entry->text)) {
        problem = "other printf conversions than the program's text";
    }
    if (problem != nullptr) {
        LOG_WARNING(
            "%s, line %d: %s skipped: %s", entry->source, entry->line,
            entry->key, problem);
        return;
    }
    M_FreeText(storage, storage->texts[index]);
    storage->texts[index] = Str_DupWith(storage->allocator, entry->text);
    texts[index] = storage->texts[index];
}

void StringTable_Free(STRING_TABLE *const storage)
{
    if (storage == nullptr) {
        return;
    }
    for (int32_t i = 0; i < storage->count; i++) {
        M_FreeText(storage, storage->lowest[i]);
        M_FreeText(storage, storage->texts[i]);
    }
    const size_t texts_size = (size_t)storage->count * sizeof(*storage->texts);
    Allocator_Free(storage->allocator, storage->lowest, texts_size);
    Allocator_Free(storage->allocator, storage->texts, texts_size);
    Allocator_Free(storage->allocator, storage, sizeof(*storage));
}
