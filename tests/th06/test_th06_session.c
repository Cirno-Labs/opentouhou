#include "tests/test.h"
#include "th06/game_time.h"
#include "th06/playfield.h"
#include "th06/session.h"

TEST(add_rank_carries_hundredths_and_stops_at_max)
{
    GameTime_Freeze(false);
    Playfield_Reset();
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
    GameTime_Freeze(false);
    Playfield_Reset();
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
