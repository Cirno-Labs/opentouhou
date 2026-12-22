#include "th08/data.h"

#include "core/archive.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "core/host.h"
#include "core/vfs.h"
#include "stg/archive/pbgz.h"

#include <string.h>

#define M_VERSION_FILE "th08_0100d.ver"
#define M_MUSIC_FILE "thbgm.dat"
#define M_MUSIC_MAGIC "ZWAV"
#define M_MUSIC_VERSION 1
#define M_MUSIC_GAME_VERSION 0x800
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

RESULT Data_Mount(void)
{
    MUST(M_MountArchive(M_ARCHIVE_FILE, M_ARCHIVE_PRIORITY));
    return M_CheckMusic();
}
