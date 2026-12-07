#include "th04/session.h"

#include "core/base/assert.h"
#include "core/base/hook.h"
#include "pc98/zun/random.h"

#include <string.h>

typedef struct {
    STAGE stage;
    CHARACTER character;
    SHOT_TYPE shot;
} DEMO;

static SESSION m_Session;

const SESSION *const g_Session = &m_Session;

static const DEMO m_Demos[] = {
    { STAGE_FOUR, CHARACTER_REIMU, SHOT_A },
    { STAGE_ONE, CHARACTER_MARISA, SHOT_A },
    { STAGE_THREE, CHARACTER_REIMU, SHOT_B },
    { STAGE_TWO, CHARACTER_MARISA, SHOT_B },
};

static void M_Enter(const PROGRAM_KIND program)
{
    m_Session.program = program;
    Random_Reset();
}

static void M_Begin(
    const STAGE stage, const uint8_t lives, const uint8_t bombs,
    const CHARACTER character, const SHOT_TYPE shot)
{
    ASSERT(m_Session.program == PROGRAM_OPENING);
    ASSERT(character >= CHARACTER_REIMU && character < CHARACTER_COUNT);
    ASSERT(shot >= SHOT_A && shot < SHOT_COUNT);
    m_Session.stage = m_Session.resource_stage = m_Session.demo_stage = stage;
    m_Session.stage_character = (uint8_t)('0' + stage);
    m_Session.credit_lives = lives;
    m_Session.credit_bombs = bombs;
    m_Session.character = character;
    m_Session.shot = shot;
    m_Session.demo = 0;
    m_Session.misses = m_Session.bombs_used = 0;
    m_Session.end_sequence = END_SEQUENCE_IN_GAME;
    M_Enter(PROGRAM_MAIN);
    Random_Seed(m_Session.seed);
}

static void M_Record(const RUN_STATISTICS *const statistics)
{
    memcpy(m_Session.score, statistics->score, sizeof(m_Session.score));
    m_Session.statistics = *statistics;
}

void Session_Init(const SETTINGS *const settings)
{
    memset(&m_Session, 0, sizeof(m_Session));
    m_Session.options = *settings;
    m_Session.program = PROGRAM_OPENING;
    m_Session.stage_character = m_Session.ending_type = '0';
    Random_Reset();
}

void Session_Announce(void)
{
    Hook_Call(PROGRAM_EVENT_START, &m_Session);
}

void Session_ApplyOptions(const SETTINGS *const settings)
{
    ASSERT(m_Session.program == PROGRAM_OPENING);
    m_Session.options = *settings;
}

void Session_AdvanceMenuSeed(void)
{
    ASSERT(m_Session.program == PROGRAM_OPENING);
    m_Session.seed++;
}

void Session_MarkLogoShown(void)
{
    ASSERT(m_Session.program == PROGRAM_OPENING);
    m_Session.logo_shown = true;
}

void Session_CompleteStartup(const uint32_t seed, const bool logo_shown)
{
    ASSERT(m_Session.program == PROGRAM_OPENING);
    Random_Seed(seed);
    m_Session.logo_shown |= logo_shown;
}

void Session_PrepareSelection(const bool extra)
{
    ASSERT(m_Session.program == PROGRAM_OPENING);
    m_Session.stage = m_Session.resource_stage =
        extra ? STAGE_EXTRA : STAGE_ONE;
    m_Session.stage_character = (uint8_t)('0' + m_Session.stage);
    m_Session.credit_lives = extra ? 3 : (uint8_t)m_Session.options.lives;
    m_Session.credit_bombs = extra ? 2 : (uint8_t)m_Session.options.bombs;
    m_Session.character = CHARACTER_REIMU;
}

void Session_ChooseSelection(const CHARACTER character, const SHOT_TYPE shot)
{
    ASSERT(m_Session.program == PROGRAM_OPENING);
    ASSERT(character >= CHARACTER_REIMU && character < CHARACTER_COUNT);
    ASSERT(shot >= SHOT_A && shot < SHOT_COUNT);
    m_Session.character = character;
    m_Session.shot = shot;
}

void Session_BeginNormal(const CHARACTER character, const SHOT_TYPE shot)
{
    M_Begin(
        STAGE_ONE, (uint8_t)m_Session.options.lives,
        (uint8_t)m_Session.options.bombs, character, shot);
}

void Session_BeginExtra(const CHARACTER character, const SHOT_TYPE shot)
{
    M_Begin(STAGE_EXTRA, 3, 2, character, shot);
}

void Session_PrepareDemo(void)
{
    ASSERT(m_Session.program == PROGRAM_OPENING && !m_Session.demo_prepared);
    const bool wraps = m_Session.demo >= ARRAY_SIZE(m_Demos);
    m_Session.demo = (uint8_t)(wraps ? 1 : m_Session.demo + 1);
    const DEMO *const demo = &m_Demos[m_Session.demo - 1];
    m_Session.stage = STAGE_ONE;
    m_Session.resource_stage = m_Session.demo_stage = demo->stage;
    m_Session.stage_character = (uint8_t)('0' + demo->stage);
    m_Session.credit_lives = m_Session.credit_bombs = 3;
    m_Session.character = demo->character;
    m_Session.shot = demo->shot;
    m_Session.demo_prepared = true;
}

void Session_BeginDemo(void)
{
    ASSERT(m_Session.program == PROGRAM_OPENING && m_Session.demo_prepared);
    m_Session.demo_prepared = false;
    M_Enter(PROGRAM_MAIN);
    Random_Seed(m_Session.seed);
}

void Session_InitGameplay(void)
{
    ASSERT(m_Session.program == PROGRAM_MAIN);
    m_Session.graze = 0;
    m_Session.misses = m_Session.bombs_used = 0;
    m_Session.end_sequence = END_SEQUENCE_IN_GAME;
}

void Session_InitDemo(void)
{
    ASSERT(
        m_Session.program == PROGRAM_MAIN && m_Session.demo != 0
        && m_Session.stage == STAGE_ONE);
    m_Session.stage = m_Session.demo_stage;
    m_Session.stage_character = (uint8_t)('0' + m_Session.stage);
    Random_Seed(318);
}

void Session_SetResources(const uint8_t lives, const uint8_t bombs)
{
    ASSERT(m_Session.program == PROGRAM_MAIN);
    m_Session.lives = lives;
    m_Session.bombs = bombs;
}

void Session_RecordPlayerStatistics(const uint8_t misses, const uint8_t bombs)
{
    ASSERT(m_Session.program == PROGRAM_MAIN);
    m_Session.misses = misses;
    m_Session.bombs_used = bombs;
}

void Session_AddGraze(const uint16_t amount)
{
    ASSERT(m_Session.program == PROGRAM_MAIN);
    m_Session.graze = (uint16_t)(m_Session.graze + amount);
}

void Session_AdvanceStage(void)
{
    ASSERT(m_Session.program == PROGRAM_MAIN);
    m_Session.stage = (STAGE)(uint8_t)(m_Session.stage + 1u);
    m_Session.stage_character++;
}

void Session_SetResourceStage(const STAGE stage)
{
    ASSERT(m_Session.program == PROGRAM_MAIN && stage == m_Session.stage);
    m_Session.resource_stage = stage;
}

void Session_PrepareScore(void)
{
    ASSERT(m_Session.program == PROGRAM_MAIN);
    m_Session.end_sequence = END_SEQUENCE_SCORE;
}

void Session_PrepareEnding(const END_SEQUENCE sequence)
{
    ASSERT(m_Session.program == PROGRAM_MAIN);
    ASSERT(sequence == END_SEQUENCE_GOOD || sequence == END_SEQUENCE_BAD);
    m_Session.end_sequence = sequence;
    m_Session.ending_type = sequence == END_SEQUENCE_GOOD ? '0' : '1';
}

void Session_PrepareExtra(void)
{
    ASSERT(
        m_Session.program == PROGRAM_MAIN && m_Session.stage == STAGE_EXTRA
        && m_Session.resource_stage == STAGE_EXTRA);
    m_Session.end_sequence = END_SEQUENCE_EXTRA;
}

void Session_EndGameplay(
    const RUN_STATISTICS *const statistics, const END_SEQUENCE sequence)
{
    ASSERT(m_Session.program == PROGRAM_MAIN);
    ASSERT(
        sequence == END_SEQUENCE_GOOD || sequence == END_SEQUENCE_BAD
        || sequence == END_SEQUENCE_EXTRA || sequence == END_SEQUENCE_SCORE);
    M_Record(statistics);
    m_Session.end_sequence = sequence;
    if (sequence == END_SEQUENCE_GOOD || sequence == END_SEQUENCE_BAD) {
        m_Session.ending_type = sequence == END_SEQUENCE_GOOD ? '0' : '1';
    }
    M_Enter(PROGRAM_ENDING);
}

void Session_ReturnToOpening(const RUN_STATISTICS *const statistics)
{
    ASSERT(m_Session.program == PROGRAM_MAIN);
    M_Record(statistics);
    M_Enter(PROGRAM_OPENING);
}

void Session_BeginVerdict(void)
{
    ASSERT(m_Session.program == PROGRAM_ENDING);
    Random_Seed(m_Session.seed);
}

void Session_CompleteVerdict(const uint16_t stage_frames)
{
    ASSERT(m_Session.program == PROGRAM_ENDING);
    m_Session.statistics.stage_frames = stage_frames;
}

void Session_EndEnding(void)
{
    ASSERT(m_Session.program == PROGRAM_ENDING);
    M_Enter(PROGRAM_OPENING);
}

void Session_EndOpening(void)
{
    ASSERT(m_Session.program == PROGRAM_OPENING);
    M_Enter(PROGRAM_EXITED);
}
