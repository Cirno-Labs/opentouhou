#include "th02/assets/archive.h"

#include "pc98/zun/pf.h"

RESULT Archive_Mount(VFS *const files)
{
    READER reader;
    MUST(Vfs_Open(files, "東方封魔.録", VFS_STREAM, &reader));
    VFS_SOURCE *source;
    MUST(Pf_Open(&reader, PF_KEY_12, "東方封魔.録", &g_HeapAllocator, &source));
    Vfs_MountSource(files, "", source, 10);
    return OK;
}
