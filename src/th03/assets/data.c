#include "th03/assets/data.h"

#include "pc98/zun/pf.h"

RESULT Data_MountArchives(VFS *const files)
{
    static const char *const names[] = { DATA_OPENING_ARCHIVE,
                                         DATA_BATTLE_ARCHIVE };
    VFS_SOURCE *sources[2] = {};
    RESULT result = OK;
    for (size_t i = 0; i < ARRAY_SIZE(names); i++) {
        READER reader;
        result = Vfs_Open(files, names[i], VFS_STREAM, &reader);
        if (!IS_OK(result)) {
            break;
        }
        result =
            Pf_Open(&reader, PF_TH03, names[i], &g_HeapAllocator, &sources[i]);
        if (!IS_OK(result)) {
            break;
        }
    }
    if (!IS_OK(result)) {
        for (size_t i = 0; i < ARRAY_SIZE(sources); i++) {
            if (sources[i] != nullptr) {
                sources[i]->funcs->close(sources[i]);
            }
        }
        return result;
    }
    for (size_t i = 0; i < ARRAY_SIZE(sources); i++) {
        Vfs_MountSource(files, "", sources[i], 10);
    }
    return OK;
}
