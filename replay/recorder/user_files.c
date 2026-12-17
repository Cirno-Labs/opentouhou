#include "replay/recorder/user_files.h"

#include "core/base/memory.h"
#include "core/host.h"
#include "core/io/reader.h"
#include "core/vfs.h"
#include "core/vfs/normalize.h"

#include <SDL3/SDL_stdinc.h>
#include <stdint.h>
#include <string.h>

#define M_USER_FILES 8
typedef struct {
    VFS_SOURCE base;
    struct {
        char *path;
        void *data;
        size_t size;
    } files[M_USER_FILES];
    size_t count;
} M_USER_SOURCE;

static size_t M_FindUserFile(
    const VFS_SOURCE *const base, const char *const path)
{
    const M_USER_SOURCE *const source = (const M_USER_SOURCE *)base;
    for (size_t i = 0; i < source->count; i++) {
        if (SDL_strcasecmp(source->files[i].path, path) == 0) {
            return i;
        }
    }
    return SIZE_MAX;
}

static bool M_UserContains(
    const VFS_SOURCE *const source, const char *const path)
{
    return M_FindUserFile(source, path) != SIZE_MAX;
}

static RESULT M_UserOpen(
    VFS_SOURCE *const base, const char *const path, const VFS_MODE mode,
    READER *const out)
{
    const M_USER_SOURCE *const source = (const M_USER_SOURCE *)base;
    const size_t i = M_FindUserFile(base, path);
    FAIL_IF(i == SIZE_MAX, "%s: not written", path);
    Reader_OpenBuffer(out, source->files[i].data, source->files[i].size, path);
    return OK;
}

static void M_UserList(
    const VFS_SOURCE *const base, const char *const dir,
    void (*const visit)(void *user, const char *name), void *const user)
{
    const M_USER_SOURCE *const source = (const M_USER_SOURCE *)base;
    for (size_t i = 0; i < source->count; i++) {
        const char *const name =
            VfsNormalize_NameBelow(source->files[i].path, dir);
        if (name != nullptr) {
            visit(user, name);
        }
    }
}

static RESULT M_UserWrite(
    VFS_SOURCE *const base, const char *const path, const void *const data,
    const size_t size)
{
    M_USER_SOURCE *const source = (M_USER_SOURCE *)base;
    size_t i = M_FindUserFile(base, path);
    if (i == SIZE_MAX) {
        FAIL_IF(source->count == M_USER_FILES, "%s: too many files", path);
        i = source->count++;
        source->files[i].path = Mem_Dup(path, strlen(path) + 1);
    } else {
        Mem_Free(source->files[i].data);
    }
    source->files[i].data = Mem_Dup(data, size);
    source->files[i].size = size;
    return OK;
}

static RESULT M_UserRemove(VFS_SOURCE *const base, const char *const path)
{
    M_USER_SOURCE *const source = (M_USER_SOURCE *)base;
    const size_t i = M_FindUserFile(base, path);
    if (i != SIZE_MAX) {
        Mem_Free(source->files[i].path);
        Mem_Free(source->files[i].data);
        source->files[i] = source->files[--source->count];
    }
    return OK;
}

static void M_UserClose(VFS_SOURCE *const base)
{
    M_USER_SOURCE *const source = (M_USER_SOURCE *)base;
    for (size_t i = 0; i < source->count; i++) {
        Mem_Free(source->files[i].path);
        Mem_Free(source->files[i].data);
    }
    Mem_Free(source);
}

static const VFS_SOURCE_FUNCS m_UserFuncs = {
    .contains = M_UserContains,
    .open = M_UserOpen,
    .list = M_UserList,
    .write = M_UserWrite,
    .close = M_UserClose,
    .remove = M_UserRemove,
};

void RecorderUserFiles_Mount(void)
{
    M_USER_SOURCE *const source = Mem_AllocZ(sizeof(*source));
    source->base = (VFS_SOURCE) { .funcs = &m_UserFuncs, .name = "memory" };
    Vfs_MountSource(Host_GetUserFiles(), "", &source->base, 0);
}
