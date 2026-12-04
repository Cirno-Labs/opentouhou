#include "th02/scenes/music_room.h"

#include "tests/th02/fakes/fake.h"

void MusicRoom_Init(void)
{
    Fake_Called("MusicRoom_Init");
}

RESULT MusicRoom_Load(
    VFS *files, const FONTS_GLYPH_LOADER *font, const ALLOCATOR *allocator,
    MUSIC_ROOM_ASSETS *assets)
{
    Fake_Called("MusicRoom_Load");
    return OK;
}

static RESULT M_Begin(const SCENE from)
{
    Fake_Called("MusicRoom_Begin");
    return OK;
}

// Hands back to the title at once.
static void M_Update(void)
{
    Fake_Called("MusicRoom_Update");
    Scene_Request(SCENE_TITLE);
}

const SCENE_STRATEGY g_SceneMusicRoom = {
    .begin = M_Begin,
    .update = M_Update,
};
