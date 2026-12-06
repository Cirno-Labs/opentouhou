#include "th03/scenes/stage_intro.h"

#include "tests/th03/fakes/fake.h"
#include "th03/assets/loaders/stage_intro.h"

#include <string.h>

RESULT StageIntroAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, STAGE_INTRO_ASSETS *const out)
{
    Fake_Called("StageIntroAssets_Load");
    memset(out, 0, sizeof(*out));
    return OK;
}

static RESULT M_Begin(const SCENE from)
{
    Fake_Called("StageIntro_Begin");
    return OK;
}

static void M_Update(void)
{
    Fake_Called("StageIntro_Update");
}

const SCENE_STRATEGY g_SceneStageIntro = {
    .begin = M_Begin,
    .update = M_Update,
};

uint8_t StageIntro_GetEnemy(void)
{
    Fake_Called("StageIntro_GetEnemy");
    return 0;
}
