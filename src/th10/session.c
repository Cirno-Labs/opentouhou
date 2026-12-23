#include "th10/session.h"

#include <string.h>

// The calcs that faith drains by at least, once it drains.
#define M_FAITH_DECAY_MIN 18
// The drain while an enemy is open to the player's shots.
#define M_FAITH_DECAY_SLOW 1
// The drain that each stage starts with.
#define M_FAITH_DECAY_START 9
// The power that a game starting past stage 1 has: 4.00.
#define M_LATE_START_POWER 80
#define M_START_LIVES 2
#define M_PRACTICE_LIVES 9
#define M_CONTINUES_MAX 9
#define M_SCORE_LIMIT 1000000000
#define M_RANK_LIMIT 1024
#define M_FAITH_MAX 99999
#define M_FAITH_HOLD_MAX 130
#define M_LIVES_MAX 9
#define M_POWER_PER_LEVEL 20
#define M_CONTINUED_RANK (-512)

static SESSION m_Session;
const SESSION *const g_Session = &m_Session;

#define M_ROUTE(n, std, enm, ecl, stage, boss, msg0, msg1, logo, bgm0, bgm1)   \
    [n] = {                                                                    \
        .background_path = std,                                                \
        .enemy_anm_path = enm,                                                 \
        .ecl_path = ecl,                                                       \
        .music_paths = { stage, boss },                                        \
        .msg_paths = { msg0, msg1 },                                           \
        .logo_anm_path = logo,                                                 \
        .bgm = { bgm0, bgm1 },                                                 \
    }

static const SESSION_STAGE_ROUTE m_Routes[STAGE_EXTRA + 1] = {
    M_ROUTE(
        0, "stage00.std", "stgenm00.anm", "stage00.ecl", "bgm/th10_00.wav",
        "bgm/th10_01.wav", "st01_00.msg", "st01_00.msg", "st01logo.anm", 0, 0),
    M_ROUTE(
        STAGE_1, "stage01.std", "stgenm01.anm", "stage01.ecl",
        "bgm/th10_00.wav", "bgm/th10_01.wav", "st01_00.msg", "st01_01.msg",
        "st01logo.anm", 1, 2),
    M_ROUTE(
        STAGE_2, "stage02.std", "stgenm02.anm", "stage02.ecl",
        "bgm/th10_03.wav", "bgm/th10_04.wav", "st02_00.msg", "st02_01.msg",
        "st02logo.anm", 3, 4),
    M_ROUTE(
        STAGE_3, "stage03.std", "stgenm03.anm", "stage03.ecl",
        "bgm/th10_05.wav", "bgm/th10_06.wav", "st03_00.msg", "st03_01.msg",
        "st03logo.anm", 5, 6),
    M_ROUTE(
        STAGE_4, "stage04.std", "stgenm04.anm", "stage04.ecl",
        "bgm/th10_07.wav", "bgm/th10_08.wav", "st04_00.msg", "st04_01.msg",
        "st04logo.anm", 7, 8),
    M_ROUTE(
        STAGE_5, "stage05.std", "stgenm05.anm", "stage05.ecl",
        "bgm/th10_09.wav", "bgm/th10_10.wav", "st05_00.msg", "st05_01.msg",
        "st05logo.anm", 9, 10),
    M_ROUTE(
        STAGE_6, "stage06.std", "stgenm06.anm", "stage06.ecl",
        "bgm/th10_11.wav", "bgm/th10_12.wav", "st06_00.msg", "st06_01.msg",
        "st06logo.anm", 11, 12),
    M_ROUTE(
        STAGE_EXTRA, "stage07.std", "stgenm07.anm", "stage07.ecl",
        "bgm/th10_15.wav", "bgm/th10_16.wav", "st07_00.msg", "st07_01.msg",
        "st07logo.anm", 13, 14),
};

void Session_Reset(void)
{
    memset(&m_Session, 0, sizeof(m_Session));
    m_Session.run.difficulty = DIFFICULTY_NORMAL;
    m_Session.run.stage = STAGE_1;
}

void Session_Restore(const SESSION *const state)
{
    m_Session = *state;
}

void Session_SetCharacter(const int32_t character)
{
    m_Session.run.character = character;
}

void Session_SetShotType(const int32_t shot_type)
{
    m_Session.run.shot_type = shot_type;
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

const SESSION_STAGE_ROUTE *Session_GetRoute(void)
{
    return Session_GetStageRoute(m_Session.run.stage);
}

const SESSION_STAGE_ROUTE *Session_GetStageRoute(const int32_t stage)
{
    return &m_Routes[stage];
}

void Session_StartGame(const int32_t high_score, const int32_t high_continues)
{
    m_Session.score.high = high_score;
    m_Session.score.high_continues = high_continues;
    if (!m_Session.run.continuing) {
        m_Session.player.continues = 0;
    }
    m_Session.player.extends = 0;
    m_Session.score.value = 0;
    Session_SetFaith(SESSION_FAITH_MIN * 10);
    if (!m_Session.run.practice) {
        m_Session.player.lives = M_START_LIVES;
    } else if (m_Session.run.practice_lives == 0) {
        m_Session.player.lives = M_PRACTICE_LIVES;
    } else {
        m_Session.player.lives = m_Session.run.practice_lives - 1;
    }
    m_Session.player.power =
        m_Session.run.stage == STAGE_1 ? 0 : M_LATE_START_POWER;
    m_Session.rank = m_Session.run.continuing ? M_CONTINUED_RANK : 0;
    m_Session.run.continuing = false;
}

void Session_Continue(void)
{
    if (m_Session.player.continues < M_CONTINUES_MAX) {
        m_Session.player.continues++;
    }
    m_Session.run.continuing = true;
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
}

void Session_StartStage(void)
{
    m_Session.faith.decay = M_FAITH_DECAY_START;
}

void Session_AdvanceStage(void)
{
    if (m_Session.run.stage >= STAGE_1 && m_Session.run.stage < STAGE_6) {
        m_Session.run.stage++;
    }
}

void Session_SetFaith(const int32_t points)
{
    m_Session.faith.value = points / 10;
    FrameTimer_Reset(&m_Session.faith.gauge);
}

void Session_SlowFaithDrain(void)
{
    m_Session.faith.decay = M_FAITH_DECAY_SLOW;
}

void Session_DecayFaith(const float speed)
{
    if (m_Session.faith.gauge.current > 0) {
        FrameTimer_Advance(&m_Session.faith.gauge, -1.0f, speed);
        return;
    }
    if (m_Session.faith.value <= SESSION_FAITH_MIN) {
        return;
    }
    m_Session.faith.value -= m_Session.faith.decay;
    if (m_Session.faith.decay < M_FAITH_DECAY_MIN) {
        m_Session.faith.decay = M_FAITH_DECAY_MIN;
    }
    if (m_Session.faith.value < SESSION_FAITH_MIN) {
        m_Session.faith.value = SESSION_FAITH_MIN;
    }
}

void Session_SetPower(const int32_t power)
{
    m_Session.player.power = (int16_t)power;
}

bool Session_AddPower(const int32_t amount)
{
    if (m_Session.player.power >= SESSION_POWER_MAX) {
        return false;
    }
    int32_t power = m_Session.player.power + amount;
    if (power > SESSION_POWER_MAX) {
        power = SESSION_POWER_MAX;
    }
    m_Session.player.power = (int16_t)power;
    // The original takes amount from the new power, not the old power.
    return (power - (int16_t)amount) / M_POWER_PER_LEVEL
        != power / M_POWER_PER_LEVEL;
}

void Session_AddFaith(const int32_t points)
{
    m_Session.faith.value += points / 10;
    if (m_Session.faith.value > M_FAITH_MAX) {
        m_Session.faith.value = M_FAITH_MAX;
    }
}

void Session_CutFaith(const int32_t amount)
{
    m_Session.faith.value -= amount;
    if (m_Session.faith.value < SESSION_FAITH_MIN) {
        m_Session.faith.value = SESSION_FAITH_MIN;
    }
}

void Session_HoldFaith(const int32_t frames, const float speed)
{
    FRAME_TIMER *const gauge = &m_Session.faith.gauge;
    if (gauge->current >= M_FAITH_HOLD_MAX) {
        return;
    }
    FrameTimer_Advance(gauge, (float)frames, speed);
    if (gauge->current > M_FAITH_HOLD_MAX) {
        FrameTimer_Set(gauge, M_FAITH_HOLD_MAX);
    }
}

void Session_SetScoreMode(const int32_t mode)
{
    m_Session.score_mode = mode;
}

bool Session_AddLives(const int32_t count)
{
    m_Session.player.lives += count;
    if (m_Session.player.lives > M_LIVES_MAX) {
        m_Session.player.lives = M_LIVES_MAX;
        return false;
    }
    return true;
}

void Session_AddScore(const int32_t tens)
{
    m_Session.score.value += tens;
    if (m_Session.score.value >= M_SCORE_LIMIT) {
        m_Session.score.value = M_SCORE_LIMIT - 1;
    }
}

void Session_AddPoints(const int32_t points)
{
    Session_AddScore(points / 10);
}

void Session_Extend(void)
{
    m_Session.player.lives++;
    if (m_Session.player.lives > SESSION_LIVES_MAX) {
        m_Session.player.lives = SESSION_LIVES_MAX;
    }
    m_Session.player.extends++;
}

void Session_LoseLife(void)
{
    m_Session.player.lives--;
    // Multiplies the third by 10 and divides it again, wrapping as a 32-bit
    // product.
    const int32_t third = (m_Session.faith.value - SESSION_FAITH_MIN) / -3;
    m_Session.faith.value += (int32_t)((uint32_t)third * 10u) / 10;
    if (m_Session.faith.value < SESSION_FAITH_MIN) {
        m_Session.faith.value = SESSION_FAITH_MIN;
    }
}

void Session_LoseFaith(const int32_t points)
{
    m_Session.faith.value += points / -10;
    if (m_Session.faith.value < SESSION_FAITH_MIN) {
        m_Session.faith.value = SESSION_FAITH_MIN;
    }
}

void Session_AddRank(const int32_t delta)
{
    m_Session.rank += delta;
    if (m_Session.rank > M_RANK_LIMIT) {
        m_Session.rank = M_RANK_LIMIT;
    } else if (m_Session.rank < -M_RANK_LIMIT) {
        m_Session.rank = -M_RANK_LIMIT;
    }
}

void Session_SetPracticeLives(const int32_t lives)
{
    m_Session.run.practice_lives = lives;
}
