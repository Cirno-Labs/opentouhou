#include "tests/test.h"
#include "tests/th01/th01_boss.h"
#include "th01/bosses/boss.h"
#include "th01/player.h"
#include "th01/settings.h"
#include "th01/stage.h"

static bool M_Cleared(void)
{
    return g_Stage->cleared;
}

TEST(loads_its_files_and_fails_without_one)
{
    Th01TestBoss_CheckLoad(BOSS_YUUGENMAGAN, "BOSS2.GRP");
}

TEST(orb_hits_defeat_yuugen_magan_on_every_difficulty)
{
    for (int32_t difficulty = DIFFICULTY_EASY; difficulty <= DIFFICULTY_LUNATIC;
         difficulty++) {
        TH01_TEST_BOSS fight;
        Th01TestBoss_Begin(&fight, BOSS_YUUGENMAGAN, difficulty);
        Th01TestBoss_Enter(&fight);
        CHECK_EQ_INT((*g_Boss)->hp, 16);
        const size_t used = fight.arena.used;
        Th01TestBoss_FightUntil(&fight, 40000, M_Cleared);
        CHECK(g_Stage->cleared);
        CHECK(g_Player->is_hit);
        CHECK_EQ_INT((*g_Boss)->hp, 0);
        CHECK(g_Stage->score > 0);
        CHECK_EQ_INT(fight.arena.used, used);
        Th01TestBoss_End(&fight);
    }
}

TEST(patterns_run_without_orb_hits_on_every_difficulty)
{
    for (int32_t difficulty = DIFFICULTY_EASY; difficulty <= DIFFICULTY_LUNATIC;
         difficulty++) {
        TH01_TEST_BOSS fight;
        Th01TestBoss_Begin(&fight, BOSS_YUUGENMAGAN, difficulty);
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
