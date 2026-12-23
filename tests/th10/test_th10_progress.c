#include "tests/test.h"
#include "th10/progress.h"

TEST(marking_an_ending_returns_whether_it_was_seen_before)
{
    Progress_Reset();
    CHECK(!Progress_MarkEnding(1, 2, false));
    CHECK(g_Progress->settings.bad_endings[1][2]);
    CHECK(!g_Progress->settings.cleared[1][2]);
    CHECK(!Progress_HasSeenGoodEnding());
    CHECK(Progress_MarkEnding(1, 2, false));
}

TEST(a_good_ending_clears_the_shot)
{
    Progress_Reset();
    CHECK(!Progress_MarkEnding(0, 1, true));
    CHECK(g_Progress->settings.cleared[0][1]);
    CHECK(!g_Progress->settings.bad_endings[0][1]);
    CHECK(Progress_HasSeenGoodEnding());
    CHECK(Progress_HasAnyClear());
    CHECK(!Progress_MarkEnding(1, 0, true));
}
