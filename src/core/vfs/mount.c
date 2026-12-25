#include "core/vfs/mount.h"

#include "core/base/array.h"
#include "core/base/string.h"
#include "core/vfs/dir_source.h"
#include "core/vfs/normalize.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
    VFS_SOURCE *source;
    char *mount_at;
    int32_t priority;
} VFS_MOUNT;

typedef struct {
    char *name;
    char *normalized;
    int32_t priority;
} M_LISTED;

typedef ARRAY(M_LISTED) M_LISTED_ARRAY;

typedef struct {
    const VFS *vfs;
    const char *dir;
    int32_t priority;
    M_LISTED_ARRAY *listed;
} M_LIST_VISIT;

typedef ARRAY(VFS_MOUNT) VFS_MOUNT_ARRAY;

typedef struct {
    char *normalized;
    int32_t priority;
} M_HIDDEN;

typedef ARRAY(M_HIDDEN) M_HIDDEN_ARRAY;

struct VFS {
    VFS_MOUNT_ARRAY mounts;
    M_HIDDEN_ARRAY hidden;
    VFS_HOOK hook;
    void *hook_context;
    const ALLOCATOR *allocator;
};

static void M_FreeText(const VFS *const vfs, char *const text)
{
    Allocator_Free(vfs->allocator, text, strlen(text) + 1);
}

// Returns whether Vfs_Hide hides the normalized path in sources mounted at
// priority.
static bool M_IsHidden(
    const VFS *const vfs, const char *const normalized, const int32_t priority)
{
    for (int32_t i = 0; i < vfs->hidden.count; i++) {
        const M_HIDDEN *const hidden = &vfs->hidden.items[i];
        if (priority <= hidden->priority
            && strcmp(hidden->normalized, normalized) == 0) {
            return true;
        }
    }
    return false;
}

static bool M_Has(
    const VFS *const vfs, const VFS_MOUNT *const mount,
    const char *const normalized)
{
    const char *const below = VfsNormalize_Below(normalized, mount->mount_at);
    return below != nullptr
        && mount->source->funcs->contains(mount->source, below)
        && !M_IsHidden(vfs, normalized, mount->priority);
}

static const VFS_MOUNT *M_Find(
    const VFS *const vfs, const char *const path, const bool writing)
{
    const VFS_MOUNT *best = nullptr;
    for (int32_t i = 0; i < vfs->mounts.count; i++) {
        const VFS_MOUNT *const mount = &vfs->mounts.items[i];
        const char *const below = VfsNormalize_Below(path, mount->mount_at);
        if (below == nullptr) {
            continue;
        }
        const bool missing = writing //
            ? mount->source->funcs->write == nullptr
            : !M_Has(vfs, mount, path);
        if (missing) {
            continue;
        }
        if (best == nullptr || mount->priority >= best->priority) {
            best = mount;
        }
    }
    return best;
}

static char *M_JoinSourceNames(const VFS *const vfs)
{
    char *joined = Str_Dup("");
    for (int32_t i = 0; i < vfs->mounts.count; i++) {
        const char *const name = vfs->mounts.items[i].source->name;
        char *const next =
            i == 0 ? Str_Dup(name) : Str_Format("%s, %s", joined, name);
        Mem_Free(joined);
        joined = next;
    }
    return joined;
}

static RESULT M_NotFound(
    const VFS *const vfs, const char *const path, const char *const normalized)
{
    char *const names = M_JoinSourceNames(vfs);
    const RESULT result = strcmp(path, normalized) == 0
        ? FAIL("%s: not found, searched: %s", path, names)
        : FAIL(
              "%s (normalized %s): not found, searched: %s", path, normalized,
              names);
    Mem_Free(names);
    return result;
}

VFS *Vfs_Create(const ALLOCATOR *const allocator)
{
    VFS *const vfs = Allocator_AllocZ(allocator, sizeof(*vfs));
    Array_Create(&vfs->mounts, allocator);
    Array_Create(&vfs->hidden, allocator);
    vfs->allocator = allocator;
    return vfs;
}

void Vfs_Destroy(VFS *const vfs)
{
    for (int32_t i = 0; i < vfs->mounts.count; i++) {
        VFS_SOURCE *const source = vfs->mounts.items[i].source;
        source->funcs->close(source);
        M_FreeText(vfs, vfs->mounts.items[i].mount_at);
    }
    Array_Free(&vfs->mounts);
    for (int32_t i = 0; i < vfs->hidden.count; i++) {
        M_FreeText(vfs, vfs->hidden.items[i].normalized);
    }
    Array_Free(&vfs->hidden);
    Allocator_Free(vfs->allocator, vfs, sizeof(*vfs));
}

void Vfs_MountSource(
    VFS *const vfs, const char *const mount_at, VFS_SOURCE *const source,
    const int32_t priority)
{
    Array_Append(
        &vfs->mounts,
        ((VFS_MOUNT) {
            .source = source,
            .mount_at = Str_DupWith(vfs->allocator, mount_at),
            .priority = priority,
        }));
}

RESULT Vfs_MountDir(
    VFS *const vfs, const char *const mount_at, const char *const path,
    const int32_t priority, const bool writable)
{
    VFS_SOURCE *source;
    MUST(VfsDirSource_Create(path, writable, vfs->allocator, &source));
    Vfs_MountSource(vfs, mount_at, source, priority);
    return OK;
}

void Vfs_Hide(VFS *const vfs, const char *const path, const int32_t priority)
{
    char *normalized;
    const RESULT result = VfsNormalize_Path(path, vfs->allocator, &normalized);
    if (!IS_OK(result)) {
        Result_Ignore(result);
        return;
    }
    Array_Append(
        &vfs->hidden,
        ((M_HIDDEN) {
            .normalized = normalized,
            .priority = priority,
        }));
}

bool Vfs_Exists(const VFS *const vfs, const char *const path)
{
    char *normalized;
    const RESULT result = VfsNormalize_Path(path, vfs->allocator, &normalized);
    if (!IS_OK(result)) {
        Result_Ignore(result);
        return false;
    }
    const bool found = M_Find(vfs, normalized, false) != nullptr;
    M_FreeText(vfs, normalized);
    return found;
}

static RESULT M_OpenFrom(
    VFS *const vfs, const VFS_MOUNT *const mount, const char *const path,
    const char *const normalized, const VFS_MODE mode, READER *const out)
{
    const char *const below = VfsNormalize_Below(normalized, mount->mount_at);
    MUST(
        mount->source->funcs->open(mount->source, below, mode, out), "%s",
        path);
    if (mode == VFS_IN_MEMORY && vfs->hook != nullptr) {
        const RESULT result = vfs->hook(vfs->hook_context, path, out);
        if (!IS_OK(result)) {
            Reader_Close(out);
            return result;
        }
    }
    return OK;
}

RESULT Vfs_Open(
    VFS *const vfs, const char *const path, const VFS_MODE mode,
    READER *const out)
{
    char *normalized;
    MUST(VfsNormalize_Path(path, vfs->allocator, &normalized), "%s", path);
    const VFS_MOUNT *const mount = M_Find(vfs, normalized, false);
    const RESULT result = mount == nullptr
        ? M_NotFound(vfs, path, normalized)
        : M_OpenFrom(vfs, mount, path, normalized, mode, out);
    M_FreeText(vfs, normalized);
    return result;
}

static RESULT M_VisitPriority(
    VFS *const vfs, const char *const path, const char *const normalized,
    const VFS_MODE mode, const int32_t priority,
    RESULT (*const visit)(void *user, const char *source_name, READER *file),
    void *const user)
{
    for (int32_t i = 0; i < vfs->mounts.count; i++) {
        const VFS_MOUNT *const mount = &vfs->mounts.items[i];
        if (mount->priority != priority || !M_Has(vfs, mount, normalized)) {
            continue;
        }
        VFS_SOURCE *const source = mount->source;
        if (source->funcs->open_each != nullptr) {
            const char *const below =
                VfsNormalize_Below(normalized, mount->mount_at);
            MUST(source->funcs->open_each(source, below, mode, visit, user));
            continue;
        }
        READER file;
        MUST(M_OpenFrom(vfs, mount, path, normalized, mode, &file));
        const RESULT result = visit(user, mount->source->name, &file);
        Reader_Close(&file);
        MUST(result);
    }
    return OK;
}

RESULT Vfs_OpenEach(
    VFS *const vfs, const char *const path, const VFS_MODE mode,
    RESULT (*const visit)(void *user, const char *source_name, READER *file),
    void *const user)
{
    char *normalized;
    MUST(VfsNormalize_Path(path, vfs->allocator, &normalized), "%s", path);
    int64_t visited = INT64_MIN;
    RESULT result = OK;
    while (IS_OK(result)) {
        int64_t next = INT64_MAX;
        for (int32_t i = 0; i < vfs->mounts.count; i++) {
            const VFS_MOUNT *const mount = &vfs->mounts.items[i];
            const int64_t priority = mount->priority;
            if (priority > visited && priority < next
                && M_Has(vfs, mount, normalized)) {
                next = priority;
            }
        }
        if (next == INT64_MAX) {
            break;
        }
        result = M_VisitPriority(
            vfs, path, normalized, mode, (int32_t)next, visit, user);
        visited = next;
    }
    M_FreeText(vfs, normalized);
    return result;
}

void Vfs_SetHook(VFS *const vfs, const VFS_HOOK hook, void *const context)
{
    vfs->hook = hook;
    vfs->hook_context = context;
}

RESULT Vfs_Write(
    VFS *const vfs, const char *const path, const void *const data,
    const size_t size)
{
    char *normalized;
    MUST(VfsNormalize_Path(path, vfs->allocator, &normalized), "%s", path);
    const VFS_MOUNT *const mount = M_Find(vfs, normalized, true);
    const size_t below = mount != nullptr
        ? (size_t)(VfsNormalize_Below(normalized, mount->mount_at) - normalized)
        : 0;
    M_FreeText(vfs, normalized);
    FAIL_IF(mount == nullptr, "%s: no writable source covers it", path);
    char *spelled;
    MUST(VfsNormalize_PathKeepCase(path, vfs->allocator, &spelled), "%s", path);
    const RESULT result =
        mount->source->funcs->write(mount->source, spelled + below, data, size);
    M_FreeText(vfs, spelled);
    return Result_Prefix(result, "%s", path);
}

RESULT Vfs_Remove(VFS *const vfs, const char *const name)
{
    FAIL_IF(
        name[0] == '\0' || strpbrk(name, "/\\:") != nullptr
            || strcmp(name, ".") == 0 || strcmp(name, "..") == 0,
        "%s: not a file name", name);
    char *normalized;
    MUST(VfsNormalize_Path(name, vfs->allocator, &normalized), "%s", name);
    const VFS_MOUNT *const mount = M_Find(vfs, normalized, true);
    RESULT result;
    if (mount == nullptr || mount->mount_at[0] != '\0') {
        result = FAIL("no writable source holds it");
    } else if (mount->source->funcs->remove == nullptr) {
        result = FAIL("source does not support removal");
    } else {
        result = mount->source->funcs->remove(mount->source, normalized);
    }
    M_FreeText(vfs, normalized);
    return Result_Prefix(result, "%s", name);
}

static void M_ListVisit(void *const user, const char *const name)
{
    M_LIST_VISIT *const visit = user;
    if (name[0] == '\0' || strchr(name, '\\') != nullptr) {
        return;
    }
    char *normalized;
    if (!Result_Ignore(
            VfsNormalize_Path(name, visit->vfs->allocator, &normalized))) {
        return;
    }
    if (visit->vfs->hidden.count > 0) {
        char *const path = visit->dir[0] == '\0'
            ? Str_Dup(normalized)
            : Str_Format("%s/%s", visit->dir, normalized);
        const bool hidden = M_IsHidden(visit->vfs, path, visit->priority);
        Mem_Free(path);
        if (hidden) {
            M_FreeText(visit->vfs, normalized);
            return;
        }
    }
    M_LISTED_ARRAY *const listed = visit->listed;
    for (int32_t i = 0; i < listed->count; i++) {
        M_LISTED *const entry = &listed->items[i];
        if (strcmp(entry->normalized, normalized) == 0) {
            if (visit->priority >= entry->priority) {
                M_FreeText(visit->vfs, entry->name);
                entry->name = Str_DupWith(visit->vfs->allocator, name);
                entry->priority = visit->priority;
            }
            M_FreeText(visit->vfs, normalized);
            return;
        }
    }
    Array_Append(
        listed,
        ((M_LISTED) {
            .name = Str_DupWith(visit->vfs->allocator, name),
            .normalized = normalized,
            .priority = visit->priority,
        }));
}

static int M_CompareListed(const void *const a, const void *const b)
{
    return strcmp(((const M_LISTED *)a)->name, ((const M_LISTED *)b)->name);
}

void Vfs_List(
    const VFS *const vfs, const char *const dir,
    void (*const visit)(void *user, const char *name), void *const user)
{
    char *normalized;
    if (!Result_Ignore(VfsNormalize_Path(dir, vfs->allocator, &normalized))) {
        return;
    }
    M_LISTED_ARRAY listed;
    Array_Create(&listed, vfs->allocator);
    for (int32_t i = 0; i < vfs->mounts.count; i++) {
        const VFS_MOUNT *const mount = &vfs->mounts.items[i];
        const char *const below =
            VfsNormalize_Below(normalized, mount->mount_at);
        if (below == nullptr) {
            continue;
        }
        M_LIST_VISIT state = {
            .vfs = vfs,
            .dir = normalized,
            .priority = mount->priority,
            .listed = &listed,
        };
        mount->source->funcs->list(mount->source, below, M_ListVisit, &state);
    }
    if (listed.count > 1) {
        qsort(
            listed.items, (size_t)listed.count, sizeof(M_LISTED),
            M_CompareListed);
    }
    for (int32_t i = 0; i < listed.count; i++) {
        visit(user, listed.items[i].name);
        M_FreeText(vfs, listed.items[i].name);
        M_FreeText(vfs, listed.items[i].normalized);
    }
    Array_Free(&listed);
    M_FreeText(vfs, normalized);
}
