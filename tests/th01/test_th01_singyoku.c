#include "tests/test.h"
#include "tests/th01/fakes/fake.h"
#include "tests/th01/fakes/scene.h"
#include "tests/th01/th01_boss.h"
#include "th01/bosses/boss.h"
#include "th01/player.h"
#include "th01/settings.h"
#include "th01/stage.h"

static bool M_RouteSelectOpened(void)
{
    return fake_Scene.event == SCENE_EVENT_OPEN_ROUTE_SELECT;
}

TEST(loads_its_files_and_fails_without_one)
{
    Th01TestBoss_CheckLoad(BOSS_SINGYOKU, "BOSS1_3.BOS");
}

TEST(orb_hits_defeat_singyoku_on_every_difficulty)
{
    for (int32_t difficulty = DIFFICULTY_EASY; difficulty <= DIFFICULTY_LUNATIC;
         difficulty++) {
        Fake_Reset();
        fake_Scene.event = FAKE_SCENE_NO_EVENT;
        TH01_TEST_BOSS fight;
        Th01TestBoss_Begin(&fight, BOSS_SINGYOKU, difficulty);
        Th01TestBoss_Enter(&fight);
        CHECK_EQ_INT((*g_Boss)->hp, 8);
        const size_t used = fight.arena.used;
        Th01TestBoss_FightUntil(&fight, 40000, M_RouteSelectOpened);
        CHECK(fake_Scene.event == SCENE_EVENT_OPEN_ROUTE_SELECT);
        CHECK_EQ_INT((*g_Boss)->hp, 0);
        CHECK(g_Stage->score > 0);
        CHECK(!g_Stage->cleared);
        CHECK(Th01TestBoss_Step(&fight, false));
        CHECK_EQ_INT(fight.arena.used, used);
        Th01TestBoss_End(&fight);
    }
}

TEST(patterns_run_without_orb_hits_on_every_difficulty)
{
    for (int32_t difficulty = DIFFICULTY_EASY; difficulty <= DIFFICULTY_LUNATIC;
         difficulty++) {
        TH01_TEST_BOSS fight;
        Th01TestBoss_Begin(&fight, BOSS_SINGYOKU, difficulty);
        Th01TestBoss_Enter(&fight);
        for (int32_t frame = 0; frame < 3000; frame++) {
            Th01TestBoss_Step(&fight, false);
        }
        CHECK((*g_Boss)->hp > 0);
        CHECK(!g_Stage->cleared && !g_Stage->game_cleared);
        CHECK_EQ_INT(g_Stage->score, 0);
        Th01TestBoss_End(&fight);
    }
}
