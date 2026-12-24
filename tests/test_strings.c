#include "tests/test_strings.h"

#include "core/base/memory.h"
#include "core/base/result.h"
#include "core/text/string_table.h"
#include "core/vfs.h"

// The build gives the game's strings.h as TEST_STRINGS_HEADER.
#include TEST_STRINGS_HEADER

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    VFS_SOURCE base;
    const char *text;
    size_t size;
} M_SOURCE;

extern const uint8_t g_TestStringsFile[];
extern const size_t g_TestStringsFileSize;

static bool M_Contains(const VFS_SOURCE *const source, const char *const path)
{
    return strcmp(path, STRING_TABLE_PATH) == 0;
}

static RESULT M_Open(
    VFS_SOURCE *const source, const char *const path, const VFS_MODE mode,
    READER *const out)
{
    const M_SOURCE *const file = (const M_SOURCE *)source;
    Reader_OpenBuffer(out, file->text, file->size, path);
    return OK;
}

static void M_List(
    const VFS_SOURCE *const source, const char *const dir,
    void (*const visit)(void *user, const char *name), void *const user)
{
}

static void M_Close(VFS_SOURCE *const source)
{
    Mem_Free(source);
}

static const VFS_SOURCE_FUNCS m_Funcs = {
    .contains = M_Contains,
    .open = M_Open,
    .list = M_List,
    .close = M_Close,
};

static void M_Mount(
    VFS *const files, const char *const name, const char *const text,
    const size_t size, const int32_t priority)
{
    M_SOURCE *const source = Mem_AllocZ(sizeof(*source));
    source->base.funcs = &m_Funcs;
    source->base.name = name;
    source->text = text;
    source->size = size;
    Vfs_MountSource(files, "", &source->base, priority);
}

__attribute__((constructor)) static void M_LoadGameStrings(void)
{
    TestStrings_Load(nullptr);
}

void TestStrings_Mount(VFS *const files)
{
    const char *const program = (const char *)g_TestStringsFile;
    M_Mount(files, "program", program, g_TestStringsFileSize, 0);
}

static VFS *m_ProgramFiles;

static VFS *M_GetProgramFiles(void)
{
    return m_ProgramFiles;
}

void TestStrings_UseInHost(HOST *const host)
{
    if (m_ProgramFiles == nullptr) {
        m_ProgramFiles = Vfs_Create(&g_HeapAllocator);
        TestStrings_Mount(m_ProgramFiles);
    }
    host->get_files = M_GetProgramFiles;
}

void TestStrings_Load(const char *const text)
{
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    TestStrings_Mount(files);
    if (text != nullptr) {
        M_Mount(files, "test", text, strlen(text), 1);
    }
    const RESULT result = Strings_Load(files);
    Vfs_Destroy(files);
    if (!Result_Log(result, LOG_LEVEL_ERROR)) {
        abort();
    }
}
