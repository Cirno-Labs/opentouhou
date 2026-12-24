#include "core/text/text_overlay.h"

#include "core/base/array.h"
#include "core/base/hash_map.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/io/reader.h"
#include "core/vfs/mount.h"

#include <stdint.h>
#include <string.h>

typedef HASH_MAP(const char *, char *) M_TEXTS;

// Holds one field of a line, ended with a '\0'.
typedef ARRAY(char) M_FIELD;

// Says how a field of a line ended.
typedef enum {
    M_END_TAB,
    M_END_LINE,
    M_END_FILE,
} M_END;

// Says what M_ReadLine read.
typedef enum {
    M_LINE_ENTRY, // a key and its text
    M_LINE_BLANK, // a comment or a blank line
    M_LINE_NO_TAB, // a key with no tab after it
    M_LINE_BAD_ESCAPE, // an entry with an escape the format lacks
} M_LINE;

struct TEXT_OVERLAY {
    const ALLOCATOR *allocator;
    M_TEXTS texts;
};

// Tells whether key is unsigned numbers joined by single dots.
static bool M_IsUnitKey(const char *const key)
{
    bool after_digit = false;
    for (const char *c = key; *c != '\0'; c++) {
        if (*c >= '0' && *c <= '9') {
            after_digit = true;
        } else if (*c == '.' && after_digit) {
            after_digit = false;
        } else {
            return false;
        }
    }
    return after_digit;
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
    M_FIELD *const field, bool *const bad_escape)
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

// Reads the next line of file into key and, for an entry, text with its
// escapes replaced.
static M_LINE M_ReadLine(
    READER *const file, M_FIELD *const key, M_FIELD *const text)
{
    bool bad_escape = false;
    const M_END end = M_ReadField(file, true, false, key, &bad_escape);
    const bool comment = key->items[0] == '#';
    if (comment || (key->items[0] == '\0' && end != M_END_TAB)) {
        if (end == M_END_TAB) {
            M_ReadField(file, false, false, text, &bad_escape);
        }
        return M_LINE_BLANK;
    }
    if (end != M_END_TAB) {
        return M_LINE_NO_TAB;
    }
    M_ReadField(file, false, true, text, &bad_escape);
    return bad_escape ? M_LINE_BAD_ESCAPE : M_LINE_ENTRY;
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

static void M_Read(
    TEXT_OVERLAY *const overlay, const char *const name, READER *const file)
{
    M_FIELD key;
    M_FIELD text;
    Array_Create(&key, overlay->allocator);
    Array_Create(&text, overlay->allocator);
    M_SkipBom(file);
    int32_t line = 0;
    while (Reader_Remaining(file) > 0) {
        line++;
        const M_LINE kind = M_ReadLine(file, &key, &text);
        const char *problem = nullptr;
        if (kind == M_LINE_BLANK) {
            continue;
        }
        if (kind == M_LINE_NO_TAB) {
            problem = "no tab";
        } else if (kind == M_LINE_BAD_ESCAPE) {
            problem = "an escape other than \\n, \\t, \\r or \\\\";
        } else if (!M_IsUnitKey(key.items)) {
            problem = "a key that is no dotted number";
        } else if (HashMap_Contains(&overlay->texts, key.items)) {
            problem = "a key that the copy gave before";
        }
        if (problem != nullptr) {
            LOG_WARNING(
                "%s, line %d: %s skipped: %s", name, line, key.items, problem);
            continue;
        }
        char *const copy = Str_DupWith(overlay->allocator, text.items);
        HashMap_Put(&overlay->texts, key.items, copy);
    }
    Array_Free(&key);
    Array_Free(&text);
}

RESULT TextOverlay_Load(
    VFS *const files, const char *const path, const ALLOCATOR *const allocator,
    TEXT_OVERLAY **const out)
{
    *out = nullptr;
    char *const name = Str_Format("%s%s", path, TEXT_OVERLAY_SUFFIX);
    if (!Vfs_Exists(files, name)) {
        Mem_Free(name);
        return OK;
    }
    READER file;
    const RESULT opened = Vfs_Open(files, name, VFS_IN_MEMORY, &file);
    if (!IS_OK(opened)) {
        Mem_Free(name);
        return opened;
    }
    TEXT_OVERLAY *const overlay = Allocator_AllocZ(allocator, sizeof(*overlay));
    overlay->allocator = allocator;
    HashMap_Create(&overlay->texts, allocator);
    M_Read(overlay, name, &file);
    const RESULT result = Reader_Result(&file);
    Reader_Close(&file);
    Mem_Free(name);
    if (!IS_OK(result)) {
        TextOverlay_Free(overlay);
        return result;
    }
    *out = overlay;
    return OK;
}

void TextOverlay_Free(TEXT_OVERLAY *const overlay)
{
    if (overlay == nullptr) {
        return;
    }
    for (int32_t i = 0; HashMap_Next(&overlay->texts, &i); i++) {
        char *const text = overlay->texts.values[i];
        Allocator_Free(overlay->allocator, text, strlen(text) + 1);
    }
    HashMap_Free(&overlay->texts);
    Allocator_Free(overlay->allocator, overlay, sizeof(*overlay));
}

const char *TextOverlay_Find(
    const TEXT_OVERLAY *const overlay, const char *const key)
{
    if (overlay == nullptr) {
        return nullptr;
    }
    char *const *const text = HashMap_Get(&overlay->texts, key);
    return text != nullptr ? *text : nullptr;
}
