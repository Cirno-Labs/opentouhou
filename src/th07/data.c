#include "th07/data.h"

#include "core/archive.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "core/host.h"
#include "core/vfs.h"
#include "stg/archive/pbg4.h"

#include <string.h>

#define M_VERSION_FILE "th07_0100b.ver"
#define M_MUSIC_FILE "thbgm.dat"
#define M_MUSIC_MAGIC "ZWAV"
#define M_MUSIC_VERSION 1
#define M_MUSIC_GAME_VERSION 0x700
#define M_ARCHIVE_PRIORITY 11

#define M_ARCHIVE_FILE "th07.dat"

const char *const g_DataArchives[DATA_ARCHIVE_COUNT] = {
    M_ARCHIVE_FILE,
    M_MUSIC_FILE,
};

static RESULT M_MountArchive(const char *const name, const int32_t priority)
{
    READER file;
    MUST(Vfs_Open(Host_GetFiles(), name, VFS_STREAM, &file));
    ARCHIVE *archive;
    MUST(Archive_Open(&g_Pbg4Format, &file, &g_HeapAllocator, &archive));
    if (Archive_Find(archive, M_VERSION_FILE) == nullptr) {
        Archive_Close(archive);
        return FAIL("%s has no %s", name, M_VERSION_FILE);
    }
    Vfs_MountSource(
        Host_GetFiles(), "", Archive_ToSource(archive, ""), priority);
    return OK;
}

// Checks the header of thbgm.dat: "ZWAV", version 1, game version 0x700.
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
        "%s is not the music of th07 1.00", M_MUSIC_FILE);
    return OK;
}

RESULT Data_Mount(void)
{
    MUST(M_MountArchive(M_ARCHIVE_FILE, M_ARCHIVE_PRIORITY));
    return M_CheckMusic();
}
