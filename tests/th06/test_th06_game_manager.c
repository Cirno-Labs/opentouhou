#include "tests/test.h"
#include "th06/game_manager.h"
#include "th06/session.h"

TEST(add_rank_carries_hundredths_and_stops_at_max)
{
    GameManager_Reset(&g_GameManager);
    Session_Reset();
    Session_SetRank(10);
    SESSION session = *g_Session;
    session.rank.max = 12;
    Session_Restore(&session);
    Session_AddRank(150);
    CHECK_EQ_INT(g_Session->rank.value, 11);
    CHECK_EQ_INT(g_Session->rank.sub, 50);
    Session_AddRank(300);
    CHECK_EQ_INT(g_Session->rank.value, 12);
    CHECK_EQ_INT(g_Session->rank.sub, 50);
}

TEST(sub_rank_borrows_hundredths_and_stops_at_min)
{
    GameManager_Reset(&g_GameManager);
    Session_Reset();
    Session_SetRank(10);
    SESSION session = *g_Session;
    session.rank.min = 9;
    Session_Restore(&session);
    Session_SubRank(50);
    CHECK_EQ_INT(g_Session->rank.value, 9);
    CHECK_EQ_INT(g_Session->rank.sub, 50);
    Session_SubRank(250);
    CHECK_EQ_INT(g_Session->rank.value, 9);
    CHECK_EQ_INT(g_Session->rank.sub, 0);
}

TEST(extra_opens_with_a_normal_to_lunatic_clear_without_continues)
{
    GameManager_Reset(&g_GameManager);
    Session_Reset();
    CLEAR_RECORD *const clear = &g_GameManager.records.clears[3];
    clear->without_continues[0] = 99;
    clear->with_continues[2] = 99;
    CHECK(!GameManager_IsExtraUnlocked(1, 1));
    CHECK(!GameManager_IsAnyExtraUnlocked());
    for (int32_t difficulty = 1; difficulty <= 3; difficulty++) {
        *clear = (CLEAR_RECORD) {};
        clear->without_continues[difficulty] = 99;
        CHECK(GameManager_IsExtraUnlocked(1, 1));
        CHECK(!GameManager_IsExtraUnlocked(1, 0));
        CHECK(GameManager_IsAnyExtraUnlocked());
    }
    clear->without_continues[3] = 98;
    CHECK(!GameManager_IsExtraUnlocked(1, 1));
}
