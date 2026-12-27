#include "th095/data.h"

#include "core/archive.h"
#include "core/base/memory.h"
#include "core/host.h"
#include "core/vfs.h"
#include "stg/archive/tha1.h"

#define M_VERSION_FILE "th095_0102a.ver"
#define M_ARCHIVE_FILE "th095.dat"
#define M_MUSIC_FILE "thbgm.dat"
#define M_ARCHIVE_PRIORITY 11

const char *const g_DataArchives[DATA_ARCHIVE_COUNT] = {
    M_ARCHIVE_FILE,
    M_MUSIC_FILE,
};

static const THA1_KEYS m_Keys = {
    .keys = {
        { 0x1b, 0x37, 0x40, 0x2800 },
        { 0x51, 0xe9, 0x40, 0x3000 },
        { 0xc1, 0x51, 0x80, 0x3200 },
        { 0x03, 0x19, 0x400, 0x7800 },
        { 0xab, 0xcd, 0x200, 0x2800 },
        { 0x12, 0x34, 0x80, 0x3200 },
        { 0x35, 0x97, 0x80, 0x2800 },
        { 0x99, 0x37, 0x400, 0x2000 },
    },
};

const ARCHIVE_FORMAT g_DataFormat = THA1_FORMAT(&m_Keys);

RESULT Data_Mount(void)
{
    READER file;
    MUST(Vfs_Open(Host_GetFiles(), M_ARCHIVE_FILE, VFS_STREAM, &file));
    ARCHIVE *archive;
    MUST(Archive_Open(&g_DataFormat, &file, &g_HeapAllocator, &archive));
    if (Archive_Find(archive, M_VERSION_FILE) == nullptr) {
        Archive_Close(archive);
        return FAIL("%s has no %s", M_ARCHIVE_FILE, M_VERSION_FILE);
    }
    Vfs_MountSource(
        Host_GetFiles(), "", Archive_ToSource(archive, ""), M_ARCHIVE_PRIORITY);
    return OK;
}
