#include "th02/scenes/music_room.h"

#include "tests/th02/fakes/fake.h"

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
