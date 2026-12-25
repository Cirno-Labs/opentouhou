#include "patches/catalog.h"

#include "patches/language.h"

#include "core/base/string.h"

#include <stdarg.h>
#include <string.h>

// Sets the largest patches.ini and patch.ini that the catalog accepts.
#define M_MAX_INI_SIZE ((size_t)1024 * 1024)

PRINTF_FORMAT(2, 3)
static char *M_Format(ARENA *const arena, const char *const fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    char *const heap = Str_FormatV(fmt, args);
    va_end(args);
    char *const copy = Str_DupWith(Arena_Allocator(arena), heap);
    Mem_Free(heap);
    return copy;
}

// Fetches url and copies it into arena. Fails when it does not arrive or
// is larger than M_MAX_INI_SIZE.
static RESULT M_Fetch(
    const PATCH_FETCH_FN fetch, ARENA *const arena, const char *const url,
    const uint8_t **const text, size_t *const size)
{
    PATCH_FETCH fetched = { .url = url };
    fetch(&fetched, 1, nullptr);
    const RESULT result = fetched.result;
    fetched.result = OK;
    if (IS_OK(result) && fetched.size > M_MAX_INI_SIZE) {
        PatchFetch_Free(&fetched);
        return FAIL("%s is larger than %zu bytes", url, M_MAX_INI_SIZE);
    }
    if (!IS_OK(result)) {
        PatchFetch_Free(&fetched);
        return result;
    }
    uint8_t *const copy = Arena_Alloc(arena, fetched.size + 1);
    if (fetched.size > 0) {
        memcpy(copy, fetched.data, fetched.size);
    }
    copy[fetched.size] = '\0';
    *text = copy;
    *size = fetched.size;
    PatchFetch_Free(&fetched);
    return OK;
}

RESULT PatchCatalog_Load(
    const char *const url, const PATCH_FETCH_FN fetch, ARENA *const arena,
    const PATCH_CATALOG **const out)
{
    *out = nullptr;
    const char *const folder = Str_EndsWith(url, "/")
        ? Str_DupWith(Arena_Allocator(arena), url)
        : M_Format(arena, "%s/", url);
    const char *const index_url = M_Format(arena, "%spatches.ini", folder);
    const uint8_t *text;
    size_t size;
    MUST(M_Fetch(fetch, arena, index_url, &text, &size));
    PATCH_LISTED *listed;
    int32_t count;
    MUST(
        PatchFormat_ParseIndex(
            (const char *)text, size, arena, &listed, &count),
        "%s", index_url);
    PATCH_CATALOG *const catalog = Arena_AllocZ(arena, sizeof(*catalog));
    *catalog = (PATCH_CATALOG) {
        .url = folder,
        .listed = listed,
        .listed_count = count,
        .fetch = fetch,
        .arena = arena,
    };
    *out = catalog;
    return OK;
}

const PATCH_LISTED *PatchCatalog_Find(
    const PATCH_CATALOG *const catalog, const char *const name)
{
    for (int32_t i = 0; i < catalog->listed_count; i++) {
        if (strcmp(catalog->listed[i].name, name) == 0) {
            return &catalog->listed[i];
        }
    }
    return nullptr;
}

const PATCH_LISTED *PatchCatalog_FindLanguage(
    const PATCH_CATALOG *const catalog, const char *const tag)
{
    for (int32_t i = 0; i < catalog->listed_count; i++) {
        const PATCH_LISTED *const listed = &catalog->listed[i];
        if (listed->language != nullptr
            && Patch_LanguageIs(listed->language, tag)) {
            return listed;
        }
    }
    return nullptr;
}

// Fetches the patch.ini of the patch that listed describes.
static RESULT M_GetPatch(
    const PATCH_CATALOG *const catalog, const PATCH_LISTED *const listed,
    const PATCH_REMOTE **const out)
{
    *out = nullptr;
    ARENA *const arena = catalog->arena;
    PATCH_REMOTE *const patch = Arena_AllocZ(arena, sizeof(*patch));
    patch->name = listed->name;
    patch->title = listed->title;
    patch->url = M_Format(arena, "%s%s/", catalog->url, listed->name);
    MUST(
        M_Fetch(
            catalog->fetch, arena, M_Format(arena, "%spatch.ini", patch->url),
            &patch->text, &patch->size),
        "patch.ini of %s", listed->name);
    MUST(
        PatchFormat_ParseManifest(
            (const char *)patch->text, patch->size, listed->name, arena,
            &patch->manifest),
        "patch.ini of %s", listed->name);
    *out = patch;
    return OK;
}

static bool M_Contains(
    const PATCH_REMOTE_LIST *const list, const char *const name)
{
    for (int32_t i = 0; i < list->count; i++) {
        if (strcmp(list->items[i]->name, name) == 0) {
            return true;
        }
    }
    return false;
}

static RESULT M_Add(
    const PATCH_CATALOG *const catalog, const char *const name,
    PATCH_REMOTE_LIST *const stack, PATCH_REMOTE_LIST *const list)
{
    if (M_Contains(list, name) || M_Contains(stack, name)) {
        return OK;
    }
    const PATCH_LISTED *const listed = PatchCatalog_Find(catalog, name);
    FAIL_IF(listed == nullptr, "the patch server has no patch %s", name);
    const PATCH_REMOTE *patch;
    MUST(M_GetPatch(catalog, listed, &patch));
    Array_Append(stack, patch);
    const PATCH_NAMES *const needs = &patch->manifest->needs;
    for (int32_t i = 0; i < needs->count; i++) {
        MUST(
            M_Add(catalog, needs->items[i], stack, list), "%s needs %s",
            patch->name, needs->items[i]);
    }
    stack->count--;
    Array_Append(list, patch);
    return OK;
}

RESULT PatchCatalog_AddPatch(
    const PATCH_CATALOG *const catalog, const char *const name,
    PATCH_REMOTE_LIST *const list)
{
    const int32_t old_count = list->count;
    PATCH_REMOTE_LIST stack;
    Array_Create(&stack, Arena_Allocator(catalog->arena));
    const RESULT result = M_Add(catalog, name, &stack, list);
    if (!IS_OK(result)) {
        list->count = old_count;
    }
    return result;
}
