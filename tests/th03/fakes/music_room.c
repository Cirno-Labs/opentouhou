#include "th03/screens/music_room.h"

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

void MusicRoom_Begin(
    const MUSIC_ROOM_ASSETS *const assets, WAIT_CLOCK *const clock)
{
    Fake_Called("MusicRoom_Begin");
}

MUSIC_ROOM_EVENTS MusicRoom_Update(const INPUT_FRAME *const input)
{
    Fake_Called("MusicRoom_Update");
    return fake_Screens.music_room;
}
