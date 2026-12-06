#include "th02/scenes/music_room.h"

#include "tests/th02/fakes/fake.h"
#include "th02/assets/loaders/music_room.h"

#include <string.h>

RESULT MusicRoomAssets_Load(
    VFS *files, const FONTS_GLYPH_LOADER *font, const ALLOCATOR *allocator,
    MUSIC_ROOM_ASSETS *out)
{
    memset(out, 0, sizeof(*out));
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
    Scene_Notify(SCENE_EVENT_DONE);
}

const SCENE_STRATEGY g_SceneMusicRoom = {
    .begin = M_Begin,
    .update = M_Update,
};
