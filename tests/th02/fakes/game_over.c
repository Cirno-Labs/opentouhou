#include "th02/scenes/game_over.h"

#include "tests/th02/fakes/fake.h"
#include "tests/th02/fakes/game_over.h"
#include "th02/game_manager.h"

// Set while the name entry runs, as the real scene keeps its state then.
static bool m_Registering;

// Acts on Fake_Return(GameOver_Update, result) as the real scene does.
static void M_Update(void)
{
    Fake_Called("GameOver_Update");
    switch (Fake_GetReturn("GameOver_Update", 0)) {
    case FAKE_GAME_OVER_NAME:
        Scene_Notify(SCENE_EVENT_ENTER_SCORE);
        break;
    case FAKE_GAME_OVER_RESUME:
        GameManager_EndCredit(true);
        Scene_Notify(SCENE_EVENT_DONE);
        break;
    case FAKE_GAME_OVER_EXIT:
        GameManager_EndCredit(false);
        Scene_Notify(SCENE_EVENT_ABORT_GAME);
        break;
    default:
        break;
    }
}

// Runs a frame at once back from the name entry, as the real scene does.
static RESULT M_Begin(const SCENE from)
{
    Fake_Called("GameOver_Begin");
    if (m_Registering) {
        m_Registering = false;
        M_Update();
    }
    return OK;
}

static void M_End(const SCENE next)
{
    m_Registering = next == SCENE_SCORE_ENTRY;
}

const SCENE_STRATEGY g_SceneGameOver = {
    .begin = M_Begin,
    .update = M_Update,
    .end = M_End,
};
