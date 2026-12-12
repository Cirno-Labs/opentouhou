#include "tests/test.h"
#include "tests/th08/fakes/fake.h"
#include "tests/th08/th08_play_setup.h"
#include "th08/scene.h"
#include "th08/session.h"

#define M_SHOOT 0x1
#define M_UP 0x10

// Runs the game until the player has no life left.
static void M_LoseLastLife(void)
{
    Th08Play_Run(1);
    Session_SetOutOfLives(true);
    Th08Play_Run(1);
}

TEST(a_continue_restores_the_lives_and_moves_the_night_on)
{
    Th08Play_SetUp();
    M_LoseLastLife();
    CHECK(Scene_IsOpen(SCENE_GAME_OVER));
    Th08Play_Run(30);
    Th08Play_Press(M_UP);
    Th08Play_Run(4);
    Th08Play_Press(M_SHOOT);
    Th08Play_Run(88);
    CHECK(Scene_IsOpen(SCENE_GAME_OVER));
    CHECK_EQ_INT(g_Session->night.clock, 1);
    Th08Play_Run(2);
    CHECK(!Scene_IsOpen(SCENE_GAME_OVER));
    CHECK(!g_Session->run.out_of_lives);
    CHECK_EQ_INT(g_Session->stats.continues_used, 1);
    CHECK_EQ_INT((int32_t)g_Session->player.lives, g_Session->run.start_lives);
    CHECK(g_Session->run.playing);
    Th08Play_TearDown();
}

TEST(no_leaves_the_game)
{
    Th08Play_SetUp();
    M_LoseLastLife();
    Th08Play_Run(30);
    Th08Play_Press(M_SHOOT);
    Th08Play_Run(21);
    CHECK(!Scene_IsOpen(SCENE_GAMEPLAY));
    Th08Play_TearDown();
}

TEST(a_practice_and_the_eleventh_step_of_the_night_leave_at_once)
{
    for (int32_t i = 0; i < 2; i++) {
        Th08Play_SetUp();
        Session_SetPractice(i == 0);
        Th08Play_Run(1);
        if (i == 1) {
            Session_AddClock(11);
        }
        Session_SetOutOfLives(true);
        Th08Play_Run(1);
        Th08Play_Run(1);
        CHECK(!Scene_IsOpen(SCENE_GAMEPLAY));
        Th08Play_TearDown();
    }
}

TEST(yes_plays_a_missed_card_again)
{
    Th08Play_SetUp();
    Session_SetPractice(true);
    Session_SetSpellCardPractice(true);
    Session_SetPracticeSpellCard(20);
    M_LoseLastLife();
    Th08Play_Run(4);
    Th08Play_Press(M_SHOOT);
    CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
    CHECK(!Scene_IsOpen(SCENE_GAME_OVER));
    CHECK(g_Session->run.retried);
    CHECK_EQ_INT(fake_Gui.loading_bar_starts, 1);
    Th08Play_TearDown();
}
