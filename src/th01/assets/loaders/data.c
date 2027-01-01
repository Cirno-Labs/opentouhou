#include "th01/assets/loaders/data.h"

#include "core/base/assert.h"
#include "pc98/zun/pf.h"

static const char *const m_Songs[MUSIC_SONG_COUNT] = {
    "ST0.MDT",   "ST1.MDT",     "ST2.MDT",      "ST3.MDT",    "ST4.MDT",
    "ST5.MDT",   "ST6.MDT",     "POSITIVE.MDT", "LEGEND.MDT", "KAMI.MDT",
    "KAMI2.MDT", "INIT.MDT",    "ALICE.MDT",    "TENSI.MDT",  "SYUGEN.MDT",
    "REIMU.MDT", "ZIPANGU.MDT", "IRIS.MDT",
};

RESULT Data_MountArchive(VFS *const files)
{
    const char *name = "東方靈異.伝";
    if (!Vfs_Exists(files, name)) {
        name = "\x93\x8c\x95\xfb\xe8\xcb\x88\xd9.\x93\x60";
    }
    FAIL_IF(!Vfs_Exists(files, name), "Missing TH01 data archive: 東方靈異.伝");
    READER file;
    MUST(Vfs_Open(files, name, VFS_STREAM, &file));
    VFS_SOURCE *source;
    MUST(Pf_Open(&file, PF_KEY_76, name, &g_HeapAllocator, &source));
    Vfs_MountSource(files, "", source, 1);
    return OK;
}

RESULT Data_LoadMusic(
    VFS *const files, const ALLOCATOR *const allocator, MUSIC_ASSETS *const out)
{
    for (int32_t i = 0; i < MUSIC_SONG_COUNT; i++) {
        READER reader;
        MUST(Vfs_Open(files, m_Songs[i], VFS_IN_MEMORY, &reader));
        const RESULT result =
            MdrvData_LoadSong(&reader, allocator, &out->songs[i]);
        Reader_Close(&reader);
        MUST(result);
    }
    return OK;
}

RESULT Data_LoadEffects(
    VFS *const files, const ALLOCATOR *const allocator, MDRV_EFFECTS *const out)
{
    READER reader;
    MUST(Vfs_Open(files, "ZIGOKU.MDE", VFS_IN_MEMORY, &reader));
    const RESULT result = MdrvData_LoadEffects(&reader, allocator, out);
    Reader_Close(&reader);
    return result;
}

const char *Data_GetMusicPath(const MUSIC_ID id)
{
    ASSERT(id >= 0 && id < MUSIC_SONG_COUNT);
    return m_Songs[id];
}
