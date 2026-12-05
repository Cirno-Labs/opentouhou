#include "th03/scenes/music_room.h"

#include "tests/th03/fakes/fake.h"

#include <string.h>

RESULT MusicRoom_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, MUSIC_ROOM_ASSETS *const out)
{
    Fake_Called("MusicRoom_Load");
    memset(out, 0, sizeof(*out));
    return OK;
}

void MusicRoom_Init(void)
{
    Fake_Called("MusicRoom_Init");
}
