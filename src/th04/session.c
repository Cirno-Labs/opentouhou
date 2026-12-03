#include "th04/session.h"

#include "th04/random.h"

#include "core/base/assert.h"

#include <string.h>

typedef struct {
    STAGE stage;
    CHARACTER character;
    SHOT_TYPE shot;
} DEMO;

static const DEMO m_Demos[] = {
    { STAGE_FOUR, CHARACTER_REIMU, SHOT_A },
    { STAGE_ONE, CHARACTER_MARISA, SHOT_A },
    { STAGE_THREE, CHARACTER_REIMU, SHOT_B },
    { STAGE_TWO, CHARACTER_MARISA, SHOT_B },
};

static void M_Enter(SESSION *const session, const PROGRAM_KIND program)
{
    session->program = program;
    Random_Reset();
}

static void M_Begin(
    SESSION *const session, const STAGE stage, const uint8_t lives,
    const uint8_t bombs, const CHARACTER character, const SHOT_TYPE shot)
{
    ASSERT(session->program == PROGRAM_OPENING);
    ASSERT(character >= CHARACTER_REIMU && character < CHARACTER_COUNT);
    ASSERT(shot >= SHOT_A && shot < SHOT_COUNT);
    session->stage = session->resource_stage = session->demo_stage = stage;
    session->stage_character = (uint8_t)('0' + stage);
    session->credit_lives = lives;
    session->credit_bombs = bombs;
    session->character = character;
    session->shot = shot;
    session->demo = 0;
    session->misses = session->bombs_used = 0;
    session->end_sequence = END_SEQUENCE_IN_GAME;
    M_Enter(session, PROGRAM_MAIN);
    Random_Seed(session->seed);
}

static void M_Record(
    SESSION *const session, const RUN_STATISTICS *const statistics)
{
    memcpy(session->score, statistics->score, sizeof(session->score));
    session->statistics = *statistics;
}

void Session_Init(SESSION *const session, const SETTINGS *const settings)
{
    memset(session, 0, sizeof(*session));
    session->options = *settings;
    session->program = PROGRAM_OPENING;
    session->stage_character = session->ending_type = '0';
    Random_Reset();
}

void Session_ApplyOptions(
    SESSION *const session, const SETTINGS *const settings)
{
    ASSERT(session->program == PROGRAM_OPENING);
    session->options = *settings;
}

void Session_AdvanceMenuSeed(SESSION *const session)
{
    ASSERT(session->program == PROGRAM_OPENING);
    session->seed++;
}

void Session_MarkLogoShown(SESSION *const session)
{
    ASSERT(session->program == PROGRAM_OPENING);
    session->logo_shown = true;
}

void Session_CompleteStartup(
    SESSION *const session, const uint32_t seed, const bool logo_shown)
{
    ASSERT(session->program == PROGRAM_OPENING);
    Random_Seed(seed);
    session->logo_shown |= logo_shown;
}

void Session_PrepareSelection(SESSION *const session, const bool extra)
{
    ASSERT(session->program == PROGRAM_OPENING);
    session->stage = session->resource_stage = extra ? STAGE_EXTRA : STAGE_ONE;
    session->stage_character = (uint8_t)('0' + session->stage);
    session->credit_lives = extra ? 3 : (uint8_t)session->options.lives;
    session->credit_bombs = extra ? 2 : (uint8_t)session->options.bombs;
    session->character = CHARACTER_REIMU;
}

void Session_ChooseSelection(
    SESSION *const session, const CHARACTER character, const SHOT_TYPE shot)
{
    ASSERT(session->program == PROGRAM_OPENING);
    ASSERT(character >= CHARACTER_REIMU && character < CHARACTER_COUNT);
    ASSERT(shot >= SHOT_A && shot < SHOT_COUNT);
    session->character = character;
    session->shot = shot;
}

void Session_BeginNormal(
    SESSION *const session, const CHARACTER character, const SHOT_TYPE shot)
{
    M_Begin(
        session, STAGE_ONE, (uint8_t)session->options.lives,
        (uint8_t)session->options.bombs, character, shot);
}

void Session_BeginExtra(
    SESSION *const session, const CHARACTER character, const SHOT_TYPE shot)
{
    M_Begin(session, STAGE_EXTRA, 3, 2, character, shot);
}

void Session_PrepareDemo(SESSION *const session)
{
    ASSERT(session->program == PROGRAM_OPENING && !session->demo_prepared);
    session->demo =
        (uint8_t)(session->demo >= ARRAY_SIZE(m_Demos) ? 1 : session->demo + 1);
    const DEMO *const demo = &m_Demos[session->demo - 1];
    session->stage = STAGE_ONE;
    session->resource_stage = session->demo_stage = demo->stage;
    session->stage_character = (uint8_t)('0' + demo->stage);
    session->credit_lives = session->credit_bombs = 3;
    session->character = demo->character;
    session->shot = demo->shot;
    session->demo_prepared = true;
}

void Session_BeginDemo(SESSION *const session)
{
    ASSERT(session->program == PROGRAM_OPENING && session->demo_prepared);
    session->demo_prepared = false;
    M_Enter(session, PROGRAM_MAIN);
    Random_Seed(session->seed);
}

void Session_InitGameplay(SESSION *const session)
{
    ASSERT(session->program == PROGRAM_MAIN);
    session->graze = 0;
    session->misses = session->bombs_used = 0;
    session->end_sequence = END_SEQUENCE_IN_GAME;
}

void Session_InitDemo(SESSION *const session)
{
    ASSERT(
        session->program == PROGRAM_MAIN && session->demo != 0
        && session->stage == STAGE_ONE);
    session->stage = session->demo_stage;
    session->stage_character = (uint8_t)('0' + session->stage);
    Random_Seed(318);
}

void Session_SetResources(
    SESSION *const session, const uint8_t lives, const uint8_t bombs)
{
    ASSERT(session->program == PROGRAM_MAIN);
    session->lives = lives;
    session->bombs = bombs;
}

void Session_RecordPlayerStatistics(
    SESSION *const session, const uint8_t misses, const uint8_t bombs)
{
    ASSERT(session->program == PROGRAM_MAIN);
    session->misses = misses;
    session->bombs_used = bombs;
}

void Session_AddGraze(SESSION *const session, const uint16_t amount)
{
    ASSERT(session->program == PROGRAM_MAIN);
    session->graze = (uint16_t)(session->graze + amount);
}

void Session_AdvanceStage(SESSION *const session)
{
    ASSERT(session->program == PROGRAM_MAIN);
    session->stage = (STAGE)(uint8_t)(session->stage + 1u);
    session->stage_character++;
}

void Session_SetResourceStage(SESSION *const session, const STAGE stage)
{
    ASSERT(session->program == PROGRAM_MAIN && stage == session->stage);
    session->resource_stage = stage;
}

void Session_PrepareScore(SESSION *const session)
{
    ASSERT(session->program == PROGRAM_MAIN);
    session->end_sequence = END_SEQUENCE_SCORE;
}

void Session_PrepareEnding(SESSION *const session, const END_SEQUENCE sequence)
{
    ASSERT(session->program == PROGRAM_MAIN);
    ASSERT(sequence == END_SEQUENCE_GOOD || sequence == END_SEQUENCE_BAD);
    session->end_sequence = sequence;
    session->ending_type = sequence == END_SEQUENCE_GOOD ? '0' : '1';
}

void Session_PrepareExtra(SESSION *const session)
{
    ASSERT(
        session->program == PROGRAM_MAIN && session->stage == STAGE_EXTRA
        && session->resource_stage == STAGE_EXTRA);
    session->end_sequence = END_SEQUENCE_EXTRA;
}

void Session_EndGameplay(
    SESSION *const session, const RUN_STATISTICS *const statistics,
    const END_SEQUENCE sequence)
{
    ASSERT(session->program == PROGRAM_MAIN);
    ASSERT(
        sequence == END_SEQUENCE_GOOD || sequence == END_SEQUENCE_BAD
        || sequence == END_SEQUENCE_EXTRA || sequence == END_SEQUENCE_SCORE);
    M_Record(session, statistics);
    session->end_sequence = sequence;
    if (sequence == END_SEQUENCE_GOOD || sequence == END_SEQUENCE_BAD) {
        session->ending_type = sequence == END_SEQUENCE_GOOD ? '0' : '1';
    }
    M_Enter(session, PROGRAM_ENDING);
}

void Session_ReturnToOpening(
    SESSION *const session, const RUN_STATISTICS *const statistics)
{
    ASSERT(session->program == PROGRAM_MAIN);
    M_Record(session, statistics);
    M_Enter(session, PROGRAM_OPENING);
}

void Session_BeginVerdict(SESSION *const session)
{
    ASSERT(session->program == PROGRAM_ENDING);
    Random_Seed(session->seed);
}

void Session_CompleteVerdict(
    SESSION *const session, const uint16_t stage_frames)
{
    ASSERT(session->program == PROGRAM_ENDING);
    session->statistics.stage_frames = stage_frames;
}

void Session_EndEnding(SESSION *const session)
{
    ASSERT(session->program == PROGRAM_ENDING);
    M_Enter(session, PROGRAM_OPENING);
}

void Session_EndOpening(SESSION *const session)
{
    ASSERT(session->program == PROGRAM_OPENING);
    M_Enter(session, PROGRAM_EXITED);
}
