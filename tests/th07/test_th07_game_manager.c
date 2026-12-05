#include "tests/random_reference.h"
#include "tests/test.h"
#include "tests/th07/fakes/fake.h"
#include "th07/game_manager.h"
#include "th07/gui.h"
#include "th07/player.h"
#include "th07/playfield.h"
#include "th07/session.h"

#include "stg/random.h"

#include <string.h>

#define M_CHERRY_OFFSET 54321

static void M_Setup(void)
{
    GameManager_Reset(&g_GameManager);
    Session_Reset();
    memset(&g_Player, 0, sizeof(g_Player));
    memset(&fake_Gui, 0, sizeof(fake_Gui));
    memset(&fake_Player, 0, sizeof(fake_Player));
}

TEST(create_zeroes_and_sets_the_starting_values)
{
    Session_SetLives(3.0f);
    g_GameManager.mode.demo_index = 0;
    GameManager_Reset(&g_GameManager);
    Session_Reset();
    CHECK(g_Session->player.lives == 0.0f);
    CHECK(g_Playfield->area.x == 32.0f);
    CHECK_EQ_INT(g_GameManager.mode.demo_index, 2);
    CHECK_EQ_INT(g_GameManager.mode.replay_fps, 60);
    CHECK(g_GameManager.mode.phantasm_was_open);
}

TEST(score_counts_tens_and_drops_the_remainder)
{
    M_Setup();
    Session_AddScore(1239);
    CHECK_EQ_INT(g_Session->score.value, 123);
    Session_AddScore(-15);
    CHECK_EQ_INT(g_Session->score.value, 122);
}

TEST(each_add_takes_two_checksum_numbers)
{
    void (*const adds[])(int32_t) = {
        Session_AddLives,  Session_AddBombs,     Session_AddPower,
        Session_AddDeaths, Session_AddBombsUsed,
    };
    for (size_t i = 0; i < sizeof(adds) / sizeof(adds[0]); i++) {
        M_Setup();
        Random_SetSeed(0x1234);
        RANDOM expected = *g_Random;
        RandomReference_U32InRange(&expected, 100000);
        RandomReference_U32InRange(&expected, 100000);
        adds[i](3);
        CHECK_EQ_INT(g_Random->seed, expected.seed);
        CHECK_EQ_INT(g_Random->generated, 4);
    }
    M_Setup();
    Session_AddLives(2);
    Session_AddBombs(-1);
    Session_AddPower(16);
    Session_AddDeaths(1);
    Session_AddBombsUsed(1);
    CHECK(g_Session->player.lives == 2.0f);
    CHECK(g_Session->player.bombs == -1.0f);
    CHECK(g_Session->player.power == 16.0f);
    CHECK(g_Session->stats.deaths == 1.0f);
    CHECK(g_Session->stats.bombs_used == 1.0f);
}

TEST(rank_moves_in_hundredths_within_its_bounds)
{
    M_Setup();
    Session_SetRank(16);
    SESSION session = *g_Session;
    session.rank.min = 10;
    session.rank.max = 18;
    Session_Restore(&session);
    Session_AddRank(250);
    CHECK_EQ_INT(g_Session->rank.value, 18);
    CHECK_EQ_INT(g_Session->rank.sub, 50);
    Session_AddRank(500);
    CHECK_EQ_INT(g_Session->rank.value, 18);
    Session_SubRank(160);
    CHECK_EQ_INT(g_Session->rank.value, 16);
    CHECK_EQ_INT(g_Session->rank.sub, 90);
    Session_SubRank(2000);
    CHECK_EQ_INT(g_Session->rank.value, 10);
}

// Starts the cherry counters at the offset that a new game draws.
static void M_SetUpCherry(const int32_t max)
{
    SESSION session = *g_Session;
    session.cherry.offset = M_CHERRY_OFFSET;
    session.cherry.value = M_CHERRY_OFFSET;
    session.cherry.max = M_CHERRY_OFFSET + max;
    session.cherry.plus = M_CHERRY_OFFSET;
    Session_Restore(&session);
}

TEST(cherry_max_rises_up_to_its_limit)
{
    M_Setup();
    M_SetUpCherry(9999000);
    Session_RaiseCherryMax(980);
    CHECK_EQ_INT(g_Session->cherry.max, M_CHERRY_OFFSET + 9999980);
    Session_RaiseCherryMax(10);
    CHECK_EQ_INT(g_Session->cherry.max, M_CHERRY_OFFSET + 9999990);
    Session_RaiseCherryMax(10000);
    CHECK_EQ_INT(g_Session->cherry.max, M_CHERRY_OFFSET + 9999990);
}

TEST(cherry_falls_down_to_its_offset)
{
    M_Setup();
    M_SetUpCherry(1000);
    SESSION session = *g_Session;
    session.cherry.value += 500;
    Session_Restore(&session);
    Session_SubCherry(500);
    CHECK_EQ_INT(g_Session->cherry.value, M_CHERRY_OFFSET);
    session = *g_Session;
    session.cherry.value += 500;
    Session_Restore(&session);
    Session_SubCherry(501);
    CHECK_EQ_INT(g_Session->cherry.value, M_CHERRY_OFFSET);
    session = *g_Session;
    session.cherry.value += 500;
    Session_Restore(&session);
    Session_SubCherry(100);
    CHECK_EQ_INT(g_Session->cherry.value, M_CHERRY_OFFSET + 400);
}
