#include "tests/test.h"
#include "th11/session.h"

#include <limits.h>
#include <math.h>
#include <string.h>

static const int32_t m_InitialPoints[] = {
    2500000, 5000000, 10000000, 20000000, 20000000,
};

static const int32_t m_MaximumPoints[] = {
    5000000, 10000000, 20000000, 40000000, 40000000,
};

static const float m_GaugeHeights[] = {
    63.5f, 64.0f, 79.5f, 80.0f, 127.5f, 128.0f, NAN,
};

static const int32_t m_GaugeSteps[] = { 16, 12, 12, 9, 9, -30, -30 };

typedef struct {
    const char *background;
    const char *enemy;
    const char *ecl;
    const char *music[2];
    const char *messages[6];
    const char *logo;
    int32_t bgm[2];
} M_ROUTE;

static const M_ROUTE m_Routes[] = {
    {
        "stage00.std",
        "stgenm00.anm",
        "stage00.ecl",
        { "bgm/th11_00.wav", "bgm/th11_01.wav" },
        { "st01_00.msg", "st01_00.msg", nullptr, nullptr, nullptr, nullptr },
        "st01logo.anm",
        { 0, 0 },
    },
    {
        "stage01.std",
        "stgenm01.anm",
        "stage01.ecl",
        { "bgm/th11_01.wav", "bgm/th11_02.wav" },
        {
            "st01_00a.msg",
            "st01_00b.msg",
            "st01_00c.msg",
            "st01_01a.msg",
            "st01_01b.msg",
            "st01_01c.msg",
        },
        "st01logo.anm",
        { 1, 2 },
    },
    {
        "stage02.std",
        "stgenm02.anm",
        "stage02.ecl",
        { "bgm/th11_03.wav", "bgm/th11_05.wav" },
        {
            "st02_00a.msg",
            "st02_00b.msg",
            "st02_00c.msg",
            "st02_01a.msg",
            "st02_01b.msg",
            "st02_01c.msg",
        },
        "st02logo.anm",
        { 3, 4 },
    },
    {
        "stage03.std",
        "stgenm03.anm",
        "stage03.ecl",
        { "bgm/th11_06.wav", "bgm/th11_07.wav" },
        {
            "st03_00a.msg",
            "st03_00b.msg",
            "st03_00c.msg",
            "st03_01a.msg",
            "st03_01b.msg",
            "st03_01c.msg",
        },
        "st03logo.anm",
        { 5, 6 },
    },
    {
        "stage04.std",
        "stgenm04.anm",
        "stage04.ecl",
        { "bgm/th11_08.wav", "bgm/th11_10.wav" },
        {
            "st04_00a.msg",
            "st04_00b.msg",
            "st04_00c.msg",
            "st04_01a.msg",
            "st04_01b.msg",
            "st04_01c.msg",
        },
        "st04logo.anm",
        { 7, 8 },
    },
    {
        "stage05.std",
        "stgenm05.anm",
        "stage05.ecl",
        { "bgm/th11_12.wav", "bgm/th11_13.wav" },
        {
            "st05_00a.msg",
            "st05_00b.msg",
            "st05_00c.msg",
            "st05_01a.msg",
            "st05_01b.msg",
            "st05_01c.msg",
        },
        "st05logo.anm",
        { 9, 10 },
    },
    {
        "stage06.std",
        "stgenm06.anm",
        "stage06.ecl",
        { "bgm/th11_14.wav", "bgm/th11_16.wav" },
        {
            "st06_00a.msg",
            "st06_00b.msg",
            "st06_00c.msg",
            "st06_01a.msg",
            "st06_01b.msg",
            "st06_01c.msg",
        },
        "st06logo.anm",
        { 11, 12 },
    },
    {
        "stage07.std",
        "stgenm07.anm",
        "stage07.ecl",
        { "bgm/th11_15.wav", "bgm/th11_17.wav" },
        {
            "st07_00a.msg",
            "st07_00b.msg",
            "st07_00c.msg",
            "st07_01a.msg",
            "st07_01b.msg",
            "st07_01c.msg",
        },
        "st07logo.anm",
        { 13, 14 },
    },
};

static void M_Start(void)
{
    Session_Reset();
    CHECK(Result_Ignore(Session_SetPowerLimits(400, 100)));
    CHECK(Result_Ignore(Session_StartGame(12345, 3)));
}

TEST(reset_restores_choices_and_counters_without_a_loaded_shot)
{
    M_Start();
    Session_SetCharacter(CHARACTER_MARISA);
    Session_SetPartner(2);
    Session_SetReplay(true);
    Session_SetDemo(true);
    Session_AddScore(500);
    Session_AddGauge(400);
    Session_Reset();
    CHECK_EQ_INT(g_Session->run.character, CHARACTER_REIMU);
    CHECK_EQ_INT(g_Session->run.partner, 0);
    CHECK_EQ_INT(g_Session->run.difficulty, DIFFICULTY_NORMAL);
    CHECK_EQ_INT(g_Session->run.stage, STAGE_1);
    CHECK_EQ_INT(g_Session->run.initial_stage, STAGE_1);
    CHECK_EQ_INT(g_Session->score.value, 0);
    CHECK_EQ_INT(g_Session->gauge.value, 0);
    CHECK_EQ_INT(g_Session->player.power_max, 0);
    CHECK_EQ_INT(g_Session->player.power_unit, 1);
    CHECK(!g_Session->run.in_replay && !g_Session->run.in_demo);
}

TEST(fresh_games_use_all_difficulty_tables_and_each_character_partner_choice)
{
    for (int32_t difficulty = DIFFICULTY_EASY; difficulty < DIFFICULTY_COUNT;
         difficulty++) {
        for (int32_t character = CHARACTER_REIMU; character < CHARACTER_COUNT;
             character++) {
            for (int32_t partner = 0; partner < PARTNER_COUNT; partner++) {
                Session_Reset();
                CHECK(Result_Ignore(Session_SetPowerLimits(800, 100)));
                Session_SetDifficulty(difficulty);
                Session_SetCharacter(character);
                Session_SetPartner(partner);
                CHECK(Result_Ignore(Session_StartGame(12345, -1)));
                CHECK_EQ_INT(
                    g_Session->point.value, m_InitialPoints[difficulty]);
                CHECK_EQ_INT(
                    g_Session->point.initial, m_InitialPoints[difficulty]);
                CHECK_EQ_INT(
                    g_Session->point.maximum, m_MaximumPoints[difficulty]);
                CHECK_EQ_INT(g_Session->run.character, character);
                CHECK_EQ_INT(g_Session->run.partner, partner);
                CHECK_EQ_INT(g_Session->player.lives, 2);
                CHECK_EQ_INT(g_Session->player.power, 0);
                CHECK_EQ_INT(g_Session->player.continues, 0);
                CHECK_EQ_INT(g_Session->player.fragments, 0);
                CHECK_EQ_INT(g_Session->player.extends, 0);
                CHECK_EQ_INT(g_Session->graze, 0);
                CHECK_EQ_INT(g_Session->score.value, 0);
                CHECK_EQ_INT(g_Session->score.high, 12345);
                CHECK_EQ_INT(g_Session->score.high_continues, -1);
                CHECK_EQ_INT(g_Session->rank, 0);
                CHECK_EQ_INT(g_Session->gauge.timer.previous, -1);
            }
        }
    }
}

TEST(later_stage_starts_use_loaded_maximum_and_extra_forces_its_difficulty)
{
    for (int32_t stage = STAGE_2; stage <= STAGE_6; stage++) {
        Session_Reset();
        CHECK(Result_Ignore(Session_SetPowerLimits(800, 100)));
        Session_SetStage(stage);
        CHECK(Result_Ignore(Session_StartGame(0, 0)));
        CHECK_EQ_INT(g_Session->player.power, 800);
        CHECK_EQ_INT(g_Session->run.initial_stage, stage);
    }
    Session_SetStage(STAGE_EXTRA);
    Session_SetDifficulty(INT_MAX);
    CHECK(Result_Ignore(Session_StartGame(0, 0)));
    CHECK_EQ_INT(g_Session->run.difficulty, DIFFICULTY_EXTRA);
    CHECK_EQ_INT(g_Session->player.power, 0);
    CHECK_EQ_INT(g_Session->point.value, 20000000);
}

TEST(practice_uses_its_requested_stock_and_preserves_run_modes)
{
    Session_Reset();
    Session_SetPractice(true);
    Session_SetReplay(true);
    Session_SetDemo(true);
    CHECK(Result_Ignore(Session_StartGame(0, 0)));
    CHECK_EQ_INT(g_Session->player.lives, 9);
    Session_SetPracticeLives(4);
    CHECK(Result_Ignore(Session_StartGame(0, 0)));
    CHECK_EQ_INT(g_Session->player.lives, 3);
    CHECK(
        g_Session->run.practice && g_Session->run.in_replay
        && g_Session->run.in_demo);
}

TEST(continue_on_the_initial_stage_is_a_fresh_retry)
{
    M_Start();
    Session_AddScore(300);
    Session_Continue();
    CHECK(!g_Session->run.continuing);
    CHECK_EQ_INT(g_Session->player.continues, 0);
    CHECK(Result_Ignore(Session_StartGame(123, 2)));
    CHECK_EQ_INT(g_Session->score.value, 0);
    CHECK_EQ_INT(g_Session->rank, 0);
}

TEST(later_continues_keep_the_initial_stage_and_consume_the_pending_flag)
{
    M_Start();
    Session_AdvanceStage();
    Session_Continue();
    CHECK(g_Session->run.continuing);
    CHECK_EQ_INT(g_Session->player.continues, 1);
    CHECK(Result_Ignore(Session_StartGame(123, 2)));
    CHECK_EQ_INT(g_Session->run.stage, STAGE_2);
    CHECK_EQ_INT(g_Session->run.initial_stage, STAGE_1);
    CHECK_EQ_INT(g_Session->player.power, 400);
    CHECK_EQ_INT(g_Session->rank, -512);
    CHECK(!g_Session->run.continuing);
    for (int32_t i = 0; i < 12; i++) {
        Session_Continue();
    }
    CHECK_EQ_INT(g_Session->player.continues, 9);
    Session_Retry();
    CHECK_EQ_INT(g_Session->run.stage, STAGE_1);
    CHECK(!g_Session->run.continuing);
    CHECK(Result_Ignore(Session_StartGame(0, 0)));
    CHECK_EQ_INT(g_Session->player.continues, 0);
    CHECK_EQ_INT(g_Session->rank, 0);
}

TEST(stage_advance_includes_six_to_extra_and_keeps_extra)
{
    Session_Reset();
    Session_SetStage(STAGE_5);
    Session_AdvanceStage();
    CHECK_EQ_INT(g_Session->run.stage, STAGE_6);
    Session_AdvanceStage();
    CHECK_EQ_INT(g_Session->run.stage, STAGE_EXTRA);
    Session_AdvanceStage();
    CHECK_EQ_INT(g_Session->run.stage, STAGE_EXTRA);
}

TEST(invalid_limits_and_starts_leave_prior_state_unchanged)
{
    M_Start();
    const SESSION before = *g_Session;
    CHECK(!Result_Ignore(Session_SetPowerLimits(-1, 100)));
    CHECK(!Result_Ignore(Session_SetPowerLimits(400, 0)));
    CHECK(memcmp(&before, g_Session, sizeof(before)) == 0);
    Session_SetCharacter(CHARACTER_COUNT);
    SESSION invalid = *g_Session;
    CHECK(!Result_Ignore(Session_StartGame(0, 0)));
    CHECK(memcmp(&invalid, g_Session, sizeof(invalid)) == 0);
    Session_SetCharacter(CHARACTER_REIMU);
    Session_SetPartner(PARTNER_COUNT);
    CHECK(!Result_Ignore(Session_StartGame(0, 0)));
    Session_SetPartner(0);
    Session_SetDifficulty(-1);
    CHECK(!Result_Ignore(Session_StartGame(0, 0)));
    Session_SetDifficulty(DIFFICULTY_NORMAL);
    Session_SetStage(8);
    CHECK(!Result_Ignore(Session_StartGame(0, 0)));
    invalid = *g_Session;
    invalid.run.stage = STAGE_1;
    invalid.player.power_unit = 0;
    Session_Restore(&invalid);
    CHECK(!Result_Ignore(Session_StartGame(0, 0)));
    CHECK_EQ_INT(g_Session->player.power_unit, 0);
    CHECK(Session_GetStageRoute(-1) == nullptr);
    CHECK(Session_GetStageRoute(8) == nullptr);
    CHECK(Session_GetStageRoute(INT_MAX) == nullptr);
}

TEST(power_crossings_use_the_capped_new_value_and_full_stock_rejects_changes)
{
    M_Start();
    Session_SetPower(295);
    CHECK(Session_AddPower(10));
    CHECK_EQ_INT(g_Session->player.power, 305);
    CHECK(Result_Ignore(Session_SetPowerLimits(350, 100)));
    Session_SetPower(310);
    CHECK(Session_AddPower(100));
    CHECK_EQ_INT(g_Session->player.power, 350);
    CHECK(!Session_AddPower(-100));
    CHECK_EQ_INT(g_Session->player.power, 350);
    CHECK(Result_Ignore(Session_SetPowerLimits(400, 100)));
    Session_SetPower(205);
    CHECK(Session_AddPower(-10));
    CHECK_EQ_INT(g_Session->player.power, 195);
}

TEST(power_uses_int32_and_wraps_before_applying_the_upper_cap)
{
    M_Start();
    CHECK(Result_Ignore(Session_SetPowerLimits(INT_MAX, 100)));
    Session_SetPower(INT_MAX - 5);
    Session_AddPower(10);
    CHECK_EQ_INT(g_Session->player.power, INT_MIN + 4);
    Session_SetPower(100000);
    CHECK_EQ_INT(g_Session->player.power, 100000);
}

TEST(fragments_award_lives_and_clear_at_full_stock_without_advancing_extends)
{
    M_Start();
    for (int32_t i = 0; i < 4; i++) {
        CHECK(!Session_AddLifeFragment());
    }
    CHECK_EQ_INT(g_Session->player.fragments, 4);
    CHECK(Session_AddLifeFragment());
    CHECK_EQ_INT(g_Session->player.lives, 3);
    CHECK_EQ_INT(g_Session->player.fragments, 0);
    CHECK_EQ_INT(g_Session->player.extends, 0);
    for (int32_t i = 0; i < 6; i++) {
        CHECK(Session_AddLife());
    }
    CHECK(!Session_AddLife());
    SESSION full = *g_Session;
    full.player.fragments = 4;
    Session_Restore(&full);
    CHECK(!Session_AddLifeFragment());
    CHECK_EQ_INT(g_Session->player.fragments, 0);
    CHECK(!Session_Extend());
    CHECK_EQ_INT(g_Session->player.extends, 1);
}

TEST(death_loses_point_value_gauge_and_rank_without_subtracting_score)
{
    M_Start();
    Session_AddScore(123456);
    SESSION state = *g_Session;
    state.point.value = 20000000;
    state.rank = 100;
    state.gauge.value = 13000;
    state.gauge.secondary = 500;
    state.player.lives = 0;
    Session_Restore(&state);
    Session_LoseLife();
    CHECK_EQ_INT(g_Session->score.value, 123456);
    CHECK_EQ_INT(g_Session->point.value, 10000000);
    CHECK_EQ_INT(g_Session->player.lives, -1);
    CHECK_EQ_INT(g_Session->rank, -924);
    CHECK_EQ_INT(g_Session->gauge.value, 13000);
    CHECK_EQ_INT(g_Session->gauge.secondary, 500);
    Session_LoseLife();
    CHECK_EQ_INT(g_Session->point.value, 5000000);
    CHECK_EQ_INT(g_Session->rank, -1024);
}

TEST(score_point_and_rank_changes_keep_signed_wrap_and_source_caps)
{
    M_Start();
    Session_AddPoints(19);
    CHECK_EQ_INT(g_Session->score.value, 1);
    Session_AddPoints(-19);
    CHECK_EQ_INT(g_Session->score.value, 0);
    Session_AddScore(999999998);
    Session_AddScore(2);
    CHECK_EQ_INT(g_Session->score.value, 999999999);
    SESSION state = *g_Session;
    state.score.value = INT_MAX;
    state.point.value = INT_MAX;
    state.rank = INT_MAX;
    state.graze = SESSION_GRAZE_MAX - 1;
    Session_Restore(&state);
    Session_AddScore(1);
    Session_AddPointValue(1);
    Session_AddRank(1);
    CHECK_EQ_INT(g_Session->score.value, INT_MIN);
    CHECK_EQ_INT(g_Session->point.value, INT_MIN);
    CHECK_EQ_INT(g_Session->rank, -1024);
    Session_AddGraze();
    Session_AddGraze();
    CHECK_EQ_INT(g_Session->graze, SESSION_GRAZE_MAX);
    Session_AddPointValue(INT_MAX);
    CHECK_EQ_INT(g_Session->point.value, -1);
    Session_AddPointValue(20000000);
    CHECK_EQ_INT(g_Session->point.value, 10000000);
}

TEST(stage_bonus_adds_tens_and_high_score_updates_keep_their_tags)
{
    M_Start();
    Session_SetStage(STAGE_3);
    CHECK_EQ_INT(Session_AddStageBonus(), 5000000);
    CHECK_EQ_INT(g_Session->score.value, 500000);
    Session_KeepHighScore();
    CHECK_EQ_INT(g_Session->score.high, 500000);
    CHECK_EQ_INT(g_Session->score.high_continues, 3);
    CHECK(!g_Session->score.raised);
    Session_Continue();
    Session_RaiseHighScore(600000);
    CHECK_EQ_INT(g_Session->score.high, 600000);
    CHECK_EQ_INT(g_Session->score.high_continues, 1);
    CHECK(g_Session->score.raised);
}

TEST(gauge_growth_uses_exact_height_boundaries_and_caps)
{
    M_Start();
    Session_UpdateGauge(0, 1);
    CHECK_EQ_INT(g_Session->gauge.value, 5000);
    Session_UpdateGauge(0, 1);
    CHECK_EQ_INT(g_Session->gauge.value, SESSION_GAUGE_FULL);
    for (int32_t i = 0; i < 7; i++) {
        SESSION state = *g_Session;
        state.gauge.value = SESSION_GAUGE_FULL;
        Session_Restore(&state);
        Session_UpdateGauge(m_GaugeHeights[i], 1);
        CHECK_EQ_INT(
            g_Session->gauge.value, SESSION_GAUGE_FULL + m_GaugeSteps[i]);
    }
    Session_AddGauge(50000);
    CHECK_EQ_INT(g_Session->gauge.value, SESSION_GAUGE_MAX);
    Session_UpdateGauge(0, 1);
    CHECK_EQ_INT(g_Session->gauge.value, SESSION_GAUGE_MAX);
}

TEST(gauge_hold_uses_speed_and_secondary_decays_only_after_expiry)
{
    M_Start();
    SESSION state = *g_Session;
    state.gauge.secondary = 400;
    state.gauge.value = 1000;
    Session_Restore(&state);
    Session_AddGauge(0);
    CHECK_EQ_INT(g_Session->gauge.timer.current, 10);
    CHECK_EQ_INT(g_Session->gauge.timer.previous, 9);
    for (int32_t i = 0; i < 19; i++) {
        Session_UpdateGauge(200, 0.5f);
    }
    CHECK_EQ_INT(g_Session->gauge.timer.current, 0);
    CHECK_EQ_INT(g_Session->gauge.secondary, 400);
    Session_UpdateGauge(200, 0.5f);
    CHECK_EQ_INT(g_Session->gauge.secondary, 370);
    state = *g_Session;
    state.gauge.value = 10;
    state.gauge.secondary = 100;
    Session_Restore(&state);
    Session_UpdateGauge(200, 1);
    CHECK_EQ_INT(g_Session->gauge.value, 0);
    CHECK_EQ_INT(g_Session->gauge.secondary, 0);
}

TEST(stage_and_base_clocks_reset_independently_and_wrap)
{
    M_Start();
    Session_AdvanceClock();
    Session_AdvanceClock();
    Session_SetHintBase(24);
    CHECK_EQ_INT(g_Session->timeline.stage_frames, 2);
    CHECK_EQ_INT(g_Session->timeline.base_frames, 0);
    Session_AdvanceClock();
    Session_SetHintBase(24);
    CHECK_EQ_INT(g_Session->timeline.base_frames, 1);
    Session_SetHintBase(0);
    CHECK_EQ_INT(g_Session->timeline.base_frames, 0);
    SESSION state = *g_Session;
    state.timeline.stage_frames = INT_MAX;
    state.timeline.base_frames = INT_MAX;
    state.gauge.secondary = 50;
    Session_Restore(&state);
    Session_AdvanceClock();
    CHECK_EQ_INT(g_Session->timeline.stage_frames, INT_MIN);
    CHECK_EQ_INT(g_Session->timeline.base_frames, INT_MIN);
    Session_StartStage();
    CHECK_EQ_INT(g_Session->timeline.stage_frames, 0);
    CHECK_EQ_INT(g_Session->timeline.base_frames, 0);
    CHECK_EQ_INT(g_Session->timeline.base, 0);
    CHECK_EQ_INT(g_Session->gauge.secondary, 50);
    CHECK_EQ_INT(g_Session->gauge.timer.previous, -1);
}

TEST(stage_routes_preserve_every_compiled_path_and_heard_index)
{
    Session_Reset();
    for (int32_t stage = 0; stage <= STAGE_EXTRA; stage++) {
        const SESSION_STAGE_ROUTE *const route = Session_GetStageRoute(stage);
        const M_ROUTE *const expected = &m_Routes[stage];
        Session_SetStage(stage);
        CHECK(Session_GetRoute() == route);
        CHECK(strcmp(route->background_path, expected->background) == 0);
        CHECK(strcmp(route->enemy_anm_path, expected->enemy) == 0);
        CHECK(strcmp(route->ecl_path, expected->ecl) == 0);
        CHECK(strcmp(route->logo_anm_path, expected->logo) == 0);
        for (int32_t i = 0; i < 2; i++) {
            CHECK(strcmp(route->music_paths[i], expected->music[i]) == 0);
            CHECK_EQ_INT(route->bgm[i], expected->bgm[i]);
        }
        for (int32_t character = 0; character < CHARACTER_COUNT; character++) {
            for (int32_t partner = 0; partner < PARTNER_COUNT; partner++) {
                const char *const message =
                    expected->messages[character * PARTNER_COUNT + partner];
                const char *const actual = route->msg_paths[character][partner];
                if (message == nullptr) {
                    CHECK(actual == nullptr);
                } else {
                    CHECK(actual != nullptr && strcmp(actual, message) == 0);
                }
            }
        }
    }
}
