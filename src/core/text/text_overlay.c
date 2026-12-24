#include "core/text/text_overlay.h"

#include "core/base/hash_map.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/io/reader.h"
#include "core/text/string_table.h"
#include "core/vfs/mount.h"

#include <string.h>

typedef HASH_MAP(const char *, char *) M_TEXTS;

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

static void M_Read(
    TEXT_OVERLAY *const overlay, const char *const name, READER *const file)
{
    STRING_TABLE_FIELD key;
    STRING_TABLE_FIELD text;
    Array_Create(&key, overlay->allocator);
    Array_Create(&text, overlay->allocator);
    StringTable_SkipBom(file);
    int32_t line = 0;
    while (Reader_Remaining(file) > 0) {
        line++;
        const STRING_TABLE_LINE kind = StringTable_ReadLine(file, &key, &text);
        const char *problem = nullptr;
        if (kind == STRING_TABLE_LINE_BLANK) {
            continue;
        }
        if (kind == STRING_TABLE_LINE_NO_TAB) {
            problem = "no tab";
        } else if (kind == STRING_TABLE_LINE_BAD_ESCAPE) {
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
