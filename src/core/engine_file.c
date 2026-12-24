#include "core/engine_file.h"

#include "core/base/arena.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/io/reader.h"
#include "core/json.h"
#include "core/vfs.h"

#include <stdio.h>

#define M_ARENA_CAPACITY (64 * 1024 * 1024)
#define M_KEY_SIZE 16

// Returns whether value is absent or null, which keeps the original's text.
static bool M_IsEmpty(const JSON_VALUE *const value)
{
    return value == nullptr || value->type == JSON_NULL;
}

// Returns whether value is absent, null or of type, and logs a warning
// naming name and key when it is not.
static bool M_Expect(
    const JSON_VALUE *const value, const JSON_TYPE type, const char *const name,
    const char *const key)
{
    if (M_IsEmpty(value) || value->type == type) {
        return true;
    }
    LOG_WARNING(
        "Ignored %s of %s%s%s: the value has the wrong type", ENGINE_FILE_PATH,
        name, key != nullptr ? "." : "", key != nullptr ? key : "");
    return false;
}

// Returns a copy of the string value, or nullptr for a missing value, null
// or, with a warning, a value of another type.
static const char *M_Dup(
    const JSON_VALUE *const value, const char *const name,
    const char *const key)
{
    if (M_IsEmpty(value) || !M_Expect(value, JSON_STRING, name, key)) {
        return nullptr;
    }
    return Str_Dup(Json_GetString(value, ""));
}

static const char **M_EntriesOf(
    const ENGINE_FILE_TEXT *const text, void *const config)
{
    return (const char **)((char *)config + text->offset);
}

static int32_t M_CountEntries(const ENGINE_FILE_TEXT *const text)
{
    const int32_t count = text->count != 0 ? text->count : 1;
    return text->lines != 0 ? count * text->lines : count;
}

static void M_LoadText(
    const ENGINE_FILE_TEXT *const text, const JSON_VALUE *const root,
    void *const config)
{
    const char **const entries = M_EntriesOf(text, config);
    const JSON_VALUE *const member = Json_Get(root, text->name);
    if (text->count == 0) {
        entries[0] = M_Dup(member, text->name, nullptr);
        return;
    }
    if (M_IsEmpty(member)
        || !M_Expect(member, JSON_OBJECT, text->name, nullptr)) {
        return;
    }
    for (int32_t n = 0; n < text->count; n++) {
        char key[M_KEY_SIZE] = {};
        snprintf(key, sizeof(key), "%d", n);
        const JSON_VALUE *const value = Json_Get(member, key);
        if (text->lines == 0) {
            entries[n] = M_Dup(value, text->name, key);
            continue;
        }
        if (!M_Expect(value, JSON_ARRAY, text->name, key)) {
            continue;
        }
        for (int32_t line = 0; line < text->lines; line++) {
            const JSON_VALUE *const item = Json_At(value, line);
            entries[n * text->lines + line] = M_Dup(item, text->name, key);
        }
    }
}

// Returns the tree of ENGINE_FILE_PATH in files, from allocator, or
// nullptr, with a warning unless files lacks the file.
static const JSON_VALUE *M_Read(VFS *const files, const ALLOCATOR *allocator)
{
    if (!Vfs_Exists(files, ENGINE_FILE_PATH)) {
        return nullptr;
    }
    READER reader;
    const RESULT opened =
        Vfs_Open(files, ENGINE_FILE_PATH, VFS_IN_MEMORY, &reader);
    if (!Result_Log(opened, LOG_LEVEL_WARNING)) {
        return nullptr;
    }
    const size_t size = Reader_Remaining(&reader);
    char *const text = Reader_ReadAlloc(&reader, size, &g_HeapAllocator);
    JSON_VALUE *root = nullptr;
    if (Result_Log(Reader_Result(&reader), LOG_LEVEL_WARNING)) {
        const RESULT parsed = Json_Parse(text, size, allocator, &root);
        Result_Log(
            Result_Prefix(parsed, "%s", ENGINE_FILE_PATH), LOG_LEVEL_WARNING);
    }
    Mem_Free(text);
    Reader_Close(&reader);
    if (root != nullptr && root->type != JSON_OBJECT) {
        LOG_WARNING("Ignored %s: it is not an object", ENGINE_FILE_PATH);
        return nullptr;
    }
    return root;
}

void EngineFile_Load(
    const ENGINE_FILE_SCHEMA *const schema, VFS *const files,
    void *const config)
{
    EngineFile_Free(schema, config);
    ARENA arena;
    Arena_Create(&arena, "engine config", M_ARENA_CAPACITY);
    const JSON_VALUE *const root = M_Read(files, Arena_Allocator(&arena));
    Config_LoadJson(schema->options, root, config);
    for (int32_t i = 0; root != nullptr && i < schema->text_count; i++) {
        M_LoadText(&schema->texts[i], root, config);
    }
    Arena_Free(&arena);
}

void EngineFile_Free(const ENGINE_FILE_SCHEMA *const schema, void *const config)
{
    Config_SetDefaults(schema->options, config);
    for (int32_t i = 0; i < schema->text_count; i++) {
        const ENGINE_FILE_TEXT *const text = &schema->texts[i];
        const char **const entries = M_EntriesOf(text, config);
        const int32_t count = M_CountEntries(text);
        for (int32_t n = 0; n < count; n++) {
            Mem_Free((char *)entries[n]);
            entries[n] = nullptr;
        }
    }
}
