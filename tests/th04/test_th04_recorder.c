#include "replay/recorder.h"
#include "tests/test.h"
#include "tests/th04/fakes/boss.h"
#include "tests/th04/fakes/gameplay.h"
#include "tests/th04/fakes/player.h"
#include "tests/th04/fakes/program.h"
#include "tests/th04/fakes/score.h"
#include "tests/th04/th04_session.h"

#include "core/base/memory.h"

#include <string.h>

// The program entry passes its real callbacks to this recorder dependency.
// No search or game-private function is replaced or called by the test.
int RecorderProgram_Main(int argc, char **argv);

static RECORDER_GAME m_Game;

int Recorder_Main(const RECORDER_GAME *const game, const int argc, char **argv)
{
    m_Game = *game;
    return 0;
}

static RESULT M_Begin(const SCENE scene, const SCENE from)
{
    return OK;
}

static void M_Start(void)
{
    char *args[] = { "th04record" };
    CHECK_EQ_INT(RecorderProgram_Main(1, args), 0);
    fake_ProgramKind = PROGRAM_OPENING;
    const INPUT_SAMPLE none = {};
    m_Game.tick(&none);
    fake_PlayerState = (PLAYER) {};
    Session_Init();
    Boss_End();
    Boss_Begin();
    SESSION *const session = TestSession_Edit();
    session->stage = STAGE_EXTRA;
    session->bombs = 0;
    fake_ProgramKind = PROGRAM_MAIN;
    fake_Gameplay.begun = true;
    fake_Gameplay.actors_started = true;
    fake_Gameplay.frame = 100;
    fake_Gameplay.total_frames = 100;
    static const SCENE_EDGES edges[SCENE_COUNT] = {};
    static const SCENE_FLOW flow = {
        .edges = edges,
        .first = SCENE_GAMEPLAY,
        .scene_count = SCENE_COUNT,
        .begin_scene = M_Begin,
    };
    Scene_Init(&flow, &g_HeapAllocator);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    const INPUT_SAMPLE input = {};
    CHECK(m_Game.tick(&input));
}

TEST(actual_recorder_prefers_damage_to_waiting)
{
    M_Start();
    const INPUT_SAMPLE input = {};
    fake_BossPhase = 2;
    fake_Score.digits[1] = 2;
    fake_Gameplay.frame++;
    fake_Gameplay.total_frames++;
    CHECK(m_Game.tick(&input));
    const RECORDER_SCORE damage = m_Game.sample().score;
    // Another candidate lasted longer but dealt fewer damage points.
    fake_Score.digits[1] = 1;
    fake_Gameplay.frame += 100;
    fake_Gameplay.total_frames += 100;
    CHECK(m_Game.tick(&input));
    CHECK(RecorderScore_Compare(damage, m_Game.sample().score) > 0);
}

static RECORDER_SCORE M_HealthCandidate(const STAGE stage, const bool hit)
{
    memset(&fake_Score, 0, sizeof(fake_Score));
    M_Start();
    TestSession_Edit()->stage = stage;
    const INPUT_SAMPLE input = {};
    fake_BossPhase = 2;
    fake_BossHp = 1000;
    CHECK(m_Game.tick(&input));
    fake_BossHp = hit ? 900 : 1000;
    fake_Score.digits[1] = hit ? 1 : 9;
    fake_Gameplay.frame++;
    fake_Gameplay.total_frames++;
    CHECK(m_Game.tick(&input));
    return m_Game.sample().score;
}

TEST(actual_recorder_hp_loss_outweighs_invulnerable_points)
{
    const RECORDER_SCORE damage = M_HealthCandidate(STAGE_EXTRA, true);
    const RECORDER_SCORE windfall = M_HealthCandidate(STAGE_EXTRA, false);
    CHECK(RecorderScore_Compare(damage, windfall) > 0);
    const RECORDER_SCORE normal_damage = M_HealthCandidate(STAGE_ONE, true);
    const RECORDER_SCORE normal_windfall = M_HealthCandidate(STAGE_ONE, false);
    CHECK(RecorderScore_Compare(normal_damage, normal_windfall) > 0);
}

TEST(actual_recorder_health_refills_resets_and_continues_add_no_damage)
{
    memset(&fake_Score, 0, sizeof(fake_Score));
    M_Start();
    const INPUT_SAMPLE input = {};
    fake_BossPhase = 2;
    fake_BossHp = 1000;
    CHECK(m_Game.tick(&input));
    fake_BossHp = 900;
    CHECK(m_Game.tick(&input));
    CHECK_EQ_INT(m_Game.sample().score.values[3], 100);
    fake_BossHp = 1300;
    CHECK(m_Game.tick(&input));
    CHECK_EQ_INT(m_Game.sample().score.values[3], 100);
    fake_BossPhase = 3;
    fake_BossHp = 500;
    CHECK(m_Game.tick(&input));
    CHECK_EQ_INT(m_Game.sample().score.values[3], 100);
    fake_Score.digits[0]++;
    fake_BossHp = 100;
    CHECK(m_Game.tick(&input));
    CHECK_EQ_INT(m_Game.sample().score.values[3], 100);
    fake_BossHp = 90;
    CHECK(m_Game.tick(&input));
    CHECK_EQ_INT(m_Game.sample().score.values[3], 110);
    fake_ProgramKind = PROGRAM_OPENING;
    CHECK(m_Game.tick(&input));
    fake_ProgramKind = PROGRAM_MAIN;
    fake_BossHp = 20;
    CHECK(m_Game.tick(&input));
    CHECK_EQ_INT(m_Game.sample().score.values[3], 0);
    TestSession_Edit()->stage = STAGE_ONE;
    fake_BossHp = 10;
    CHECK(m_Game.tick(&input));
    CHECK_EQ_INT(m_Game.sample().score.values[3], 0);
}

TEST(actual_recorder_timed_patterns_prefer_survival_to_score_windfalls)
{
    for (uint8_t phase = 6; phase <= 8; phase++) {
        M_Start();
        const INPUT_SAMPLE input = {};
        fake_BossPhase = phase;
        fake_Gameplay.frame++;
        CHECK(m_Game.tick(&input));
        fake_Score.digits[1] = 9;
        fake_Gameplay.frame += 10;
        CHECK(m_Game.tick(&input));
        const RECORDER_SCORE windfall = m_Game.sample().score;
        // A later surviving candidate can score less without being further
        // from the timed phase's end. Points need not mean boss damage.
        fake_Score.digits[1] = 1;
        fake_Gameplay.frame++;
        CHECK(m_Game.tick(&input));
        CHECK(RecorderScore_Compare(m_Game.sample().score, windfall) > 0);
    }
}

TEST(actual_recorder_timed_clock_excludes_earlier_phase_waiting)
{
    M_Start();
    const INPUT_SAMPLE input = {};
    fake_BossPhase = 7;
    fake_Gameplay.frame = 1000;
    CHECK(m_Game.tick(&input));
    fake_BossPhase = 8;
    fake_Gameplay.frame++;
    CHECK(m_Game.tick(&input));
    fake_Gameplay.frame += 50;
    CHECK(m_Game.tick(&input));
    const RECORDER_SCORE further = m_Game.sample().score;

    M_Start();
    fake_BossPhase = 7;
    fake_Gameplay.frame = 50000;
    CHECK(m_Game.tick(&input));
    fake_BossPhase = 8;
    fake_Gameplay.frame++;
    CHECK(m_Game.tick(&input));
    fake_Gameplay.frame += 20;
    CHECK(m_Game.tick(&input));
    CHECK(RecorderScore_Compare(further, m_Game.sample().score) > 0);
}

TEST(actual_recorder_clear_outweighs_timed_progress_after_owner_ends)
{
    M_Start();
    const INPUT_SAMPLE input = {};
    fake_BossPhase = 8;
    CHECK(m_Game.tick(&input));
    fake_Gameplay.frame += 4000;
    CHECK(m_Game.tick(&input));
    const RECORDER_SCORE surviving = m_Game.sample().score;
    TestSession_Edit()->end_sequence = END_SEQUENCE_EXTRA;
    fake_ProgramKind = PROGRAM_ENDING;
    Boss_End();
    CHECK(m_Game.tick(&input));
    const RECORDER_STATE cleared = m_Game.sample();
    CHECK(cleared.ended);
    CHECK(RecorderScore_Compare(cleared.score, surviving) > 0);
}

TEST(actual_recorder_counts_pending_misses_once_and_baselines_new_runs)
{
    M_Start();
    // Program lifetime is shared by tests, so compare against prior setbacks.
    fake_ProgramKind = PROGRAM_OPENING;
    const INPUT_SAMPLE input = {};
    m_Game.tick(&input);
    SESSION *const session = TestSession_Edit();
    session->misses = 0;
    session->bombs = 0;
    fake_ProgramKind = PROGRAM_MAIN;
    m_Game.tick(&input);
    const int32_t base = m_Game.sample().setbacks;
    fake_PlayerState.miss_time = 37;
    CHECK(m_Game.tick(&input));
    CHECK_EQ_INT(m_Game.sample().setbacks, base + 1);
    CHECK(m_Game.tick(&input));
    CHECK_EQ_INT(m_Game.sample().setbacks, base + 1);
    session->misses++;
    fake_PlayerState.miss_time = 32;
    CHECK(m_Game.tick(&input));
    CHECK_EQ_INT(m_Game.sample().setbacks, base + 1);
    fake_PlayerState.miss_time = 0;
    CHECK(m_Game.tick(&input));
    session->bombs = 1;
    fake_PlayerState.miss_time = 37;
    CHECK(m_Game.tick(&input));
    CHECK_EQ_INT(m_Game.sample().setbacks, base + 1);
    fake_PlayerState.miss_time = 32;
    session->misses++;
    CHECK(m_Game.tick(&input));
    CHECK_EQ_INT(m_Game.sample().setbacks, base + 2);
    fake_PlayerState.miss_time = 0;
    fake_ProgramKind = PROGRAM_OPENING;
    CHECK(m_Game.tick(&input));
    fake_ProgramKind = PROGRAM_MAIN;
    session->misses = 0;
    CHECK(m_Game.tick(&input));
    CHECK_EQ_INT(m_Game.sample().setbacks, base + 2);
}

TEST(actual_recorder_counts_a_latched_fatal_hit_once)
{
    M_Start();
    const INPUT_SAMPLE input = {};
    const int32_t base = m_Game.sample().setbacks;
    fake_PlayerState.hit = true;
    CHECK(m_Game.tick(&input));
    CHECK_EQ_INT(m_Game.sample().setbacks, base + 1);
    CHECK(m_Game.tick(&input));
    CHECK_EQ_INT(m_Game.sample().setbacks, base + 1);
    fake_PlayerState.hit = false;
    fake_PlayerState.invincibility = 192;
    fake_PlayerState.miss_time = 39;
    CHECK(m_Game.tick(&input));
    CHECK_EQ_INT(m_Game.sample().setbacks, base + 1);
    TestSession_Edit()->misses++;
    fake_PlayerState.miss_time = 32;
    CHECK(m_Game.tick(&input));
    CHECK_EQ_INT(m_Game.sample().setbacks, base + 1);
    fake_PlayerState.miss_time = 0;
    CHECK(m_Game.tick(&input));
    fake_PlayerState.hit = true;
    fake_PlayerState.invincibility = 0;
    CHECK(m_Game.tick(&input));
    CHECK_EQ_INT(m_Game.sample().setbacks, base + 2);
}

TEST(actual_recorder_uses_post_decrement_hit_protection)
{
    M_Start();
    const INPUT_SAMPLE input = {};
    const int32_t base = m_Game.sample().setbacks;
    fake_PlayerState.hit = true;
    fake_PlayerState.invincibility = 2;
    CHECK(m_Game.tick(&input));
    CHECK_EQ_INT(m_Game.sample().setbacks, base);
    fake_PlayerState.invincibility = 1;
    CHECK(m_Game.tick(&input));
    CHECK_EQ_INT(m_Game.sample().setbacks, base + 1);
}

TEST(actual_recorder_keeps_recoverable_or_inactive_hits_alive)
{
    M_Start();
    const INPUT_SAMPLE input = {};
    const int32_t base = m_Game.sample().setbacks;
    fake_PlayerState.hit = true;
    TestSession_Edit()->bombs = 1;
    CHECK(m_Game.tick(&input));
    CHECK_EQ_INT(m_Game.sample().setbacks, base);
    TestSession_Edit()->bombs = 0;
    fake_Gameplay.actors_started = false;
    CHECK(m_Game.tick(&input));
    CHECK_EQ_INT(m_Game.sample().setbacks, base);
    fake_Gameplay.actors_started = true;
    fake_PlayerState.hit = false;
    CHECK(m_Game.tick(&input));
    CHECK_EQ_INT(m_Game.sample().setbacks, base);
}
