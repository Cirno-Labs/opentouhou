#include "th05/assets/loaders/data.h"

#include "pc98/zun/pf.h"

typedef struct {
    const char *path;
    const char *prefix;
} ARCHIVE_BANK;

static const ARCHIVE_BANK m_Banks[] = {
    { DATA_OPENING_ARCHIVE, DATA_OPENING_PREFIX },
    { DATA_GAME_ARCHIVE, DATA_GAME_PREFIX },
    { DATA_MUSIC_ARCHIVE, DATA_MUSIC_PREFIX },
};

RESULT Data_MountArchives(VFS *const files)
{
    VFS_SOURCE *sources[ARRAY_SIZE(m_Banks)] = {};
    RESULT result = OK;
    for (size_t i = 0; i < ARRAY_SIZE(m_Banks); i++) {
        READER reader;
        result = Vfs_Open(files, m_Banks[i].path, VFS_STREAM, &reader);
        if (!IS_OK(result)) {
            break;
        }
        result = Pf_Open(
            &reader, PF_KEY_ROLLING, m_Banks[i].path, &g_HeapAllocator,
            &sources[i]);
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
        Vfs_MountSource(files, m_Banks[i].prefix, sources[i], 10);
    }
    return OK;
}
