#pragma once

// Builds patch servers of file:// URLs for the tests of patches and
// othpatch, in the test directories of test_dir.h, and fetches them
// without a server. A server folder holds newest/ as the patch server
// does: each patch as a folder and as <patch>.zip, and index.html, the
// listing of newest/.

#include "patches/fetch.h"
#include "tests/patches/patch_builder.h"
#include "tests/zip_builder.h"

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

// Writes <root>/newest/<patch>.zip from the folder of the patch, and
// index.html, which links to every archive and folder of newest/ as
// nginx's autoindex does, with the size of each archive. Every date is the
// same, so a repacked archive gets a new stamp only when its size changes.
[[maybe_unused]] static void Server_Pack(
    const char *const root, const char *const patch)
{
    char *const newest = Str_Format("%s/newest", root);
    SERVER_ENTRIES entries = {};
    Server_Collect(newest, patch, &entries);
    const ZIP_BUILDER_ARCHIVE archive =
        ZipBuilder_Build(entries.items, entries.count);
    for (int i = 0; i < entries.count; i++) {
        Mem_Free((void *)entries.items[i].name);
        Mem_Free((void *)entries.items[i].data);
    }
    char *const zip = Str_Format("%s/%s.zip", newest, patch);
    TestDir_Write(zip, archive.data, archive.size);
    Mem_Free(zip);
    Mem_Free(archive.data);

    FILE_LIST names;
    CHECK(Result_Log(
        File_ListDir(newest, &g_HeapAllocator, &names), LOG_LEVEL_ERROR));
    char *index = Str_Dup("<html><body><pre><a href=\"../\">../</a>\n");
    for (int32_t i = 0; i < names.count; i++) {
        const char *const name = names.items[i];
        if (strcmp(name, "index.html") == 0) {
            continue;
        }
        const bool archive_file = Str_EndsWith(name, ".zip");
        const char *const slash = archive_file ? "" : "/";
        char size[32] = "-";
        if (archive_file) {
            char *const path = Str_Format("%s/%s", newest, name);
            READER reader;
            CHECK(Result_Log(Reader_OpenFile(&reader, path), LOG_LEVEL_ERROR));
            snprintf(size, sizeof(size), "%zu", Reader_Size(&reader));
            Reader_Close(&reader);
            Mem_Free(path);
        }
        char *const line = Str_Format(
            "%s<a href=\"%s%s\">%s%s</a>    27-Dec-2026 10:00    %s\n", index,
            name, slash, name, slash, size);
        Mem_Free(index);
        index = line;
    }
    File_FreeList(&names);
    PatchBuilder_Write(newest, "index.html", index);
    Mem_Free(index);
    Mem_Free(newest);
}

// Writes <root>/newest/<patch>/<file> with content, and packs the patch.
[[maybe_unused]] static void Server_AddFile(
    const char *const root, const char *const patch, const char *const file,
    const char *const content)
{
    char *const path = Str_Format("newest/%s/%s", patch, file);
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
