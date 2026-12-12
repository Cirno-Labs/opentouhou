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

// Returns the scene that event switches the bottom scene from to, or
// SCENE_NONE when it has no such edge.
static SCENE M_SwitchOn(const SCENE from, const SCENE_EVENT event)
{
    const SCENE_EDGES *const block = &g_SceneFlow.edges[from];
    for (size_t i = 0; i < block->count; i++) {
        if (block->edges[i].on == event) {
            return block->edges[i].switch_to;
        }
    }
    return SCENE_NONE;
}

TEST(a_finished_game_goes_to_the_name_entry_and_the_scores_to_the_title)
{
    const SCENE entry = SCENE_SCORE_ENTRY;
    CHECK_EQ_INT(M_SwitchOn(SCENE_GAMEPLAY, SCENE_EVENT_ENTER_SCORE), entry);
    CHECK_EQ_INT(
        M_SwitchOn(SCENE_TITLE, SCENE_EVENT_OPEN_SCORES), SCENE_SCORE_BROWSE);
    CHECK_EQ_INT(M_SwitchOn(entry, SCENE_EVENT_DONE), SCENE_TITLE);
    CHECK_EQ_INT(M_SwitchOn(SCENE_SCORE_BROWSE, SCENE_EVENT_DONE), SCENE_TITLE);
}

TEST(a_clear_goes_through_the_ending_to_the_name_entry)
{
    const SCENE ending = SCENE_ENDING;
    CHECK_EQ_INT(M_SwitchOn(SCENE_GAMEPLAY, SCENE_EVENT_GAME_CLEAR), ending);
    CHECK_EQ_INT(M_SwitchOn(SCENE_TITLE, SCENE_EVENT_OPEN_ENDING), ending);
    CHECK_EQ_INT(
        M_SwitchOn(ending, SCENE_EVENT_ENTER_SCORE), SCENE_SCORE_ENTRY);
}
