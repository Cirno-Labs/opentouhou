#include "patches/catalog.h"

#include "patches/language.h"

#include "core/base/log.h"
#include "core/base/string.h"

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

// Sets the largest listing that the catalog accepts.
#define M_MAX_TEXT_SIZE ((size_t)1024 * 1024)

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

// Copies the contents of fetched into arena, and consumes its result. Fails
// when it did not arrive or is larger than M_MAX_TEXT_SIZE.
static RESULT M_Take(
    PATCH_FETCH *const fetched, ARENA *const arena, const char **const text,
    size_t *const size)
{
    const RESULT result = fetched->result;
    fetched->result = OK;
    if (IS_OK(result) && fetched->size > M_MAX_TEXT_SIZE) {
        PatchFetch_Free(fetched);
        return FAIL(
            "%s is larger than %zu bytes", fetched->url, M_MAX_TEXT_SIZE);
    }
    if (!IS_OK(result)) {
        PatchFetch_Free(fetched);
        return result;
    }
    char *const copy = Arena_Alloc(arena, fetched->size + 1);
    if (fetched->size > 0) {
        memcpy(copy, fetched->data, fetched->size);
    }
    copy[fetched->size] = '\0';
    *text = copy;
    *size = fetched->size;
    PatchFetch_Free(fetched);
    return OK;
}

// Holds one archive of the listing.
typedef struct {
    const char *name;
    // Holds the text after the link, or nullptr when it is blank.
    const char *stamp;
} M_ARCHIVE;

typedef ARRAY(M_ARCHIVE) M_ARCHIVES;

static int M_CompareNames(const void *const a, const void *const b)
{
    const M_ARCHIVE *const left = a;
    const M_ARCHIVE *const right = b;
    return strcmp(left->name, right->name);
}

// Returns the text of line, which ends at '\n' or at the end of the text,
// with each run of blanks made one space and none at either end. Returns
// nullptr for a blank line.
static const char *M_ReadStamp(const char *const line, ARENA *const arena)
{
    const size_t length = strcspn(line, "\r\n");
    char *const stamp = Arena_Alloc(arena, length + 1);
    size_t size = 0;
    for (size_t i = 0; i < length; i++) {
        if (line[i] != ' ' && line[i] != '\t') {
            stamp[size++] = line[i];
        } else if (size > 0 && stamp[size - 1] != ' ') {
            stamp[size++] = ' ';
        }
    }
    if (size > 0 && stamp[size - 1] == ' ') {
        size--;
    }
    stamp[size] = '\0';
    return size > 0 ? stamp : nullptr;
}

// Collects the archives that the HTML listing links to, from each
// href="<name>.zip", in byte order and without repeats. A link with a '/'
// or a percent escape is no archive of the listing. The stamp of an
// archive is the rest of its line after "</a>", where autoindex puts the
// date and the size.
static void M_ParseListing(
    const char *const text, ARENA *const arena, M_ARCHIVES *const archives)
{
    static const char href[] = "href=\"";
    static const char suffix[] = ".zip";
    static const char end[] = "</a>";
    Array_Create(archives, Arena_Allocator(arena));
    for (const char *c = strstr(text, href); c != nullptr;
         c = strstr(c, href)) {
        c += strlen(href);
        const size_t length = strcspn(c, "\"");
        const size_t stem = length - strlen(suffix);
        if (length <= strlen(suffix)
            || memcmp(c + stem, suffix, strlen(suffix)) != 0
            || memchr(c, '/', length) != nullptr
            || memchr(c, '%', length) != nullptr) {
            continue;
        }
        const char *const name = M_Format(arena, "%.*s", (int)stem, c);
        if (!PatchFormat_IsSafeName(name)) {
            continue;
        }
        const char *const close = strstr(c, end);
        const char *const newline = strchr(c, '\n');
        const bool on_line =
            close != nullptr && (newline == nullptr || close < newline);
        const M_ARCHIVE archive = {
            .name = name,
            .stamp =
                on_line ? M_ReadStamp(close + strlen(end), arena) : nullptr,
        };
        Array_Append(archives, archive);
    }
    qsort(
        archives->items, (size_t)archives->count, sizeof(M_ARCHIVE),
        M_CompareNames);
    int32_t kept = 0;
    for (int32_t i = 0; i < archives->count; i++) {
        const char *const name = archives->items[i].name;
        if (kept == 0 || strcmp(archives->items[kept - 1].name, name) != 0) {
            archives->items[kept++] = archives->items[i];
        }
    }
    archives->count = kept;
}

// Fetches the patch.ini of the patch name at ini, the copy that the server
// keeps beside the archive at url, and reads it into remote and listed.
static RESULT M_ReadPatch(
    const char *const url, const char *const ini, const PATCH_FETCH_FN fetch,
    ARENA *const arena, const char *const name, PATCH_REMOTE *const remote,
    PATCH_LISTED *const listed)
{
    PATCH_FETCH fetched = { .url = ini };
    fetch(&fetched, 1, nullptr);
    RESULT result = fetched.result;
    fetched.result = OK;
    const PATCH_MANIFEST *manifest = nullptr;
    if (IS_OK(result)) {
        result = PatchFormat_ParseManifest(
            (const char *)fetched.data, fetched.size, name, arena, &manifest);
    }
    PatchFetch_Free(&fetched);
    MUST(result);
    *remote = (PATCH_REMOTE) {
        .name = name,
        .manifest = manifest,
        .url = url,
    };
    *listed = (PATCH_LISTED) {
        .name = name,
        .title = manifest->title,
        .language = manifest->language,
        .games = manifest->games,
    };
    return OK;
}

RESULT PatchCatalog_Load(
    const char *const url, const char *const game, const PATCH_FETCH_FN fetch,
    ARENA *const arena, const PATCH_CATALOG **const out)
{
    *out = nullptr;
    const char *const slash = Str_EndsWith(url, "/") ? "" : "/";
    const char *const folder =
        M_Format(arena, "%s%snewest/%s/", url, slash, game);
    PATCH_FETCH listing = { .url = folder };
    fetch(&listing, 1, nullptr);
    const char *text = nullptr;
    size_t size = 0;
    MUST(M_Take(&listing, arena, &text, &size));
    M_ARCHIVES archives;
    M_ParseListing(text, arena, &archives);

    const size_t total = (size_t)archives.count + 1;
    PATCH_LISTED *const listed = Arena_AllocArrZ(arena, total, sizeof(*listed));
    PATCH_REMOTE *const remotes =
        Arena_AllocArrZ(arena, total, sizeof(*remotes));
    int32_t count = 0;
    for (int32_t i = 0; i < archives.count; i++) {
        const char *const name = archives.items[i].name;
        const char *const zip = M_Format(arena, "%s%s.zip", folder, name);
        const char *const ini = M_Format(arena, "%s%s.ini", folder, name);
        const RESULT read = M_ReadPatch(
            zip, ini, fetch, arena, name, &remotes[count], &listed[count]);
        if (Result_Log(
                Result_Prefix(read, "patch.ini of %s", name),
                LOG_LEVEL_WARNING)) {
            remotes[count].stamp = archives.items[i].stamp;
            count++;
        }
    }
    PATCH_CATALOG *const catalog = Arena_AllocZ(arena, sizeof(*catalog));
    *catalog = (PATCH_CATALOG) {
        .url = folder,
        .listed = listed,
        .listed_count = count,
        .remotes = remotes,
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
    const PATCH_REMOTE *const patch =
        &catalog->remotes[listed - catalog->listed];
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
