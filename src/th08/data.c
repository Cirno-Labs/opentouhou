#include "th08/data.h"

#include "core/archive.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "core/host.h"
#include "core/patch.h"
#include "core/vfs.h"
#include "stg/pbgz.h"

#include <string.h>

#define M_VERSION_FILE "th08_0100d.ver"
#define M_MUSIC_FILE "thbgm.dat"
#define M_MUSIC_MAGIC "ZWAV"
#define M_MUSIC_VERSION 1
#define M_MUSIC_GAME_VERSION 0x800
#define M_PATCH_PRIORITY 100
#define M_ARCHIVE_PRIORITY 11

#define M_ARCHIVE_FILE "th08.dat"

const char *const g_DataArchives[DATA_ARCHIVE_COUNT] = {
    M_ARCHIVE_FILE,
    M_MUSIC_FILE,
};

static const PBGZ_FILE_KEYS m_FileKeys = {
    .kinds = {
        { 'M', { 0x1b, 0x37, 64, 10240 } },
        { 'T', { 0x51, 0xe9, 64, 12288 } },
        { 'A', { 0xc1, 0x51, 5120, 8192 } },
        { 'J', { 0x03, 0x19, 5120, 30720 } },
        { 'E', { 0xab, 0xcd, 512, 4096 } },
        { 'W', { 0x12, 0x34, 1024, 10240 } },
        { '-', { 0x35, 0x97, 128, 10240 } },
        { '*', { 0x99, 0x37, 1024, 4096 } },
    },
};

const ARCHIVE_FORMAT g_DataFormat = PBGZ_FORMAT(&m_FileKeys);

static const PATCH_STACK *m_Patches = nullptr;

static const char *const m_InterfacePrefixes[] = {
    "title",
    "result",
    "music",
    "staff",
};

// Returns the name a file of th08.dat is addressed by in the archive, and
// in a thcrap patch of it: the game passes a file's historical "data/..."
// path, but the archive stores it, and a patch replaces it, by that path's
// last component alone.
static const char *M_ArchiveName(const char *const path)
{
    const char *const slash = strrchr(path, '/');
    return slash != nullptr ? slash + 1 : path;
}

// Returns the archive name of path, or nullptr when path already is one,
// so a lookup that misses by path can retry it by name.
static const char *M_Fallback(const char *const path)
{
    const char *const name = M_ArchiveName(path);
    return name != path ? name : nullptr;
}

// Returns whether name is the ANM file of a menu, a screen or the text
// rows, which only change what is drawn.
static bool M_IsInterfaceAnm(const char *const name)
{
    if (strcmp(name, "front.anm") == 0 || strcmp(name, "text.anm") == 0) {
        return true;
    }
    for (size_t i = 0; i < ARRAY_SIZE(m_InterfacePrefixes); i++) {
        if (Str_StartsWith(name, m_InterfacePrefixes[i])) {
            return true;
        }
    }
    return false;
}

static PATCH_FILE_KIND M_Classify(const char *const path)
{
    const char *const slash = strrchr(path, '/');
    const char *const name = slash != nullptr ? slash + 1 : path;
    if (Str_EndsWith(name, ".ecl") || Str_EndsWith(name, ".std")
        || Str_EndsWith(name, ".sht")
        || (Str_StartsWith(name, "msg") && Str_EndsWith(name, ".dat"))) {
        return PATCH_FILE_GAMEPLAY;
    }
    if (Str_EndsWith(name, ".anm") && !M_IsInterfaceAnm(name)) {
        return PATCH_FILE_IGNORED;
    }
    return PATCH_FILE_DATA;
}

static RESULT M_MountArchive(const char *const name, const int32_t priority)
{
    READER file;
    MUST(Vfs_Open(Host_GetFiles(), name, VFS_STREAM, &file));
    ARCHIVE *archive;
    MUST(Archive_Open(&g_DataFormat, &file, &g_HeapAllocator, &archive));
    if (Archive_Find(archive, M_VERSION_FILE) == nullptr) {
        Archive_Close(archive);
        return FAIL("%s has no %s", name, M_VERSION_FILE);
    }
    Vfs_MountSource(
        Host_GetFiles(), "", Archive_ToSource(archive, ""), priority);
    return OK;
}

// Checks the header of thbgm.dat: "ZWAV", version 1, game version 0x800.
static RESULT M_CheckMusic(void)
{
    READER file;
    MUST(Vfs_Open(Host_GetFiles(), M_MUSIC_FILE, VFS_STREAM, &file));
    char magic[4];
    Reader_ReadBytes(&file, magic, sizeof(magic));
    const uint32_t version = Reader_ReadU32(&file);
    const uint32_t game_version = Reader_ReadU32(&file);
    Reader_Close(&file);
    MUST(Reader_Result(&file));
    FAIL_IF(
        memcmp(magic, M_MUSIC_MAGIC, sizeof(magic)) != 0
            || version != M_MUSIC_VERSION
            || game_version != M_MUSIC_GAME_VERSION,
        "%s is not the music of th08 1.00", M_MUSIC_FILE);
    return OK;
}

// Wraps the patch VFS source so a lookup that misses a file's "data/..."
// path retries it by its archive name, as Data_IsPatched and
// Data_LoadDiff do: an ANM-embedded or named image keeps its own
// "data/..." name, which already matches on the first try.
typedef struct {
    VFS_SOURCE base;
    VFS_SOURCE *inner;
} M_PATCH_SOURCE;

static bool M_Contains(const VFS_SOURCE *const base, const char *const path)
{
    const M_PATCH_SOURCE *const source = (const M_PATCH_SOURCE *)base;
    if (source->inner->funcs->contains(source->inner, path)) {
        return true;
    }
    const char *const name = M_Fallback(path);
    return name != nullptr
        && source->inner->funcs->contains(source->inner, name);
}

static RESULT M_Open(
    VFS_SOURCE *const base, const char *const path, const VFS_MODE mode,
    READER *const out)
{
    M_PATCH_SOURCE *const source = (M_PATCH_SOURCE *)base;
    if (source->inner->funcs->contains(source->inner, path)) {
        return source->inner->funcs->open(source->inner, path, mode, out);
    }
    return source->inner->funcs->open(
        source->inner, M_ArchiveName(path), mode, out);
}

static void M_ListPatched(
    const VFS_SOURCE *const base, const char *const dir,
    void (*const visit)(void *user, const char *name), void *const user)
{
    const M_PATCH_SOURCE *const source = (const M_PATCH_SOURCE *)base;
    source->inner->funcs->list(source->inner, dir, visit, user);
}

static void M_ClosePatched(VFS_SOURCE *const base)
{
    M_PATCH_SOURCE *const source = (M_PATCH_SOURCE *)base;
    source->inner->funcs->close(source->inner);
    Mem_Free(source);
}

static const VFS_SOURCE_FUNCS m_PatchFuncs = {
    .contains = M_Contains,
    .open = M_Open,
    .list = M_ListPatched,
    .close = M_ClosePatched,
};

RESULT Data_VisitPatches(
    const char *const path, RESULT (*const visit)(void *user, READER *reader),
    void *const user)
{
    return Patch_VisitFiles(m_Patches, path, visit, user);
}

static VFS_SOURCE *M_WrapPatchSource(VFS_SOURCE *const inner)
{
    M_PATCH_SOURCE *const source = Mem_Alloc(sizeof(*source));
    source->base.funcs = &m_PatchFuncs;
    source->base.name = inner->name;
    source->inner = inner;
    return &source->base;
}

const PATCH_GAME g_PatchGame = {
    .build = "v1.00d",
    .layout = PATCH_LAYOUT_PATHS,
    .classify = M_Classify,
};

RESULT Data_Mount(void)
{
    MUST(M_MountArchive(M_ARCHIVE_FILE, M_ARCHIVE_PRIORITY));
    return M_CheckMusic();
}

void Data_SetPatches(const PATCH_STACK *const patches)
{
    m_Patches = patches;
    if (patches != nullptr) {
        Vfs_MountSource(
            Host_GetFiles(), "",
            M_WrapPatchSource(Patch_CreateSource(patches, &g_HeapAllocator)),
            M_PATCH_PRIORITY);
    }
}

JSON_VALUE *Data_LoadDiff(
    const char *const path, const ALLOCATOR *const allocator)
{
    JSON_VALUE *const diff = Patch_LoadDiff(m_Patches, path, allocator);
    if (diff != nullptr) {
        return diff;
    }
    const char *const name = M_Fallback(path);
    return name == nullptr //
        ? nullptr
        : Patch_LoadDiff(m_Patches, name, allocator);
}

bool Data_IsPatched(const char *const path)
{
    if (Patch_Touches(m_Patches, path)) {
        return true;
    }
    const char *const name = M_Fallback(path);
    return name != nullptr && Patch_Touches(m_Patches, name);
}
