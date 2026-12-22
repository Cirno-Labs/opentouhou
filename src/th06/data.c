#include "th06/data.h"

#include "core/archive.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "core/host.h"
#include "core/vfs.h"
#include "stg/archive/pbg3.h"

#include <string.h>

const char *const g_DataArchives[DATA_ARCHIVE_COUNT] = {
    "紅魔郷IN.DAT", "紅魔郷MD.DAT", "紅魔郷ST.DAT",
    "紅魔郷TL.DAT", "紅魔郷CM.DAT", "紅魔郷ED.DAT",
};

static RESULT M_MountArchive(const char *const name, const int32_t priority)
{
    READER file;
    MUST(Vfs_Open(Host_GetFiles(), name, VFS_STREAM, &file));
    ARCHIVE *archive;
    MUST(Archive_Open(&g_Pbg3Format, &file, &g_HeapAllocator, &archive));
    if (Archive_Find(archive, "ver0102.dat") == nullptr) {
        Archive_Close(archive);
        return FAIL("%s has no ver0102.dat", name);
    }
    Vfs_MountSource(
        Host_GetFiles(), "", Archive_ToSource(archive, ""), priority);
    return OK;
}

RESULT Data_Mount(void)
{
    // All six archives mount at once: only ver0102.dat appears in more
    // than one of them, so a game file never needs a specific archive.
    for (size_t i = 0; i < ARRAY_SIZE(g_DataArchives); i++) {
        MUST(M_MountArchive(g_DataArchives[i], (int32_t)(16 - i)));
    }
    return OK;
}
