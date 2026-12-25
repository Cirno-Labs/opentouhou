#pragma once

// Builds patch servers of file:// URLs for the tests of patches and
// othpatch, in the test directories of test_dir.h, and fetches them
// without a server.

#include "patches/fetch.h"
#include "tests/patches/patch_builder.h"

#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/hash/sha256.h"
#include "core/io/file.h"
#include "core/io/reader.h"

#include <stdlib.h>
#include <string.h>

// Returns the URL of the server folder root, ending with '/'. Mem_Free
// releases it.
[[maybe_unused]] static char *Server_Url(const char *const root)
{
    char *const root_url = TestDir_FileUrl(root);
    char *const url = Str_Format("%s/", root_url);
    Mem_Free(root_url);
    return url;
}

// Writes <root>/patches.ini with text, its sections.
[[maybe_unused]] static void Server_AddIndex(
    const char *const root, const char *const text)
{
    PatchBuilder_Write(root, "patches.ini", text);
}

// Writes <root>/<patch>/patch.ini with the title "Patch <patch>" and the
// given lines after it, such as "needs = base\n", or none.
[[maybe_unused]] static void Server_AddPatch(
    const char *const root, const char *const patch, const char *const lines)
{
    char *const text = Str_Format("title = Patch %s\n%s", patch, lines);
    char *const path = Str_Format("%s/patch.ini", patch);
    PatchBuilder_Write(root, path, text);
    Mem_Free(path);
    Mem_Free(text);
}

// Writes <root>/<patch>/<file> with content.
[[maybe_unused]] static void Server_AddFile(
    const char *const root, const char *const patch, const char *const file,
    const char *const content)
{
    char *const path = Str_Format("%s/%s", patch, file);
    PatchBuilder_Write(root, path, content);
    Mem_Free(path);
}

// Returns the files.txt line for a file with content:
// "<sha256> <size> <file>\n". Mem_Free releases it.
[[maybe_unused]] static char *Server_Entry(
    const char *const file, const char *const content)
{
    char hex[SHA256_HEX_SIZE];
    Sha256_ComputeHex(content, strlen(content), hex);
    return Str_Format("%s %zu %s\n", hex, strlen(content), file);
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
// the path, leaves out a query, and reads the file.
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
        char *const path = Mem_Alloc(length + 1);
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
