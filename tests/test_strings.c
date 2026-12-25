#include "tests/test_strings.h"

#include "core/base/memory.h"
#include "core/base/result.h"
#include "core/base/string.h"
#include "core/text/translation.h"
#include "core/vfs.h"

// The build gives the game's strings.h as TEST_STRINGS_HEADER.
#include TEST_STRINGS_HEADER

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    VFS_SOURCE base;
    const char *path;
    const char *text;
    size_t size;
} M_SOURCE;

static bool M_Contains(const VFS_SOURCE *const source, const char *const path)
{
    return Str_EqualIgnoreCase(path, ((const M_SOURCE *)source)->path);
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
    const char *const path = ((const M_SOURCE *)source)->path;
    const char *const name = strrchr(path, '/');
    const size_t length = name == nullptr ? 0 : (size_t)(name - path);
    if (strlen(dir) == length && strncmp(dir, path, length) == 0) {
        visit(user, name == nullptr ? path : name + 1);
    }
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

TRANSLATION *TestStrings_ReadFile(
    const char *const path, const char *const text)
{
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    M_SOURCE *const source = Mem_AllocZ(sizeof(*source));
    source->base.funcs = &m_Funcs;
    source->base.name = "test";
    source->path = path;
    source->text = text;
    source->size = strlen(text);
    Vfs_MountSource(files, "", &source->base, 0);
    TRANSLATION *loaded = nullptr;
    const RESULT result =
        Translation_Load(files, TRANSLATION_PATH, &g_HeapAllocator, &loaded);
    Vfs_Destroy(files);
    if (!Result_Log(result, LOG_LEVEL_ERROR)) {
        abort();
    }
    return loaded;
}

void TestStrings_Load(const char *const strings)
{
    if (strings == nullptr) {
        Strings_Free();
        return;
    }
    TRANSLATION *const loaded = TestStrings_ReadFile("strings.toml", strings);
    Strings_Load(loaded);
    Translation_Free(loaded);
}
