#include "tests/chain_probe.h"
#include "tests/test.h"
#include "th08/buttons.h"
#include "th08/scene.h"

#include "stg/chain.h"

TEST(register_adds_one_calc_that_runs_first)
{
    Chain_Init();
    CHECK(Result_Log(Scene_Register(), LOG_LEVEL_ERROR));
    const CHAIN_ELEM *const first = ChainProbe_GetCalc()->next;
    CHECK(first != nullptr);
    CHECK_EQ_INT(first->priority, 0);
    CHECK(first->next == nullptr);
    CHECK(ChainProbe_GetDraw()->next == nullptr);
    CHECK(!Scene_IsOpen(SCENE_PAUSE));
    Chain_Shutdown();
}

TEST(the_flow_starts_at_the_title)
{
    CHECK(g_SceneFlow.edges != nullptr);
    CHECK_EQ_INT(g_SceneFlow.scene_count, SCENE_COUNT);
    CHECK_EQ_INT(g_SceneFlow.first, SCENE_TITLE);
}
