#pragma once

// Builds patch servers of file:// URLs for the tests of patches and
// othpatch, in the test directories of test_dir.h, and fetches them
// without a server. A server folder holds newest/ as the patch server
// does: newest/<game>/<patch>.zip for each game that the patch has a
// folder for, <patch>.ini beside it, and index.html, the listing of
// newest/<game>/. The files of each patch lie in source/<patch>/, which is not
// served.

// Names the game whose folder gets the archive of a patch without a game
// folder.
#define SERVER_DEFAULT_GAME "th06"

#include "patches/fetch.h"
#include "tests/patches/patch_builder.h"
#include "tests/zip_builder.h"

#include "core/archive.h"
#include "core/archive/formats/zip.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/io/file.h"
#include "core/io/reader.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Holds the files of a patch, as Server_Pack puts them in its archive.
typedef struct {
    ZIP_BUILDER_ENTRY items[64];
    int count;
} SERVER_ENTRIES;

// Returns the URL of the server folder root, ending with '/'. Mem_Free
// releases it.
[[maybe_unused]] static char *Server_Url(const char *const root)
{
    char *const root_url = TestDir_FileUrl(root);
    char *const url = Str_Format("%s/", root_url);
    Mem_Free(root_url);
    return url;
}

// Adds the files below <folder>/<path> to entries, named "<path>/<file>".
[[maybe_unused]] static void Server_Collect(
    const char *const folder, const char *const path,
    SERVER_ENTRIES *const entries)
{
    char *const full = Str_Format("%s/%s", folder, path);
    FILE_TYPE type;
    CHECK(Result_Log(File_GetType(full, &type), LOG_LEVEL_ERROR));
    if (type != FILE_TYPE_DIR) {
        READER reader;
        CHECK(Result_Log(Reader_OpenFile(&reader, full), LOG_LEVEL_ERROR));
        const size_t size = Reader_Size(&reader);
        uint8_t *const data = Mem_Alloc(size + 1);
        Reader_ReadBytes(&reader, data, size);
        Reader_Close(&reader);
        CHECK(entries->count < 64);
        entries->items[entries->count++] = (ZIP_BUILDER_ENTRY) {
            .name = Str_Dup(path),
            .data = data,
            .size = size,
            .deflate = true,
        };
        Mem_Free(full);
        return;
    }
    FILE_LIST names;
    CHECK(Result_Log(
        File_ListDir(full, &g_HeapAllocator, &names), LOG_LEVEL_ERROR));
    for (int32_t i = 0; i < names.count; i++) {
        char *const child = Str_Format("%s/%s", path, names.items[i]);
        Server_Collect(folder, child, entries);
        Mem_Free(child);
    }
    File_FreeList(&names);
    Mem_Free(full);
}

// Returns whether name is the name of a game folder, "th" and digits.
[[maybe_unused]] static bool Server_IsGame(const char *const name)
{
    return strncmp(name, "th", 2) == 0 && name[2] != '\0'
        && strspn(name + 2, "0123456789") == strlen(name + 2);
}

// Writes index.html in the folder dir, which links to every archive in it
// as nginx's autoindex does, with the size of each. Every date is the
// same, so a repacked archive gets a new stamp only when its size changes.
[[maybe_unused]] static void Server_WriteIndex(const char *const dir)
{
    FILE_LIST names;
    CHECK(Result_Log(
        File_ListDir(dir, &g_HeapAllocator, &names), LOG_LEVEL_ERROR));
    char *index = Str_Dup("<html><body><pre><a href=\"../\">../</a>\n");
    for (int32_t i = 0; i < names.count; i++) {
        const char *const name = names.items[i];
        if (!Str_EndsWith(name, ".zip")) {
            continue;
        }
        char *const path = Str_Format("%s/%s", dir, name);
        READER reader;
        CHECK(Result_Log(Reader_OpenFile(&reader, path), LOG_LEVEL_ERROR));
        const size_t size = Reader_Size(&reader);
        Reader_Close(&reader);
        Mem_Free(path);
        char *const line = Str_Format(
            "%s<a href=\"%s\">%s</a>    27-Dec-2026 10:00    %zu\n", index,
            name, name, size);
        Mem_Free(index);
        index = line;
    }
    File_FreeList(&names);
    PatchBuilder_Write(dir, "index.html", index);
    Mem_Free(index);
}

// Writes <root>/newest/<game>/<patch>.zip from the files of the patch at
// the top of its folder and in its folder game, its patch.ini beside it as
// <patch>.ini, and the index of the game.
[[maybe_unused]] static void Server_PackGame(
    const char *const root, const char *const patch, const char *const game)
{
    char *const source = Str_Format("%s/source/%s", root, patch);
    FILE_LIST names;
    CHECK(Result_Log(
        File_ListDir(source, &g_HeapAllocator, &names), LOG_LEVEL_ERROR));
    SERVER_ENTRIES entries = {};
    for (int32_t i = 0; i < names.count; i++) {
        const char *const name = names.items[i];
        if (!Server_IsGame(name) || strcmp(name, game) == 0) {
            Server_Collect(source, name, &entries);
        }
    }
    File_FreeList(&names);
    Mem_Free(source);
    const ZIP_BUILDER_ARCHIVE archive =
        ZipBuilder_Build(entries.items, entries.count);
    char *const dir = Str_Format("%s/newest/%s", root, game);
    CHECK(Result_Log(File_MakeDir(dir), LOG_LEVEL_ERROR));
    for (int i = 0; i < entries.count; i++) {
        if (strcmp(entries.items[i].name, "patch.ini") == 0) {
            char *const ini = Str_Format("%s/%s.ini", dir, patch);
            TestDir_Write(ini, entries.items[i].data, entries.items[i].size);
            Mem_Free(ini);
        }
        Mem_Free((void *)entries.items[i].name);
        Mem_Free((void *)entries.items[i].data);
    }
    char *const zip = Str_Format("%s/%s.zip", dir, patch);
    TestDir_Write(zip, archive.data, archive.size);
    Mem_Free(zip);
    Mem_Free(archive.data);
    Server_WriteIndex(dir);
    Mem_Free(dir);
}

// Packs the patch for each game that it has a folder for, or for
// SERVER_DEFAULT_GAME when it has none.
[[maybe_unused]] static void Server_Pack(
    const char *const root, const char *const patch)
{
    char *const source = Str_Format("%s/source/%s", root, patch);
    FILE_LIST names;
    CHECK(Result_Log(
        File_ListDir(source, &g_HeapAllocator, &names), LOG_LEVEL_ERROR));
    Mem_Free(source);
    bool packed = false;
    for (int32_t i = 0; i < names.count; i++) {
        if (Server_IsGame(names.items[i])) {
            Server_PackGame(root, patch, names.items[i]);
            packed = true;
        }
    }
    File_FreeList(&names);
    if (!packed) {
        Server_PackGame(root, patch, SERVER_DEFAULT_GAME);
    }
}

// Writes <root>/source/<patch>/<file> with content, and packs the patch.
[[maybe_unused]] static void Server_AddFile(
    const char *const root, const char *const patch, const char *const file,
    const char *const content)
{
    char *const path = Str_Format("source/%s/%s", patch, file);
    PatchBuilder_Write(root, path, content);
    Mem_Free(path);
    Server_Pack(root, patch);
}

// Writes the patch.ini of patch with the title "Patch <patch>" and the
// given lines after it, such as "needs = base\n", or none, and packs the
// patch.
[[maybe_unused]] static void Server_AddPatch(
    const char *const root, const char *const patch, const char *const lines)
{
    char *const text = Str_Format("title = Patch %s\n%s", patch, lines);
    Server_AddFile(root, patch, "patch.ini", text);
    Mem_Free(text);
}

// Returns the contents of a file, or nullptr when it cannot be read.
// Mem_Free releases them.
[[maybe_unused]] static char *Server_Read(
    const char *const root, const char *const path)
{
    char *const full = Str_Format("%s/%s", root, path);
    char *const data = TestDir_Read(full);
    Mem_Free(full);
    return data;
}

// Returns the text of the entry name in the archive <root>/<zip>, or
// nullptr when the archive or the entry is missing. Mem_Free releases it.
[[maybe_unused]] static char *Server_ReadZip(
    const char *const root, const char *const zip, const char *const name)
{
    char *const path = Str_Format("%s/%s", root, zip);
    READER reader;
    ARCHIVE *archive = nullptr;
    const bool opened = Result_Ignore(Reader_OpenFile(&reader, path))
        && Result_Ignore(Archive_Open(
            &g_ZipFormat, &reader, &g_HeapAllocator, &archive));
    Mem_Free(path);
    const ARCHIVE_ENTRY *const entry =
        opened ? Archive_Find(archive, name) : nullptr;
    uint8_t *data = nullptr;
    char *text = nullptr;
    if (entry != nullptr
        && Result_Ignore(Archive_Read(archive, entry, &data))) {
        const size_t size = ArchiveEntry_GetSize(entry);
        text = Mem_Alloc(size + 1);
        memcpy(text, data, size);
        text[size] = '\0';
        Allocator_Free(&g_HeapAllocator, data, size);
    }
    if (opened) {
        Archive_Close(archive);
    }
    return text;
}

// Fetches file:// URLs as a PATCH_FETCH_FN: decodes the percent escapes of
// the path, leaves out a query, and reads the file, or index.html for a
// path that ends with '/'.
[[maybe_unused]] static void Server_Fetch(
    PATCH_FETCH *const fetches, const int32_t count,
    const PATCH_FETCH_PROGRESS *const progress)
{
    for (int32_t i = 0; i < count; i++) {
        PATCH_FETCH *const fetch = &fetches[i];
        *fetch = (PATCH_FETCH) { .url = fetch->url };
        const char *start = fetch->url + strlen("file://");
        if (start[0] == '/' && start[2] == ':') {
            start++;
        }
        const size_t length = strcspn(start, "?");
        char *path = Mem_Alloc(length + 1);
        size_t size = 0;
        for (size_t j = 0; j < length; j++) {
            char hex[3] = { 0 };
            if (start[j] == '%' && j + 2 < length) {
                memcpy(hex, start + j + 1, 2);
                path[size++] = (char)strtol(hex, nullptr, 16);
                j += 2;
            } else {
                path[size++] = start[j];
            }
        }
        path[size] = '\0';
        if (size > 0 && path[size - 1] == '/') {
            char *const index = Str_Format("%sindex.html", path);
            Mem_Free(path);
            path = index;
        }
        READER reader;
        const RESULT opened = Reader_OpenFile(&reader, path);
        if (!IS_OK(opened)) {
            Result_Ignore(opened);
            fetch->result = FAIL("cannot read %s", path);
            Mem_Free(path);
            continue;
        }
        Mem_Free(path);
        const size_t file_size = Reader_Size(&reader);
        fetch->data = Mem_Alloc(file_size + 1);
        Reader_ReadBytes(&reader, fetch->data, file_size);
        Reader_Close(&reader);
        fetch->result = Reader_Result(&reader);
        fetch->size = file_size;
        if (progress != nullptr && progress->received != nullptr) {
            progress->received(progress->context, fetch, file_size, file_size);
        }
        if (progress != nullptr && progress->ended != nullptr) {
            progress->ended(progress->context, fetch);
        }
    }
}

// Returns whether <root>/<path> exists.
[[maybe_unused]] static bool Server_Exists(
    const char *const root, const char *const path)
{
    char *const full = Str_Format("%s/%s", root, path);
    const bool exists = File_Exists(full);
    Mem_Free(full);
    return exists;
}
