#include "tests/test.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/gameplay.h"
#include "th03/gauge.h"
#include "th03/score.h"
#include "th03/screens/results.h"

#include "core/base/arena.h"

static void M_Begin(ARENA *const arena, SESSION *const session)
{
    Arena_Init(arena, "TH03 results", 1024 * 1024);
    Video_Init(Arena_Allocator(arena));
    Text_InitRam();
    Session_Init(session, &(SETTINGS) {});
    Session_BeginStory(session);
    Score_Begin(session);
    Gauge_Init((const uint8_t[2]) { 0, 1 });
    Results_Init();
}

TEST(rewards_sample_records_at_frame_one_and_finish_the_remainder)
{
    ARENA arena;
    SESSION session;
    M_Begin(&arena, &session);
    GAMEPLAY_ASSETS assets = {};
    for (uint16_t i = 0; i < 256; i++) {
        assets.gaiji[i].advance = 16;
    }
    Score_AddCombo(1, 10, 0);
    Results_Draw(assets.results, assets.gaiji, &session, 1, 0);
    Score_Commit(&session, 1);
    CHECK_EQ_INT(session.scores[1][0], 0);
    Results_Draw(assets.results, assets.gaiji, &session, 1, 1);
    Score_Commit(&session, 1);
    CHECK_EQ_INT(session.scores[1][0], 2);
    CHECK_EQ_INT(session.scores[1][1], 5);
    Score_AddCombo(1, 99, 0);
    for (uint16_t frame = 2; frame < 400; frame++) {
        Results_Draw(assets.results, assets.gaiji, &session, 1, frame);
    }
    Score_Commit(&session, 1);
    const uint8_t expected[8] = { 0, 0, 0, 0, 1, 0, 0, 0 };
    CHECK(memcmp(session.scores[1], expected, 8) == 0);
    Arena_Free(&arena);
}

TEST(final_stage_life_bonus_cannot_grant_an_extend)
{
    ARENA arena;
    SESSION session;
    M_Begin(&arena, &session);
    session.stage = 8;
    memset(session.scores[0], 9, 6);
    Score_Begin(&session);
    GAMEPLAY_ASSETS assets = {};
    for (uint16_t i = 0; i < 256; i++) {
        assets.gaiji[i].advance = 16;
    }
    for (uint16_t frame = 0; frame < 400; frame++) {
        Results_Draw(assets.results, assets.gaiji, &session, 0, frame);
        CHECK(!Score_Draw(&session, assets.gaiji));
    }
    Score_Commit(&session, 0);
    CHECK_EQ_INT(session.lives, 2);
    const uint8_t expected[8] = { 9, 9, 9, 9, 9, 1, 1, 0 };
    CHECK(memcmp(session.scores[0], expected, 8) == 0);
    Arena_Free(&arena);
}
