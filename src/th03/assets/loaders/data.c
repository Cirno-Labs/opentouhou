#include "th03/assets/loaders/data.h"

#include "core/base/assert.h"
#include "core/base/string.h"
#include "pc98/zun/pf.h"

#include <string.h>

static const char *const m_Songs[MUSIC_COUNT] = {
    "op.m",    "select.m", "00mm.m",  "01mm.m", "02mm.m",  "03mm.m",  "04mm.m",
    "05mm.m",  "06mm.m",   "dec.m",   "07mm.m", "08mm.m",  "demo1.m", "demo2.m",
    "demo3.m", "demo4.m",  "demo5.m", "ed.m",   "score.m", "win.m",   "over.m",
};

static const char *const m_ArchiveNames[] = {
    DATA_OPENING_ARCHIVE,
    DATA_BATTLE_ARCHIVE,
};

RESULT Data_MountArchives(VFS *const files)
{
    VFS_SOURCE *sources[2] = {};
    RESULT result = OK;
    for (size_t i = 0; i < ARRAY_SIZE(m_ArchiveNames); i++) {
        READER reader;
        result = Vfs_Open(files, m_ArchiveNames[i], VFS_STREAM, &reader);
        if (!IS_OK(result)) {
            break;
        }
        result = Pf_Open(
            &reader, PF_KEY_ROLLING, m_ArchiveNames[i], &g_HeapAllocator,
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
        Vfs_MountSource(files, "", sources[i], 10);
    }
    return OK;
}

RESULT Data_LoadMusic(
    VFS *const files, const ALLOCATOR *const allocator, MUSIC_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    for (size_t i = 0; i < MUSIC_COUNT; i++) {
        READER reader;
        MUST(Vfs_Open(files, m_Songs[i], VFS_IN_MEMORY, &reader));
        const RESULT result =
            PmdData_LoadSong(&reader, allocator, &out->songs[i]);
        Reader_Close(&reader);
        MUST(result, "%s", m_Songs[i]);
    }
    READER reader;
    MUST(Vfs_Open(files, "yume.efc", VFS_IN_MEMORY, &reader));
    const RESULT result =
        PmdData_LoadEffects(&reader, allocator, &out->effects);
    Reader_Close(&reader);
    return Result_Prefix(result, "yume.efc");
}

RESULT Data_FindMusic(const char *const path, MUSIC_ID *const out)
{
    for (size_t id = 0; id < MUSIC_COUNT; id++) {
        if (Str_EqualIgnoreCase(path, m_Songs[id])) {
            *out = (MUSIC_ID)id;
            return OK;
        }
    }
    return FAIL("Unknown TH03 music: %s", path);
}

const char *Data_GetMusicPath(const MUSIC_ID id)
{
    ASSERT(id >= 0 && id < MUSIC_COUNT);
    return m_Songs[id];
}
