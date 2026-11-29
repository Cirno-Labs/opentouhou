#include "th03/assets/music.h"

#include <string.h>

static const char *const m_Songs[MUSIC_COUNT] = {
    "op.m",    "select.m", "00mm.m",  "01mm.m", "02mm.m",  "03mm.m",  "04mm.m",
    "05mm.m",  "06mm.m",   "dec.m",   "07mm.m", "08mm.m",  "demo1.m", "demo2.m",
    "demo3.m", "demo4.m",  "demo5.m", "ed.m",   "score.m", "win.m",
};

RESULT MusicAssets_Load(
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
