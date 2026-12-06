#include "th02/scenes/bonus.h"

#include "tests/th02/fakes/fake.h"
#include "th02/gameplay.h"
#include "th02/program.h"
#include "th02/scenes/high_scores.h"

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
    if (g_Session->stage == STAGE_EXTRA) {
        HighScores_MarkClear(g_Session->shot_type, true, 0);
        Session_FinishStory();
    } else {
        Session_AdvanceStage();
        Gameplay_BeginStage(nullptr, nullptr, nullptr);
    }
    Scene_Notify(SCENE_EVENT_DONE);
}

const SCENE_STRATEGY g_SceneBonus = {
    .begin = M_Begin,
    .update = M_Update,
};
