#include "tests/th11/th11_data.h"

#include "tests/test.h"
#include "tests/tha1_builder.h"
#include "th11/data.h"

#include "core/base/assert.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/host/null.h"
#include "core/vfs.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t *m_StdinData;
static size_t m_StdinSize;

static bool M_ContainsStdin(const VFS_SOURCE *source, const char *path);
static RESULT M_OpenStdin(
    VFS_SOURCE *source, const char *path, VFS_MODE mode, READER *reader);
static void M_CloseStdin(VFS_SOURCE *source);

static const VFS_SOURCE_FUNCS m_StdinFuncs = {
    .contains = M_ContainsStdin,
    .open = M_OpenStdin,
    .close = M_CloseStdin,
};

static VFS_SOURCE m_StdinSource = {
    .funcs = &m_StdinFuncs,
    .name = "retail stdin",
};

// Returns the folder of the retail data that $TH11_DATA names, or skips
// the test when it is unset.
static const char *M_GetRetailDir(void)
{
    const char *const dir = getenv("TH11_DATA");
    if (dir == nullptr || dir[0] == '\0') {
        TEST_SKIP("TH11_DATA names no folder of th11 1.00a");
    }
    return dir;
}

__attribute__((destructor)) static void M_FreeStdinData(void)
{
    Mem_Free(m_StdinData);
}

static bool M_ContainsStdin(
    const VFS_SOURCE *const source, const char *const path)
{
    return strcmp(path, "th11.dat") == 0;
}

static RESULT M_OpenStdin(
    VFS_SOURCE *const source, const char *const path, const VFS_MODE mode,
    READER *const reader)
{
    FAIL_IF(
        !M_ContainsStdin(source, path), "%s is not in the stdin source", path);
    return Th11Data_OpenRetailArchive(reader);
}

static void M_CloseStdin(VFS_SOURCE *const source)
{
}

// Reads a supplied archive directly into RAM when its size is given,
// so a remote loader check needs no stored copy of the original data.
RESULT Th11Data_OpenRetailArchive(READER *const reader)
{
    const char *const size_text = getenv("TH11_ARCHIVE_STDIN_SIZE");
    if (size_text != nullptr) {
        if (m_StdinData == nullptr) {
            char *end;
            const unsigned long long parsed = strtoull(size_text, &end, 10);
            FAIL_IF(
                *size_text == '\0' || *end != '\0' || parsed == 0
                    || parsed > 256u * 1024u * 1024u,
                "TH11_ARCHIVE_STDIN_SIZE must be an archive size up to 256 "
                "MiB");
            const size_t size = (size_t)parsed;
            uint8_t *const data = Mem_Alloc(size);
            const size_t read = fread(data, 1, size, stdin);
            if (read != size || fgetc(stdin) != EOF || ferror(stdin) != 0) {
                Mem_Free(data);
                return FAIL(
                    "stdin does not hold the declared TH11 archive size");
            }
            m_StdinData = data;
            m_StdinSize = size;
        }
        Reader_OpenBuffer(reader, m_StdinData, m_StdinSize, "th11.dat");
        return OK;
    }
    const char *const directory = M_GetRetailDir();
    char path[1024];
    snprintf(path, sizeof(path), "%s/th11.dat", directory);
    return Reader_OpenFile(reader, path);
}

RESULT Th11Data_MountRetail(void)
{
    const bool streamed = getenv("TH11_ARCHIVE_STDIN_SIZE") != nullptr;
    const char *const directory = streamed ? nullptr : M_GetRetailDir();
    MUST(NullHost_OpenFiles(directory, nullptr));
    if (streamed) {
        Vfs_MountSource(Host_GetFiles(), "", &m_StdinSource, 0);
    }
    const RESULT result = Data_Mount();
    if (!IS_OK(result)) {
        NullHost_CloseFiles();
    }
    return result;
}

void Th11Data_WriteArchive(
    const char *const directory, const TH11_DATA_FILE *const files,
    const int32_t count)
{
    THA1_BUILDER_FILE *const entries =
        Mem_Alloc((size_t)count * sizeof(*entries) + 1);
    for (int32_t i = 0; i < count; i++) {
        entries[i] = (THA1_BUILDER_FILE) {
            .name = files[i].name,
            .data = (const uint8_t *)files[i].content,
            .size = strlen(files[i].content),
        };
    }
    size_t size = 0;
    uint8_t *const bytes =
        Tha1Builder_Build(entries, count, g_DataFormat.context, &size);
    Mem_Free(entries);
    Th11Data_WriteFile(directory, "th11.dat", bytes, size);
    Allocator_Free(&g_HeapAllocator, bytes, size);
}

void Th11Data_WriteFile(
    const char *const directory, const char *const name, const void *const data,
    const size_t size)
{
    char *const path = Str_Format("%s/%s", directory, name);
    if (!SDL_SaveFile(path, data, size)) {
        LOG_FATAL("cannot create %s: %s", path, SDL_GetError());
    }
    Mem_Free(path);
}

void Th11Data_OpenFiles(const char *const directory)
{
    ASSERT(Result_Ignore(NullHost_OpenFiles(directory, directory)));
}

RESULT Th11Data_Mount(const char *const directory)
{
    Th11Data_OpenFiles(directory);
    return Data_Mount();
}

void Th11Data_Unmount(void)
{
    NullHost_CloseFiles();
}
