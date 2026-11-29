#include "tests/th03/fakes/music.h"

#include "th03/assets/music.h"

#include <string.h>

bool fake_MusicFailure;

RESULT MusicAssets_Load(
    VFS *const files, const ALLOCATOR *const allocator, MUSIC_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    FAIL_IF(fake_MusicFailure, "Invalid PMD song");
    return OK;
}
