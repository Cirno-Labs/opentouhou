#include "tests/random_reference.h"
#include "tests/test.h"
#include "th08/session.h"

#include "stg/random.h"

// Starts a session of the shot type on the stage and difficulty.
static void M_Setup(
    const uint8_t shot_type, const int32_t stage, const int32_t difficulty)
{
    Session_Reset();
    Session_SetCharacter(shot_type);
    Session_SetStage(stage);
    Session_SetDifficulty(difficulty);
}

// Checks that the call drew the two random numbers of a checksum update.
static void M_CheckTwoDraws(const RANDOM_STATE *const before)
{
    RANDOM_STATE expected = *before;
    RandomReference_U32InRange(&expected, 100000);
    RandomReference_U32InRange(&expected, 100000);
    CHECK_EQ_INT(g_Random->seed, expected.seed);
    CHECK_EQ_INT(g_Random->generated, before->generated + 4);
}

TEST(score_counts_tens_and_drops_the_remainder)
{
    M_Setup(SHOT_TYPE_BARRIER_TEAM, STAGE_1, DIFFICULTY_NORMAL);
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
        M_Setup(SHOT_TYPE_BARRIER_TEAM, STAGE_1, DIFFICULTY_NORMAL);
        Random_Seed(0x1234);
        const RANDOM_STATE before = *g_Random;
        adds[i](3);
        M_CheckTwoDraws(&before);
    }
    M_Setup(SHOT_TYPE_BARRIER_TEAM, STAGE_1, DIFFICULTY_NORMAL);
    Session_AddDeaths(1);
    Session_AddBombsUsed(2);
    Session_ResetStageStats();
    Session_AddDeaths(1);
    CHECK(g_Session->stats.deaths == 2.0f);
    CHECK(g_Session->stats.stage_deaths == 1.0f);
    CHECK(g_Session->stats.bombs_used == 2.0f);
    CHECK(g_Session->stats.stage_bombs_used == 0.0f);
}

TEST(a_stage_start_clears_what_the_last_fight_left)
{
    M_Setup(SHOT_TYPE_BARRIER_TEAM, STAGE_EXTRA, DIFFICULTY_EXTRA);
    Session_SetBoss(true);
    Session_SetBomb(true);
    Session_SetDeathbombFreeze(true);
    Session_SetFrozen(true);
    Session_SetLastSpell(SESSION_LAST_SPELL_RUNNING);
    Session_SetBossHitAnywhere(true);
    Session_StartStage();
    CHECK(!g_Session->fight.boss);
    CHECK(!g_Session->fight.bomb);
    CHECK(!g_Session->fight.deathbomb_freeze);
    CHECK(!g_Session->fight.frozen);
    CHECK_EQ_INT(g_Session->fight.last_spell, SESSION_LAST_SPELL_NONE);
    CHECK(!g_Session->fight.boss_hit_anywhere);
}

TEST(rank_starts_by_difficulty_and_moves_within_its_bounds)
{
    M_Setup(SHOT_TYPE_BARRIER_TEAM, STAGE_1, DIFFICULTY_HARD);
    Session_ResetRank();
    CHECK_EQ_INT(g_Session->rank.value, 8);
    CHECK_EQ_INT(g_Session->rank.min, 8);
    CHECK_EQ_INT(g_Session->rank.max, 12);
    Session_AddRank(350);
    CHECK_EQ_INT(g_Session->rank.value, 11);
    CHECK_EQ_INT(g_Session->rank.sub, 50);
    Session_AddRank(500);
    CHECK_EQ_INT(g_Session->rank.value, 12);
    Session_SubRank(2000);
    CHECK_EQ_INT(g_Session->rank.value, 8);
}

TEST(gauge_stays_within_its_bounds)
{
    M_Setup(SHOT_TYPE_BARRIER_TEAM, STAGE_1, DIFFICULTY_NORMAL);
    Session_SetUpGauge();
    Session_AddGauge(9900, false);
    CHECK_EQ_INT(g_Session->gauge.value, 9900);
    Session_AddGauge(200, false);
    CHECK_EQ_INT(g_Session->gauge.value, 10000);
    Session_AddGauge(-25000, false);
    CHECK_EQ_INT(g_Session->gauge.value, -10000);
    // The sum wraps to 16 bits first: 10000 + 30000 turns negative.
    Session_SetGauge(10000);
    Session_AddGauge(30000, false);
    CHECK_EQ_INT(g_Session->gauge.value, -10000);
}

TEST(gauge_holds_during_a_bomb_unless_forced)
{
    M_Setup(SHOT_TYPE_BARRIER_TEAM, STAGE_1, DIFFICULTY_NORMAL);
    Session_SetUpGauge();
    Session_SetBomb(true);
    Session_AddGauge(500, false);
    CHECK_EQ_INT(g_Session->gauge.value, 0);
    Session_AddGauge(500, true);
    CHECK_EQ_INT(g_Session->gauge.value, 500);
    Session_SetBomb(false);
    Session_AddGauge(500, false);
    CHECK_EQ_INT(g_Session->gauge.value, 1000);
}

TEST(gauge_bounds_follow_the_shot_type)
{
    static const struct {
        uint8_t shot_type;
        int16_t min;
        int16_t max;
        int16_t low2;
        int16_t high2;
    } cases[] = {
        { SHOT_TYPE_MAGIC_TEAM, -10000, 10000, -2000, 2000 },
        { SHOT_TYPE_GHOST_TEAM, -5000, 10000, -2000, 2000 },
        { SHOT_TYPE_YOUMU, -5000, 5000, -2000, 2000 },
        { SHOT_TYPE_REIMU, -10000, 2000, -2000, 2001 },
        { SHOT_TYPE_YUYUKO, -2000, 10000, -2001, 2000 },
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        M_Setup(cases[i].shot_type, STAGE_1, DIFFICULTY_NORMAL);
        Session_SetUpGauge();
        CHECK_EQ_INT(g_Session->gauge.min, cases[i].min);
        CHECK_EQ_INT(g_Session->gauge.max, cases[i].max);
        CHECK_EQ_INT(g_Session->gauge.low2, cases[i].low2);
        CHECK_EQ_INT(g_Session->gauge.high2, cases[i].high2);
    }
}

TEST(gauge_zones_include_their_edges)
{
    M_Setup(SHOT_TYPE_BARRIER_TEAM, STAGE_1, DIFFICULTY_NORMAL);
    Session_SetUpGauge();
    Session_SetGauge(-8000);
    CHECK(Session_IsGaugeAt(SESSION_GAUGE_LOW1));
    CHECK(Session_IsGaugeAt(SESSION_GAUGE_LOW2));
    CHECK(!Session_IsGaugeAt(SESSION_GAUGE_HIGH2));
    Session_SetGauge(-7999);
    CHECK(!Session_IsGaugeAt(SESSION_GAUGE_LOW1));
    Session_SetGauge(2000);
    CHECK(Session_IsGaugeAt(SESSION_GAUGE_HIGH2));
    CHECK(!Session_IsGaugeAt(SESSION_GAUGE_HIGH1));
    Session_SetGauge(8000);
    CHECK(Session_IsGaugeAt(SESSION_GAUGE_HIGH1));
}

TEST(solo_shot_types_are_human_or_youkai)
{
    for (uint8_t shot_type = 0; shot_type < SHOT_TYPE_COUNT; shot_type++) {
        M_Setup(shot_type, STAGE_1, DIFFICULTY_NORMAL);
        const bool solo = shot_type >= SHOT_TYPE_REIMU;
        CHECK(Session_IsSoloHuman() == (solo && shot_type % 2 == 0));
        CHECK(Session_IsSoloYoukai() == (solo && shot_type % 2 == 1));
    }
}

TEST(time_orbs_raise_the_point_value_by_pairs)
{
    M_Setup(SHOT_TYPE_BARRIER_TEAM, STAGE_1, DIFFICULTY_NORMAL);
    Random_Seed(0x4321);
    RANDOM_STATE before = *g_Random;
    Session_AddTimeOrbs(3);
    M_CheckTwoDraws(&before);
    CHECK_EQ_INT(g_Session->night.time_orbs, 3);
    // Collected is odd, so the odd orb counts: (3 + 1) / 2 * 10.
    CHECK_EQ_INT(g_Session->player.max_point_value, 20);
    Session_AddTimeOrbs(3);
    // Collected is even: 3 / 2 * 10.
    CHECK_EQ_INT(g_Session->player.max_point_value, 30);
    Session_AddTimeOrbs(-4);
    CHECK_EQ_INT(g_Session->night.time_orbs, 2);
    CHECK_EQ_INT(g_Session->night.time_orbs_collected, 2);
    CHECK_EQ_INT(g_Session->player.max_point_value, 30);
    before = *g_Random;
    Session_AddTimeOrbs(-5);
    CHECK_EQ_INT(g_Session->night.time_orbs, 0);
    CHECK_EQ_INT(g_Session->night.time_orbs_collected, 2);
    CHECK_EQ_INT(g_Random->generated, before.generated);
}

TEST(stage_start_sets_the_time_orb_quota)
{
    static const int32_t quotas[STAGE_COUNT][4] = {
        { 2000, 2500, 2700, 3000 },
        { 6500, 7200, 7200, 7200 },
        { 7500, 8500, 8800, 8800 },
        { 9999, 9999, 9999, 9999 },
        { 7500, 8500, 8500, 8500 },
        { 9999, 9999, 9999, 9999 },
        { 0, 0, 0, 0 },
        { 0, 0, 0, 0 },
        { 0, 0, 0, 0 },
    };
    for (int32_t stage = 0; stage < STAGE_COUNT; stage++) {
        for (int32_t difficulty = 0; difficulty < 4; difficulty++) {
            M_Setup(SHOT_TYPE_BARRIER_TEAM, stage, difficulty);
            Session_StartStage();
            CHECK_EQ_INT(
                g_Session->night.time_orbs_needed, quotas[stage][difficulty]);
        }
    }
    M_Setup(SHOT_TYPE_BARRIER_TEAM, STAGE_EXTRA, DIFFICULTY_EXTRA);
    Session_StartStage();
    CHECK_EQ_INT(g_Session->night.time_orbs_needed, 10);
    M_Setup(SHOT_TYPE_BARRIER_TEAM, STAGE_2, DIFFICULTY_NORMAL);
    Session_SetSpellCardPractice(true);
    Session_SetPracticeSpellCard(12);
    Session_StartStage();
    CHECK_EQ_INT(g_Session->night.time_orbs_needed, 0);
}

TEST(stage_start_ends_a_captured_last_spell)
{
    M_Setup(SHOT_TYPE_BARRIER_TEAM, STAGE_2, DIFFICULTY_HARD);
    Session_SetLastSpell(SESSION_LAST_SPELL_CAPTURED);
    Session_SetBossHitAnywhere(true);
    Session_StartStage();
    CHECK_EQ_INT(g_Session->fight.last_spell, SESSION_LAST_SPELL_NONE);
    CHECK(!g_Session->fight.boss_hit_anywhere);
}

TEST(clock_step_follows_the_stage_and_the_quota)
{
    for (int32_t stage = 0; stage < STAGE_COUNT; stage++) {
        M_Setup(SHOT_TYPE_BARRIER_TEAM, stage, DIFFICULTY_NORMAL);
        Session_StartStage();
        int32_t met = 4;
        int32_t short_by_one = 4;
        if (stage <= STAGE_5) {
            met = 1;
            short_by_one = 2;
        } else if (stage <= STAGE_6B) {
            met = 0;
            short_by_one = 0;
        }
        SESSION session = *g_Session;
        session.night.time_orbs = session.night.time_orbs_needed;
        Session_Restore(&session);
        CHECK_EQ_INT(Session_GetClockStep(), met);
        session.night.time_orbs--;
        Session_Restore(&session);
        CHECK_EQ_INT(Session_GetClockStep(), short_by_one);
    }
    M_Setup(SHOT_TYPE_BARRIER_TEAM, STAGE_1, DIFFICULTY_NORMAL);
    Session_AddClock(2);
    Session_AddClock(1);
    CHECK_EQ_INT(g_Session->night.clock, 3);
}

TEST(advance_stage_follows_the_routes)
{
    static const struct {
        int32_t from;
        uint8_t shot_type;
        uint8_t clear_level;
        int32_t to;
    } cases[] = {
        { STAGE_1, SHOT_TYPE_BARRIER_TEAM, 0, STAGE_2 },
        { STAGE_2, SHOT_TYPE_BARRIER_TEAM, 0, STAGE_3 },
        { STAGE_3, SHOT_TYPE_BARRIER_TEAM, 0, STAGE_4B },
        { STAGE_3, SHOT_TYPE_MAGIC_TEAM, 0, STAGE_4A },
        { STAGE_3, SHOT_TYPE_SCARLET_TEAM, 0, STAGE_4A },
        { STAGE_3, SHOT_TYPE_GHOST_TEAM, 0, STAGE_4B },
        { STAGE_3, SHOT_TYPE_YUKARI, 0, STAGE_4B },
        { STAGE_3, SHOT_TYPE_ALICE, 0, STAGE_4A },
        { STAGE_3, SHOT_TYPE_SAKUYA, 0, STAGE_4A },
        { STAGE_3, SHOT_TYPE_YUYUKO, 0, STAGE_4B },
        { STAGE_4A, SHOT_TYPE_MAGIC_TEAM, 0, STAGE_5 },
        { STAGE_4B, SHOT_TYPE_BARRIER_TEAM, 0, STAGE_5 },
        { STAGE_5, SHOT_TYPE_BARRIER_TEAM, 0, STAGE_6A },
        { STAGE_5, SHOT_TYPE_BARRIER_TEAM, 2, STAGE_6B },
        { STAGE_6A, SHOT_TYPE_BARRIER_TEAM, 0, STAGE_6B },
        { STAGE_6B, SHOT_TYPE_BARRIER_TEAM, 0, STAGE_6B },
        { STAGE_EXTRA, SHOT_TYPE_BARRIER_TEAM, 0, STAGE_EXTRA },
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        M_Setup(cases[i].shot_type, cases[i].from, DIFFICULTY_NORMAL);
        Session_SetClearLevel(cases[i].clear_level);
        Session_AdvanceStage();
        CHECK_EQ_INT(g_Session->run.stage, cases[i].to);
    }
}

TEST(new_game_sets_the_clock_lives_and_first_extend)
{
    M_Setup(SHOT_TYPE_BARRIER_TEAM, STAGE_EXTRA, DIFFICULTY_EXTRA);
    Session_StartGame(3, true);
    Session_ResetScore();
    CHECK_EQ_INT(g_Session->night.clock, 6);
    CHECK_EQ_INT(g_Session->run.start_lives, 2);
    CHECK(!g_Session->run.score_disabled);
    CHECK_EQ_INT(g_Session->player.next_extend_items, 200);
    CHECK_EQ_INT(g_Session->player.max_point_value, 300000);
    M_Setup(SHOT_TYPE_BARRIER_TEAM, STAGE_1, DIFFICULTY_EASY);
    Session_StartGame(3, true);
    Session_ResetScore();
    CHECK_EQ_INT(g_Session->night.clock, 0);
    CHECK_EQ_INT(g_Session->run.start_lives, 3);
    CHECK(g_Session->run.score_disabled);
    CHECK_EQ_INT(g_Session->player.next_extend_items, 100);
    CHECK_EQ_INT(g_Session->player.max_point_value, 60000);
}

TEST(graze_stops_counting_at_its_caps)
{
    M_Setup(SHOT_TYPE_BARRIER_TEAM, STAGE_1, DIFFICULTY_NORMAL);
    SESSION session = *g_Session;
    session.player.graze = 99998;
    session.player.graze_total = 999999;
    Session_Restore(&session);
    Session_AddGraze(3);
    CHECK_EQ_INT(g_Session->player.graze, 100001);
    CHECK_EQ_INT(g_Session->player.graze_total, 999999);
    Session_AddGraze(3);
    CHECK_EQ_INT(g_Session->player.graze, 100001);
}

TEST(shot_index_adds_the_shot_type)
{
    M_Setup(SHOT_TYPE_REMILIA, STAGE_1, DIFFICULTY_NORMAL);
    Session_SetShotType(1);
    Session_UpdateShotIndex();
    CHECK_EQ_INT(g_Session->run.shot_index, SHOT_TYPE_REMILIA + 1);
}
