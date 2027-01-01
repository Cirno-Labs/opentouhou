#include "tests/th03/fakes/data.h"

#include "tests/th03/sound.h"
#include "th03/assets/loaders/data.h"

#include <string.h>

bool fake_DataFailure;

RESULT Data_MountArchives(VFS *const files)
{
    FAIL_IF(fake_DataFailure, "Invalid TH03 archive");
    return OK;
}

bool fake_MusicFailure;

RESULT Data_LoadMusic(
    VFS *const files, const ALLOCATOR *const allocator, MUSIC_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    FAIL_IF(fake_MusicFailure, "Invalid PMD song");
    return TestSound_Load(allocator, out);
}

RESULT Data_FindMusic(const char *const path, MUSIC_ID *const out)
{
    *out = 0;
    return OK;
}

const char *Data_GetMusicPath(const MUSIC_ID id)
{
    return "op.m";
}
