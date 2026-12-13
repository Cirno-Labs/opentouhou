#include "tests/test_engine_file.h"

#include "core/base/memory.h"
#include "core/engine_file.h"
#include "core/vfs.h"

#include <string.h>

typedef struct {
    VFS_SOURCE base;
    const char *text;
} M_SOURCE;

static bool M_Contains(const VFS_SOURCE *const source, const char *const path)
{
    return strcmp(path, ENGINE_FILE_PATH) == 0;
}

static RESULT M_Open(
    VFS_SOURCE *const source, const char *const path, const VFS_MODE mode,
    READER *const out)
{
    const M_SOURCE *const file = (const M_SOURCE *)source;
    Reader_OpenBuffer(out, file->text, strlen(file->text), path);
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

void TestEngineFile_Load(void (*const load)(VFS *files), const char *const text)
{
    M_SOURCE *const source = Mem_AllocZ(sizeof(*source));
    source->base.funcs = &m_Funcs;
    source->base.name = "engine config";
    source->text = text;
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    Vfs_MountSource(files, "", &source->base, 0);
    load(files);
    Vfs_Destroy(files);
}
