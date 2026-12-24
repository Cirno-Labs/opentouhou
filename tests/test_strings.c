#include "tests/test_strings.h"

#include "core/base/memory.h"
#include "core/base/result.h"
#include "core/text/translation.h"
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

static bool M_Contains(const VFS_SOURCE *const source, const char *const path)
{
    return strcmp(path, TRANSLATION_PATH) == 0;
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

// Reads translation as the only translation.txt.
static TRANSLATION *M_ReadTranslation(const char *const translation)
{
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    const size_t size = strlen(translation);
    M_Mount(files, "test", translation, size, 0);
    TRANSLATION *loaded = nullptr;
    const RESULT result =
        Translation_Load(files, TRANSLATION_PATH, &g_HeapAllocator, &loaded);
    Vfs_Destroy(files);
    if (!Result_Log(result, LOG_LEVEL_ERROR)) {
        abort();
    }
    return loaded;
}

void TestStrings_Load(const char *const translation)
{
    if (translation == nullptr) {
        Strings_Free();
        return;
    }
    TRANSLATION *const loaded = M_ReadTranslation(translation);
    Strings_Load(loaded);
    Translation_Free(loaded);
}
