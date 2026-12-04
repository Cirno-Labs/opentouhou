#include "th02/scenes/game_over.h"

#include "tests/th02/fakes/fake.h"
#include "tests/th02/fakes/game_over.h"
#include "th02/game_manager.h"
#include "th02/program.h"

void GameOver_Init(void)
{
    Fake_Called("GameOver_Init");
}

// Set while the name entry runs, as the real scene keeps its state then.
static bool m_Registering;

// Acts on Fake_Return(GameOver_Update, result) as the real scene does.
static void M_Update(void)
{
    Fake_Called("GameOver_Update");
    switch (Fake_GetReturn("GameOver_Update", 0)) {
    case FAKE_GAME_OVER_NAME:
        Scene_Request(SCENE_SCORE_ENTRY);
        break;
    case FAKE_GAME_OVER_RESUME:
        GameManager_EndCredit(true);
        Scene_Pop();
        break;
    case FAKE_GAME_OVER_EXIT:
        GameManager_EndCredit(false);
        Scene_Request(SCENE_TITLE);
        break;
    default:
        break;
    }
}

// Runs a frame at once back from the name entry, as the real scene does.
static RESULT M_Begin(const SCENE from)
{
    Fake_Called("GameOver_Begin");
    g_Program.run.game_over = true;
    if (m_Registering) {
        m_Registering = false;
        M_Update();
    }
    return OK;
}

static void M_End(const SCENE next)
{
    g_Program.run.game_over = false;
    m_Registering = next == SCENE_SCORE_ENTRY;
}

const SCENE_STRATEGY g_SceneGameOver = {
    .begin = M_Begin,
    .update = M_Update,
    .end = M_End,
};
