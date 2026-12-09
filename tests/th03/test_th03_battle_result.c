#include "tests/test.h"
#include "th03/battle_result.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/gameplay.h"
#include "th03/gauge.h"
#include "th03/score.h"

#include "core/base/arena.h"

static void M_Begin(ARENA *const arena)
{
    Arena_Create(arena, "TH03 results", 1024 * 1024);
    Video_Init(Arena_Allocator(arena));
    Text_InitRam();
    Settings_Set(&(const SETTINGS) {});
    Session_Init();
    Session_BeginStory();
    Score_Begin();
    Gauge_Init((const uint8_t[2]) { 0, 1 });
    BattleResult_Init();
}

TEST(rewards_sample_records_at_frame_one_and_finish_the_remainder)
{
    ARENA arena;
    M_Begin(&arena);
    GAMEPLAY_ASSETS assets = {};
    for (uint16_t i = 0; i < 256; i++) {
        assets.gaiji[i].advance = 16;
    }
    Score_AddCombo(1, 10, 0);
    BattleResult_Draw(assets.results, assets.gaiji, g_Session, 1, 0);
    Score_Commit(1);
    CHECK_EQ_INT(g_Session->scores[1][0], 0);
    BattleResult_Draw(assets.results, assets.gaiji, g_Session, 1, 1);
    Score_Commit(1);
    CHECK_EQ_INT(g_Session->scores[1][0], 2);
    CHECK_EQ_INT(g_Session->scores[1][1], 5);
    Score_AddCombo(1, 99, 0);
    for (uint16_t frame = 2; frame < 400; frame++) {
        BattleResult_Draw(assets.results, assets.gaiji, g_Session, 1, frame);
    }
    Score_Commit(1);
    const uint8_t expected[8] = { 0, 0, 0, 0, 1, 0, 0, 0 };
    CHECK(memcmp(g_Session->scores[1], expected, 8) == 0);
    Arena_Free(&arena);
}

TEST(final_stage_life_bonus_cannot_grant_an_extend)
{
    ARENA arena;
    M_Begin(&arena);
    for (uint8_t stage = 0; stage < 8; stage++) {
        Session_AdvanceStage();
    }
    Session_StoreScore(0, (const uint8_t[8]) { 9, 9, 9, 9, 9, 9 });
    Score_Begin();
    GAMEPLAY_ASSETS assets = {};
    for (uint16_t i = 0; i < 256; i++) {
        assets.gaiji[i].advance = 16;
    }
    for (uint16_t frame = 0; frame < 400; frame++) {
        BattleResult_Draw(assets.results, assets.gaiji, g_Session, 0, frame);
        CHECK(!Score_Draw(assets.gaiji));
    }
    Score_Commit(0);
    CHECK_EQ_INT(g_Session->lives, 2);
    const uint8_t expected[8] = { 9, 9, 9, 9, 9, 1, 1, 0 };
    CHECK(memcmp(g_Session->scores[0], expected, 8) == 0);
    Arena_Free(&arena);
}
