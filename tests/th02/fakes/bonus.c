#include "th02/scenes/bonus.h"

#include "tests/th02/fakes/fake.h"
#include "th02/game_manager.h"
#include "th02/program.h"

void Bonus_Init(void)
{
    Fake_Called("Bonus_Init");
}

static RESULT M_Begin(const SCENE from)
{
    Fake_Called("Bonus_Begin");
    return OK;
}

// Pops once Fake_Return(Bonus_Update, 1): Extra into the ending with its
// clear recorded, a stage into the next.
static void M_Update(void)
{
    Fake_Called("Bonus_Update");
    if (Fake_GetReturn("Bonus_Update", 0) == 0) {
        return;
    }
    SESSION *const session = &g_Program.run.session;
    if (session->stage == STAGE_EXTRA) {
        g_Program.run.save_scores = true;
        session->stage = STAGE_ENDING;
    } else {
        session->stage++;
        GameManager_BeginStage(nullptr, nullptr, nullptr);
    }
    Scene_Pop();
}

const SCENE_STRATEGY g_SceneBonus = {
    .begin = M_Begin,
    .update = M_Update,
};
