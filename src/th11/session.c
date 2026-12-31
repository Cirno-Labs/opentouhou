#include "th11/session.h"

#include <string.h>

#define M_START_LIVES 2
#define M_PRACTICE_LIVES 9
#define M_CONTINUES_MAX 9
#define M_SCORE_LIMIT 1000000000
#define M_RANK_LIMIT 1024
#define M_CONTINUED_RANK (-512)
#define M_POINT_DEATH_LOSS 10000000
#define M_GAUGE_HOLD 10

static const int32_t m_InitialPointValues[DIFFICULTY_COUNT] = {
    25000, 50000, 100000, 200000, 200000,
};

static const int32_t m_MaximumPointValues[DIFFICULTY_COUNT] = {
    50000, 100000, 200000, 400000, 400000,
};

static const SESSION_STAGE_ROUTE m_Routes[STAGE_EXTRA + 1] = {
    [0] = {
        .background_path = "stage00.std",
        .enemy_anm_path = "stgenm00.anm",
        .ecl_path = "stage00.ecl",
        .music_paths = { "bgm/th11_00.wav", "bgm/th11_01.wav" },
        .msg_paths = { { "st01_00.msg", "st01_00.msg", nullptr },
                       { nullptr, nullptr, nullptr }, },
        .logo_anm_path = "st01logo.anm",
        .bgm = { 0, 0 },
    },
    [STAGE_1] = {
        .background_path = "stage01.std",
        .enemy_anm_path = "stgenm01.anm",
        .ecl_path = "stage01.ecl",
        .music_paths = { "bgm/th11_01.wav", "bgm/th11_02.wav" },
        .msg_paths = { { "st01_00a.msg", "st01_00b.msg", "st01_00c.msg" },
                       { "st01_01a.msg", "st01_01b.msg", "st01_01c.msg" }, },
        .logo_anm_path = "st01logo.anm",
        .bgm = { 1, 2 },
    },
    [STAGE_2] = {
        .background_path = "stage02.std",
        .enemy_anm_path = "stgenm02.anm",
        .ecl_path = "stage02.ecl",
        .music_paths = { "bgm/th11_03.wav", "bgm/th11_05.wav" },
        .msg_paths = { { "st02_00a.msg", "st02_00b.msg", "st02_00c.msg" },
                       { "st02_01a.msg", "st02_01b.msg", "st02_01c.msg" }, },
        .logo_anm_path = "st02logo.anm",
        .bgm = { 3, 4 },
    },
    [STAGE_3] = {
        .background_path = "stage03.std",
        .enemy_anm_path = "stgenm03.anm",
        .ecl_path = "stage03.ecl",
        .music_paths = { "bgm/th11_06.wav", "bgm/th11_07.wav" },
        .msg_paths = { { "st03_00a.msg", "st03_00b.msg", "st03_00c.msg" },
                       { "st03_01a.msg", "st03_01b.msg", "st03_01c.msg" }, },
        .logo_anm_path = "st03logo.anm",
        .bgm = { 5, 6 },
    },
    [STAGE_4] = {
        .background_path = "stage04.std",
        .enemy_anm_path = "stgenm04.anm",
        .ecl_path = "stage04.ecl",
        .music_paths = { "bgm/th11_08.wav", "bgm/th11_10.wav" },
        .msg_paths = { { "st04_00a.msg", "st04_00b.msg", "st04_00c.msg" },
                       { "st04_01a.msg", "st04_01b.msg", "st04_01c.msg" }, },
        .logo_anm_path = "st04logo.anm",
        .bgm = { 7, 8 },
    },
    [STAGE_5] = {
        .background_path = "stage05.std",
        .enemy_anm_path = "stgenm05.anm",
        .ecl_path = "stage05.ecl",
        .music_paths = { "bgm/th11_12.wav", "bgm/th11_13.wav" },
        .msg_paths = { { "st05_00a.msg", "st05_00b.msg", "st05_00c.msg" },
                       { "st05_01a.msg", "st05_01b.msg", "st05_01c.msg" }, },
        .logo_anm_path = "st05logo.anm",
        .bgm = { 9, 10 },
    },
    [STAGE_6] = {
        .background_path = "stage06.std",
        .enemy_anm_path = "stgenm06.anm",
        .ecl_path = "stage06.ecl",
        .music_paths = { "bgm/th11_14.wav", "bgm/th11_16.wav" },
        .msg_paths = { { "st06_00a.msg", "st06_00b.msg", "st06_00c.msg" },
                       { "st06_01a.msg", "st06_01b.msg", "st06_01c.msg" }, },
        .logo_anm_path = "st06logo.anm",
        .bgm = { 11, 12 },
    },
    [STAGE_EXTRA] = {
        .background_path = "stage07.std",
        .enemy_anm_path = "stgenm07.anm",
        .ecl_path = "stage07.ecl",
        .music_paths = { "bgm/th11_15.wav", "bgm/th11_17.wav" },
        .msg_paths = { { "st07_00a.msg", "st07_00b.msg", "st07_00c.msg" },
                       { "st07_01a.msg", "st07_01b.msg", "st07_01c.msg" }, },
        .logo_anm_path = "st07logo.anm",
        .bgm = { 13, 14 },
    },
};

static SESSION m_Session;
const SESSION *const g_Session = &m_Session;

static int32_t M_Add(const int32_t left, const int32_t right)
{
    return (int32_t)((uint32_t)left + (uint32_t)right);
}

static int32_t M_Subtract(const int32_t left, const int32_t right)
{
    return (int32_t)((uint32_t)left - (uint32_t)right);
}

void Session_Reset(void)
{
    memset(&m_Session, 0, sizeof(m_Session));
    m_Session.run.difficulty = DIFFICULTY_NORMAL;
    m_Session.run.stage = STAGE_1;
    m_Session.run.initial_stage = STAGE_1;
    m_Session.player.power_unit = 1;
}

void Session_Restore(const SESSION *const state)
{
    m_Session = *state;
}

void Session_SetCharacter(const int32_t character)
{
    m_Session.run.character = character;
}

void Session_SetPartner(const int32_t partner)
{
    m_Session.run.partner = partner;
}

void Session_SetDifficulty(const int32_t difficulty)
{
    m_Session.run.difficulty = difficulty;
}

void Session_SetPractice(const bool practice)
{
    m_Session.run.practice = practice;
}

void Session_SetStage(const int32_t stage)
{
    m_Session.run.stage = stage;
}

void Session_SetReplay(const bool in_replay)
{
    m_Session.run.in_replay = in_replay;
}

void Session_SetDemo(const bool in_demo)
{
    m_Session.run.in_demo = in_demo;
}

void Session_SetStageCleared(const bool cleared)
{
    m_Session.run.stage_cleared = cleared;
}

void Session_SetPracticeLives(const int32_t lives)
{
    m_Session.run.practice_lives = lives;
}

RESULT Session_SetPowerLimits(const int32_t maximum, const int32_t unit)
{
    FAIL_IF(
        maximum < 0 || unit <= 0, "invalid power limits %d/%d", maximum, unit);
    m_Session.player.power_max = maximum;
    m_Session.player.power_unit = unit;
    return OK;
}

const SESSION_STAGE_ROUTE *Session_GetRoute(void)
{
    return Session_GetStageRoute(m_Session.run.stage);
}

const SESSION_STAGE_ROUTE *Session_GetStageRoute(const int32_t stage)
{
    return stage >= 0 && stage <= STAGE_EXTRA ? &m_Routes[stage] : nullptr;
}

RESULT Session_StartGame(const int32_t high_score, const int32_t high_continues)
{
    const int32_t difficulty = m_Session.run.stage == STAGE_EXTRA
        ? DIFFICULTY_EXTRA
        : m_Session.run.difficulty;
    FAIL_IF(
        m_Session.run.character < 0
            || m_Session.run.character >= CHARACTER_COUNT,
        "invalid character %d", m_Session.run.character);
    FAIL_IF(
        m_Session.run.partner < 0 || m_Session.run.partner >= PARTNER_COUNT,
        "invalid partner %d", m_Session.run.partner);
    FAIL_IF(
        difficulty < 0 || difficulty >= DIFFICULTY_COUNT,
        "invalid difficulty %d", difficulty);
    FAIL_IF(
        Session_GetRoute() == nullptr, "invalid stage %d", m_Session.run.stage);
    FAIL_IF(
        m_Session.player.power_max < 0 || m_Session.player.power_unit <= 0,
        "invalid power limits");
    m_Session.run.difficulty = difficulty;
    m_Session.score.value = 0;
    m_Session.score.high = high_score;
    m_Session.score.high_continues = high_continues;
    m_Session.score.raised = false;
    if (!m_Session.run.continuing) {
        m_Session.player.continues = 0;
        m_Session.run.initial_stage = m_Session.run.stage;
    }
    m_Session.player.fragments = 0;
    m_Session.player.extends = 0;
    m_Session.graze = 0;
    m_Session.point.initial = m_InitialPointValues[difficulty] * 100;
    m_Session.point.maximum = m_MaximumPointValues[difficulty] * 100;
    m_Session.point.value = m_Session.point.initial / 100 * 100;
    m_Session.player.lives = !m_Session.run.practice //
        ? M_START_LIVES
        : m_Session.run.practice_lives == 0
            ? M_PRACTICE_LIVES
            : M_Subtract(m_Session.run.practice_lives, 1);
    m_Session.player.power =
        m_Session.run.stage > STAGE_1 && m_Session.run.stage != STAGE_EXTRA
        ? m_Session.player.power_max
        : 0;
    m_Session.rank = m_Session.run.continuing ? M_CONTINUED_RANK : 0;
    m_Session.run.continuing = false;
    Session_StartStage();
    return OK;
}

void Session_Continue(void)
{
    m_Session.run.continuing =
        m_Session.run.stage != m_Session.run.initial_stage;
    if (m_Session.run.continuing) {
        m_Session.player.continues = M_Add(m_Session.player.continues, 1);
        if (m_Session.player.continues >= M_CONTINUES_MAX + 1) {
            m_Session.player.continues = M_CONTINUES_MAX;
        }
    }
}

void Session_Retry(void)
{
    m_Session.run.stage = m_Session.run.initial_stage;
    m_Session.run.continuing = false;
}

void Session_KeepHighScore(void)
{
    if (m_Session.score.value > m_Session.score.high) {
        m_Session.score.high = m_Session.score.value;
    }
}

void Session_RaiseHighScore(const int32_t score)
{
    m_Session.score.high = score;
    m_Session.score.high_continues = m_Session.player.continues;
    m_Session.score.raised = true;
}

void Session_StartStage(void)
{
    m_Session.gauge.value = 0;
    FrameTimer_Reset(&m_Session.gauge.timer);
    memset(&m_Session.timeline, 0, sizeof(m_Session.timeline));
}

void Session_AdvanceStage(void)
{
    if (m_Session.run.stage < STAGE_EXTRA) {
        m_Session.run.stage = M_Add(m_Session.run.stage, 1);
    }
}

void Session_AdvanceClock(void)
{
    m_Session.timeline.stage_frames = M_Add(m_Session.timeline.stage_frames, 1);
    m_Session.timeline.base_frames = M_Add(m_Session.timeline.base_frames, 1);
}

void Session_StartClock(void)
{
    m_Session.timeline.stage_frames = 0;
    m_Session.timeline.base_frames = 0;
}

void Session_SetHintBase(const int32_t base)
{
    if (m_Session.timeline.base != base) {
        m_Session.timeline.base_frames = 0;
    }
    m_Session.timeline.base = base;
}

void Session_SetPower(const int32_t power)
{
    m_Session.player.power = power;
}

bool Session_AddPower(const int32_t amount)
{
    if (m_Session.player.power >= m_Session.player.power_max) {
        return false;
    }
    m_Session.player.power = M_Add(m_Session.player.power, amount);
    if (m_Session.player.power > m_Session.player.power_max) {
        m_Session.player.power = m_Session.player.power_max;
    }
    return M_Subtract(m_Session.player.power, amount)
        / m_Session.player.power_unit
        != m_Session.player.power / m_Session.player.power_unit;
}

bool Session_AddLife(void)
{
    m_Session.player.lives = M_Add(m_Session.player.lives, 1);
    if (m_Session.player.lives > SESSION_LIVES_MAX) {
        m_Session.player.lives = SESSION_LIVES_MAX;
        return false;
    }
    return true;
}

bool Session_AddLifeFragment(void)
{
    if (m_Session.player.lives >= SESSION_LIVES_MAX) {
        m_Session.player.fragments = 0;
        return false;
    }
    m_Session.player.fragments = M_Add(m_Session.player.fragments, 1);
    if (m_Session.player.fragments >= SESSION_FRAGMENTS_PER_LIFE) {
        m_Session.player.fragments = 0;
        return Session_AddLife();
    }
    return false;
}

bool Session_Extend(void)
{
    const bool awarded = Session_AddLife();
    m_Session.player.extends = M_Add(m_Session.player.extends, 1);
    return awarded;
}

void Session_LoseLife(void)
{
    m_Session.player.lives = M_Subtract(m_Session.player.lives, 1);
    m_Session.point.value =
        M_Subtract(m_Session.point.value, M_POINT_DEATH_LOSS);
    if (m_Session.point.value < m_Session.point.initial) {
        m_Session.point.value = m_Session.point.initial;
    }
    Session_AddRank(-M_RANK_LIMIT);
}

void Session_AddScore(const int32_t tens)
{
    m_Session.score.value = M_Add(m_Session.score.value, tens);
    if (m_Session.score.value >= M_SCORE_LIMIT) {
        m_Session.score.value = M_SCORE_LIMIT - 1;
    }
}

void Session_AddPoints(const int32_t points)
{
    Session_AddScore(points / 10);
}

int32_t Session_AddStageBonus(void)
{
    const int32_t bonus = (int32_t)(((uint32_t)m_Session.run.stage
                                     + (uint32_t)m_Session.player.lives)
                                    * 1000000u);
    Session_AddScore(bonus / 10);
    return bonus;
}

void Session_AddPointValue(const int32_t amount)
{
    m_Session.point.value = M_Add(m_Session.point.value, amount);
    if (m_Session.point.value > m_Session.point.maximum) {
        m_Session.point.value = m_Session.point.maximum;
    }
}

void Session_EmptyGauge(void)
{
    m_Session.gauge.value = 0;
}

void Session_AddGauge(const int32_t amount)
{
    m_Session.gauge.value = M_Add(m_Session.gauge.value, amount);
    if (m_Session.gauge.value > SESSION_GAUGE_MAX) {
        m_Session.gauge.value = SESSION_GAUGE_MAX;
    }
    FrameTimer_Set(&m_Session.gauge.timer, M_GAUGE_HOLD);
}

void Session_UpdateGauge(const float player_y, const float speed)
{
    if (player_y < 128.0f) {
        if (m_Session.gauge.value < SESSION_GAUGE_FULL) {
            m_Session.gauge.value = M_Add(m_Session.gauge.value, 5000);
            if (m_Session.gauge.value >= SESSION_GAUGE_FULL) {
                m_Session.gauge.value = SESSION_GAUGE_FULL;
            }
        } else {
            const int32_t rise = player_y < 64.0f //
                ? 16
                : player_y < 80.0f //
                    ? 12
                    : 9;
            m_Session.gauge.value = M_Add(m_Session.gauge.value, rise);
        }
    } else {
        m_Session.gauge.value = M_Subtract(m_Session.gauge.value, 30);
        if (m_Session.gauge.value < 0) {
            m_Session.gauge.value = 0;
        }
    }
    if (m_Session.gauge.timer.current <= 0) {
        m_Session.gauge.secondary = M_Subtract(m_Session.gauge.secondary, 30);
        if (m_Session.gauge.secondary < 0) {
            m_Session.gauge.secondary = 0;
        }
    }
    FrameTimer_Advance(&m_Session.gauge.timer, -1.0f, speed);
    if (m_Session.gauge.value >= SESSION_GAUGE_MAX) {
        m_Session.gauge.value = SESSION_GAUGE_MAX;
    }
    if (m_Session.gauge.secondary >= m_Session.gauge.value) {
        m_Session.gauge.secondary = m_Session.gauge.value;
    }
}

void Session_AddGraze(void)
{
    if (m_Session.graze < SESSION_GRAZE_MAX) {
        m_Session.graze = M_Add(m_Session.graze, 1);
    }
}

void Session_AddRank(const int32_t delta)
{
    m_Session.rank = M_Add(m_Session.rank, delta);
    if (m_Session.rank > M_RANK_LIMIT) {
        m_Session.rank = M_RANK_LIMIT;
    } else if (m_Session.rank < -M_RANK_LIMIT) {
        m_Session.rank = -M_RANK_LIMIT;
    }
}
