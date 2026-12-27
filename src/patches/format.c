#include "patches/format.h"

#include "core/archive.h"
#include "core/archive/formats/zip.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/ini/edit.h"
#include "core/ini/parse.h"
#include "core/io/file.h"
#include "core/io/path.h"
#include "core/io/reader.h"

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

RESULT PatchFormat_ReadArchive(
    READER *const reader, const char *const name, ARENA *const arena,
    const PATCH_MANIFEST **const out)
{
    *out = nullptr;
    ARCHIVE *archive;
    MUST(Archive_Open(&g_ZipFormat, reader, &g_HeapAllocator, &archive));
    const ARCHIVE_ENTRY *const entry = Archive_Find(archive, "patch.ini");
    RESULT result = entry == nullptr ? FAIL("there is no patch.ini") : OK;
    uint8_t *data = nullptr;
    if (IS_OK(result)) {
        result = Archive_Read(archive, entry, &data);
    }
    if (IS_OK(result)) {
        const size_t size = ArchiveEntry_GetSize(entry);
        char *const text = M_Copy(arena, (const char *)data, size);
        Allocator_Free(&g_HeapAllocator, data, size);
        result = PatchFormat_ParseManifest(text, size, name, arena, out);
    }
    Archive_Close(archive);
    return result;
}

RESULT PatchFormat_LoadPatch(
    const char *const game_dir, const char *const name, ARENA *const arena,
    const PATCH_MANIFEST **const out)
{
    *out = nullptr;
    const ALLOCATOR *const allocator = Arena_Allocator(arena);
    char *const file = Str_Format("%s.zip", name);
    const char *const zip = Path_Join(allocator, game_dir, file);
    Mem_Free(file);
    if (File_Exists(zip)) {
        READER reader;
        MUST(Reader_OpenFile(&reader, zip));
        return PatchFormat_ReadArchive(&reader, name, arena, out);
    }
    const char *const folder = Path_Join(allocator, game_dir, name);
    const char *const path = Path_Join(allocator, folder, "patch.ini");
    return PatchFormat_LoadManifest(path, name, arena, out);
}
