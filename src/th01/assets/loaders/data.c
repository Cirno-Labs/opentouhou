#include "th01/assets/loaders/data.h"

#include "pc98/zun/pf.h"

RESULT Data_MountArchive(VFS *const vfs)
{
    const char *name = "東方靈異.伝";
    if (!Vfs_Exists(vfs, name)) {
        name = "\x93\x8c\x95\xfb\xe8\xcb\x88\xd9.\x93\x60";
    }
    FAIL_IF(!Vfs_Exists(vfs, name), "Missing TH01 data archive: 東方靈異.伝");
    READER file;
    MUST(Vfs_Open(vfs, name, VFS_STREAM, &file));
    VFS_SOURCE *source;
    MUST(Pf_Open(&file, PF_TH01, name, &g_HeapAllocator, &source));
    Vfs_MountSource(vfs, "", source, 1);
    return OK;
}
