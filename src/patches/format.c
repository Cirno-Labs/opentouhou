#include "patches/format.h"

#include "core/base/string.h"
#include "core/ini/edit.h"
#include "core/ini/parse.h"
#include "core/io/reader.h"

#include <stdlib.h>
#include <string.h>

static bool M_IsSafePart(const char *const part, const size_t length)
{
    if (length == 0 || (length == 1 && part[0] == '.')
        || (length == 2 && part[0] == '.' && part[1] == '.')) {
        return false;
    }
    for (size_t i = 0; i < length; i++) {
        if ((unsigned char)part[i] < 0x20
            || strchr("/\\:*?\"<>|", part[i]) != nullptr) {
            return false;
        }
    }
    return true;
}

static char *M_Copy(ARENA *const arena, const char *const text, size_t length)
{
    char *const copy = Arena_Alloc(arena, length + 1);
    memcpy(copy, text, length);
    copy[length] = '\0';
    return copy;
}

// Splits text at spaces and tabs into names.
static void M_Split(
    ARENA *const arena, const char *const text, PATCH_NAMES *const names)
{
    Array_Create(names, Arena_Allocator(arena));
    for (const char *c = text != nullptr ? text : ""; *c != '\0';) {
        const size_t space = strspn(c, " \t");
        c += space;
        const size_t length = strcspn(c, " \t");
        if (length > 0) {
            Array_Append(names, M_Copy(arena, c, length));
        }
        c += length;
    }
}

static int M_CompareListed(const void *const a, const void *const b)
{
    return strcmp(
        ((const PATCH_LISTED *)a)->name, ((const PATCH_LISTED *)b)->name);
}

static RESULT M_Load(
    const char *const path, ARENA *const arena, char **const text,
    size_t *const size)
{
    READER reader;
    MUST(Reader_OpenFile(&reader, path));
    *size = Reader_Size(&reader);
    *text = Reader_ReadAlloc(&reader, *size, Arena_Allocator(arena));
    Reader_Close(&reader);
    return Reader_Result(&reader);
}

bool PatchFormat_IsSafeName(const char *const name)
{
    return name != nullptr && M_IsSafePart(name, strlen(name));
}

bool PatchFormat_IsSafePath(const char *const path)
{
    const char *part = path;
    while (true) {
        const size_t length = strcspn(part, "/");
        if (!M_IsSafePart(part, length)) {
            return false;
        }
        if (part[length] == '\0') {
            return true;
        }
        part += length + 1;
    }
}

bool PatchFormat_HasName(const PATCH_NAMES *const names, const char *const name)
{
    for (int32_t i = 0; i < names->count; i++) {
        if (strcmp(names->items[i], name) == 0) {
            return true;
        }
    }
    return false;
}

RESULT PatchFormat_ParseIndex(
    const char *const text, const size_t size, ARENA *const arena,
    PATCH_LISTED **const out, int32_t *const count)
{
    *out = nullptr;
    *count = 0;
    INI *ini;
    MUST(Ini_Parse(text, size, Arena_Allocator(arena), &ini), "patches.ini");
    int32_t total = 0;
    while (Ini_GetSection(ini, (size_t)total) != nullptr) {
        total++;
    }
    PATCH_LISTED *const listed =
        Arena_AllocArr(arena, (size_t)total + 1, sizeof(*listed));
    for (int32_t i = 0; i < total; i++) {
        const char *const name = Ini_GetSection(ini, (size_t)i);
        FAIL_IF(
            !PatchFormat_IsSafeName(name),
            "patches.ini: [%s] is not a valid patch name", name);
        const char *const title = Ini_Get(ini, name, "title");
        listed[i] = (PATCH_LISTED) {
            .name = name,
            .title = title != nullptr && title[0] != '\0' ? title : name,
            .language = Ini_Get(ini, name, "language"),
        };
        M_Split(arena, Ini_Get(ini, name, "games"), &listed[i].games);
    }
    qsort(listed, (size_t)total, sizeof(*listed), M_CompareListed);
    *out = listed;
    *count = total;
    return OK;
}

RESULT PatchFormat_ParseManifest(
    const char *const text, const size_t size, const char *const name,
    ARENA *const arena, const PATCH_MANIFEST **const out)
{
    *out = nullptr;
    INI *ini;
    MUST(Ini_Parse(text, size, Arena_Allocator(arena), &ini), "patch.ini");
    PATCH_MANIFEST *const manifest = Arena_AllocZ(arena, sizeof(*manifest));
    const char *const title = Ini_Get(ini, "", "title");
    const char *const version = Ini_Get(ini, "", "version");
    const char *const language = Ini_Get(ini, "", "language");
    manifest->title = title != nullptr && title[0] != '\0'
        ? title
        : Str_DupWith(Arena_Allocator(arena), name);
    manifest->version = version != nullptr ? version : "";
    manifest->language =
        language != nullptr && language[0] != '\0' ? language : nullptr;
    manifest->credits = Ini_Get(ini, "", "credits");
    M_Split(arena, Ini_Get(ini, "", "needs"), &manifest->needs);
    M_Split(arena, Ini_Get(ini, "", "games"), &manifest->games);
    M_Split(arena, Ini_Get(ini, "", "fonts"), &manifest->fonts);
    for (int32_t i = 0; i < manifest->needs.count; i++) {
        FAIL_IF(
            !PatchFormat_IsSafeName(manifest->needs.items[i]),
            "patch.ini of %s: %s is not a valid patch name", name,
            manifest->needs.items[i]);
    }
    for (int32_t i = 0; i < manifest->fonts.count; i++) {
        FAIL_IF(
            !PatchFormat_IsSafePath(manifest->fonts.items[i]),
            "patch.ini of %s: %s is not a valid path", name,
            manifest->fonts.items[i]);
    }
    FAIL_IF(
        manifest->credits != nullptr
            && !PatchFormat_IsSafePath(manifest->credits),
        "patch.ini of %s: %s is not a valid path", name, manifest->credits);
    *out = manifest;
    return OK;
}

// Parses one line of files.txt, without its line break, into file.
static RESULT M_ParseFile(
    ARENA *const arena, const char *const line, const size_t length,
    PATCH_FILE_INFO *const file)
{
    const char *const end = line + length;
    const char *c = line;
    const size_t hex = strspn(c, "0123456789abcdefABCDEF");
    FAIL_IF(
        hex != SHA256_HEX_SIZE - 1 || (c[hex] != ' ' && c[hex] != '\t'),
        "no SHA-256 hash");
    for (size_t i = 0; i < hex; i++) {
        file->sha256[i] = (char)(c[i] | 0x20);
    }
    file->sha256[hex] = '\0';
    c += hex;
    c += strspn(c, " \t");
    const size_t digits = strspn(c, "0123456789");
    FAIL_IF(
        digits == 0 || digits > 19 || (c[digits] != ' ' && c[digits] != '\t'),
        "no size");
    file->size = strtoull(c, nullptr, 10);
    c += digits;
    c += strspn(c, " \t");
    size_t path_length = (size_t)(end - c);
    while (path_length > 0
           && (c[path_length - 1] == ' ' || c[path_length - 1] == '\t'
               || c[path_length - 1] == '\r')) {
        path_length--;
    }
    file->path = M_Copy(arena, c, path_length);
    FAIL_IF(
        !PatchFormat_IsSafePath(file->path), "%s is not a valid path",
        file->path);
    return OK;
}

RESULT PatchFormat_ParseFiles(
    const char *const text, const size_t size, ARENA *const arena,
    PATCH_FILE_INFO_LIST *const out)
{
    Array_Create(out, Arena_Allocator(arena));
    const char *line = text;
    const char *const end = text + size;
    for (int32_t number = 1; line < end; number++) {
        const char *const newline = memchr(line, '\n', (size_t)(end - line));
        const size_t length =
            (size_t)((newline != nullptr ? newline : end) - line);
        const size_t blank = strspn(line, " \t\r");
        if (blank < length && line[blank] != '#') {
            PATCH_FILE_INFO file;
            MUST(
                M_ParseFile(arena, line, length, &file), "files.txt line %d",
                number);
            for (int32_t i = 0; i < out->count; i++) {
                FAIL_IF(
                    strcmp(out->items[i].path, file.path) == 0,
                    "files.txt line %d: %s comes twice", number, file.path);
            }
            Array_Append(out, file);
        }
        line += length + 1;
    }
    return OK;
}

RESULT PatchFormat_LoadManifest(
    const char *const path, const char *const name, ARENA *const arena,
    const PATCH_MANIFEST **const out)
{
    *out = nullptr;
    char *text;
    size_t size;
    MUST(M_Load(path, arena, &text, &size));
    return PatchFormat_ParseManifest(text, size, name, arena, out);
}

RESULT PatchFormat_LoadFiles(
    const char *const path, ARENA *const arena, PATCH_FILE_INFO_LIST *const out)
{
    Array_Create(out, Arena_Allocator(arena));
    char *text;
    size_t size;
    MUST(M_Load(path, arena, &text, &size));
    return PatchFormat_ParseFiles(text, size, arena, out);
}
