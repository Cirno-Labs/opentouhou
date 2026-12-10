#include "th05/session.h"

#include "core/base/assert.h"
#include "core/base/hook.h"
#include "pc98/zun/random.h"

#include <string.h>

static SESSION m_Session;

const SESSION *const g_Session = &m_Session;

static void M_ClearScores(void)
{
    memset(m_Session.score, 0, sizeof(m_Session.score));
    memset(m_Session.high_score, 0, sizeof(m_Session.high_score));
    memset(m_Session.stage_scores, 0, sizeof(m_Session.stage_scores));
}

static void M_Begin(
    const STAGE stage, const uint8_t lives, const uint8_t bombs,
    const CHARACTER character)
{
    ASSERT(character >= CHARACTER_REIMU && character < CHARACTER_COUNT);
    M_ClearScores();
    m_Session.stage = m_Session.resource_stage = m_Session.demo_stage = stage;
    m_Session.credit_lives = lives;
    m_Session.credit_bombs = bombs;
    m_Session.character = character;
    m_Session.demo = 0;
    m_Session.misses = m_Session.bombs_used = 0;
    m_Session.end_sequence = END_SEQUENCE_IN_GAME;
    Random_Reset();
    Random_Seed(m_Session.seed);
}

void Session_Init(void)
{
    memset(&m_Session, 0, sizeof(m_Session));
    m_Session.options = *g_Settings;
    Random_Reset();
}

void Session_Announce(void)
{
    Hook_Call(PROGRAM_EVENT_START, &m_Session);
}

void Session_ApplyOptions(const SETTINGS *const settings)
{
    m_Session.options = *settings;
}

void Session_AdvanceMenuSeed(void)
{
    m_Session.seed++;
}

void Session_MarkLogoShown(void)
{
    m_Session.logo_shown = true;
}

void Session_PrepareSelection(const bool extra)
{
    if (!extra) {
        m_Session.end_sequence = END_SEQUENCE_SCORE;
    }
    m_Session.demo = 0;
    m_Session.stage = m_Session.resource_stage =
        extra ? STAGE_EXTRA : STAGE_ONE;
    m_Session.credit_lives = extra ? 3 : (uint8_t)m_Session.options.lives;
    m_Session.credit_bombs = extra ? 3 : (uint8_t)m_Session.options.bombs;
}

void Session_ChooseSelection(const CHARACTER character)
{
    ASSERT(character >= CHARACTER_REIMU && character < CHARACTER_COUNT);
    m_Session.character = character;
}

void Session_BeginNormal(const CHARACTER character)
{
    const uint8_t lives = (uint8_t)m_Session.options.lives;
    const uint8_t bombs = (uint8_t)m_Session.options.bombs;
    M_Begin(STAGE_ONE, lives, bombs, character);
}

void Session_BeginExtra(const CHARACTER character)
{
    M_Begin(STAGE_EXTRA, 3, 3, character);
}

void Session_InitGameplay(void)
{
    m_Session.graze = 0;
    m_Session.misses = m_Session.bombs_used = 0;
    m_Session.end_sequence = END_SEQUENCE_IN_GAME;
}

void Session_ReturnToOpening(const RUN_STATISTICS *const statistics)
{
    memcpy(m_Session.score, statistics->score, sizeof(m_Session.score));
    m_Session.statistics = *statistics;
    Random_Reset();
}

void Session_SetResources(const uint8_t lives, const uint8_t bombs)
{
    m_Session.lives = lives;
    m_Session.bombs = bombs;
}

void Session_RecordPlayerStatistics(const uint8_t misses, const uint8_t bombs)
{
    m_Session.misses = misses;
    m_Session.bombs_used = bombs;
}

void Session_AddGraze(const uint16_t amount)
{
    m_Session.graze = (uint16_t)(m_Session.graze + amount);
}

void Session_RecordStageScore(const uint8_t score[8])
{
    ASSERT(m_Session.stage < SESSION_STAGE_SCORES);
    memcpy(m_Session.stage_scores[m_Session.stage], score, 8);
}

void Session_AdvanceStage(void)
{
    ASSERT(m_Session.stage < STAGE_EXTRA);
    m_Session.stage = (STAGE)(m_Session.stage + 1);
}

void Session_CompleteVerdict(const uint16_t stage_frames)
{
    m_Session.statistics.stage_frames = stage_frames;
}

void Session_PrepareScore(void)
{
    m_Session.end_sequence = END_SEQUENCE_SCORE;
}
