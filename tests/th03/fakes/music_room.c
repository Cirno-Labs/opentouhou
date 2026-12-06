#include "th03/scenes/music_room.h"

#include "tests/th03/fakes/fake.h"
#include "th03/assets/loaders/music_room.h"

#include <string.h>

RESULT MusicRoomAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, MUSIC_ROOM_ASSETS *const out)
{
    Fake_Called("MusicRoomAssets_Load");
    memset(out, 0, sizeof(*out));
    return OK;
}

void MusicRoom_Init(void)
{
    Fake_Called("MusicRoom_Init");
}

static RESULT M_Begin(const SCENE from)
{
    Fake_Called("MusicRoom_Begin");
    return OK;
}

static void M_Update(void)
{
    Fake_Called("MusicRoom_Update");
}

const SCENE_STRATEGY g_SceneMusicRoom = {
    .begin = M_Begin,
    .update = M_Update,
};
