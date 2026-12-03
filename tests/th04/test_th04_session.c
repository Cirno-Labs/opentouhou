#include "tests/test.h"
#include "th04/random.h"
#include "th04/session.h"

static const SETTINGS m_Options = {
    .rank = 2,
    .lives = 6,
    .bombs = 0,
    .bgm = 2,
    .sound_effects = 1,
    .turbo = true,
};

static const RUN_STATISTICS m_Statistics = {
    .score = { 1, 2, 3, 4, 5, 6, 7, 8 },
    .stage_frames = 321,
    .items_spawned = 700,
    .items_collected = 600,
    .point_items_collected = 300,
    .max_point_items_collected = 200,
    .enemies_gone = 400,
    .enemies_killed = 350,
    .slow_frames = 80,
    .frames = 90000,
};

static const STAGE m_DemoStages[] = {
    STAGE_FOUR,
    STAGE_ONE,
    STAGE_THREE,
    STAGE_TWO,
};

static const CHARACTER m_DemoCharacters[] = {
    CHARACTER_REIMU,
    CHARACTER_MARISA,
    CHARACTER_REIMU,
    CHARACTER_MARISA,
};

static const SHOT_TYPE m_DemoShots[] = { SHOT_A, SHOT_A, SHOT_B, SHOT_B };

TEST(process_replacement_and_stage_replacement_have_different_rng_lifetimes)
{
    SESSION session;
    Session_Init(&session, &m_Options);
    Session_AdvanceMenuSeed(&session);
    Session_AdvanceMenuSeed(&session);
    Session_AdvanceMenuSeed(&session);
    CHECK_EQ_INT(g_Random->seed, 1);
    CHECK_EQ_INT(Random_Next(), 346);
    CHECK_EQ_INT(session.seed, 3);
    Session_MarkLogoShown(&session);
    Session_BeginNormal(&session, CHARACTER_MARISA, SHOT_B);
    CHECK_EQ_INT(session.program, PROGRAM_MAIN);
    CHECK_EQ_INT(session.credit_lives, 6);
    CHECK_EQ_INT(session.credit_bombs, 0);
    CHECK_EQ_INT(session.lives, 0);
    CHECK_EQ_INT(Random_Next(), 1038);
    Random_Fill();
    const uint32_t seed = g_Random->seed;
    Random_NextRing();
    Session_AdvanceStage(&session);
    CHECK_EQ_INT(session.stage, STAGE_TWO);
    CHECK_EQ_INT(session.resource_stage, STAGE_ONE);
    CHECK_EQ_INT(session.stage_character, '1');
    CHECK_EQ_INT(g_Random->seed, seed);
    CHECK_EQ_INT(g_Random->cursor, 1);
    Session_SetResourceStage(&session, STAGE_TWO);
    CHECK_EQ_INT(session.resource_stage, STAGE_TWO);
    Session_ReturnToOpening(&session, &m_Statistics);
    CHECK_EQ_INT(session.program, PROGRAM_OPENING);
    CHECK_EQ_INT(g_Random->seed, 1);
    CHECK_EQ_INT(g_Random->cursor, 0);
    CHECK_EQ_INT(session.seed, 3);
    CHECK(session.logo_shown);
    CHECK_EQ_INT(memcmp(session.score, m_Statistics.score, 8), 0);
}

TEST(selection_publishes_entry_and_loadout_without_replacing_op)
{
    for (unsigned extra = 0; extra < 2; extra++) {
        SESSION session;
        Session_Init(&session, &m_Options);
        Session_BeginNormal(&session, CHARACTER_MARISA, SHOT_B);
        Session_SetResources(&session, 2, 1);
        Session_RecordPlayerStatistics(&session, 7, 9);
        Session_AddGraze(&session, 500);
        Session_ReturnToOpening(&session, &m_Statistics);
        Session_PrepareDemo(&session);
        Random_Seed(123);
        Random_Fill();
        Random_NextRing();
        const RANDOM_STATE random = *g_Random;
        SESSION expected = session;
        expected.stage = expected.resource_stage =
            extra != 0 ? STAGE_EXTRA : STAGE_ONE;
        expected.stage_character = extra != 0 ? '6' : '0';
        expected.credit_lives = extra != 0 ? 3 : 6;
        expected.credit_bombs = extra != 0 ? 2 : 0;
        expected.character = CHARACTER_REIMU;
        Session_PrepareSelection(&session, extra != 0);
        CHECK_EQ_INT(memcmp(&session, &expected, sizeof(session)), 0);
        CHECK_EQ_INT(memcmp(g_Random, &random, sizeof(random)), 0);
        for (CHARACTER character = CHARACTER_REIMU; character < CHARACTER_COUNT;
             character++) {
            for (SHOT_TYPE shot = SHOT_A; shot < SHOT_COUNT; shot++) {
                expected.character = character;
                expected.shot = shot;
                Session_ChooseSelection(&session, character, shot);
                CHECK_EQ_INT(memcmp(&session, &expected, sizeof(session)), 0);
                CHECK_EQ_INT(memcmp(g_Random, &random, sizeof(random)), 0);
            }
        }
    }
}

TEST(ending_is_published_before_main_is_replaced)
{
    SESSION session;
    Session_Init(&session, &m_Options);
    Session_AdvanceMenuSeed(&session);
    Session_BeginNormal(&session, CHARACTER_REIMU, SHOT_A);
    Session_InitGameplay(&session);
    Session_SetResources(&session, 2, 1);
    Session_RecordPlayerStatistics(&session, 4, 5);
    Session_AddGraze(&session, UINT16_MAX);
    Session_AddGraze(&session, 2);
    CHECK_EQ_INT(session.graze, 1);
    Random_Next();
    const uint32_t seed = g_Random->seed;
    Session_PrepareEnding(&session, END_SEQUENCE_BAD);
    CHECK_EQ_INT(session.program, PROGRAM_MAIN);
    CHECK_EQ_INT(session.ending_type, '1');
    CHECK_EQ_INT(session.end_sequence, END_SEQUENCE_BAD);
    CHECK_EQ_INT(g_Random->seed, seed);
    Session_EndGameplay(&session, &m_Statistics, END_SEQUENCE_BAD);
    CHECK_EQ_INT(session.program, PROGRAM_ENDING);
    CHECK_EQ_INT(g_Random->seed, 1);
    CHECK_EQ_INT(session.misses, 4);
    CHECK_EQ_INT(session.bombs_used, 5);
    CHECK_EQ_INT(session.graze, 1);
    CHECK_EQ_INT(session.lives, 2);
    CHECK_EQ_INT(session.bombs, 1);
    CHECK_EQ_INT(session.statistics.frames, 90000);
    Random_Next();
    Session_BeginVerdict(&session);
    CHECK_EQ_INT(g_Random->seed, session.seed);
    Session_CompleteVerdict(&session, 42);
    CHECK_EQ_INT(session.statistics.stage_frames, 42);
    CHECK_EQ_INT(session.statistics.frames, 90000);
    Session_EndEnding(&session);
    CHECK_EQ_INT(session.program, PROGRAM_OPENING);
    CHECK_EQ_INT(g_Random->seed, 1);
}

TEST(demo_preparation_has_a_separate_live_and_resource_stage)
{
    SESSION session;
    Session_Init(&session, &m_Options);
    Session_AdvanceMenuSeed(&session);
    for (size_t i = 0; i < 9; i++) {
        const size_t at = i % ARRAY_SIZE(m_DemoStages);
        Session_PrepareDemo(&session);
        CHECK_EQ_INT(session.program, PROGRAM_OPENING);
        CHECK(session.demo_prepared);
        CHECK_EQ_INT(session.demo, at + 1);
        CHECK_EQ_INT(session.stage, STAGE_ONE);
        CHECK_EQ_INT(session.demo_stage, m_DemoStages[at]);
        CHECK_EQ_INT(session.resource_stage, m_DemoStages[at]);
        CHECK_EQ_INT(session.character, m_DemoCharacters[at]);
        CHECK_EQ_INT(session.shot, m_DemoShots[at]);
        CHECK_EQ_INT(session.credit_lives, 3);
        CHECK_EQ_INT(session.credit_bombs, 3);
        Session_BeginDemo(&session);
        CHECK(!session.demo_prepared);
        CHECK_EQ_INT(session.program, PROGRAM_MAIN);
        CHECK_EQ_INT(session.stage, STAGE_ONE);
        CHECK_EQ_INT(g_Random->seed, 1);
        Session_InitGameplay(&session);
        Session_InitDemo(&session);
        CHECK_EQ_INT(session.stage, m_DemoStages[at]);
        CHECK_EQ_INT(g_Random->seed, 318);
        Session_ReturnToOpening(&session, &m_Statistics);
        CHECK_EQ_INT(session.options.rank, 2);
    }
}

TEST(extra_uses_fixed_resources_and_preserves_the_ending_type)
{
    SESSION session;
    Session_Init(&session, &m_Options);
    Session_BeginNormal(&session, CHARACTER_REIMU, SHOT_A);
    Session_PrepareEnding(&session, END_SEQUENCE_BAD);
    Session_EndGameplay(&session, &m_Statistics, END_SEQUENCE_BAD);
    Session_EndEnding(&session);
    Session_BeginExtra(&session, CHARACTER_MARISA, SHOT_B);
    CHECK_EQ_INT(session.stage, STAGE_EXTRA);
    CHECK_EQ_INT(session.resource_stage, STAGE_EXTRA);
    CHECK_EQ_INT(session.credit_lives, 3);
    CHECK_EQ_INT(session.credit_bombs, 2);
    Session_PrepareExtra(&session);
    CHECK_EQ_INT(session.program, PROGRAM_MAIN);
    CHECK_EQ_INT(session.ending_type, '1');
    CHECK_EQ_INT(session.end_sequence, END_SEQUENCE_EXTRA);
    Session_EndGameplay(&session, &m_Statistics, END_SEQUENCE_EXTRA);
    CHECK_EQ_INT(session.ending_type, '1');
    CHECK_EQ_INT(g_Random->seed, 1);
}

TEST(new_gameplay_clears_only_its_resident_counters)
{
    SESSION session;
    Session_Init(&session, &m_Options);
    Session_BeginNormal(&session, CHARACTER_REIMU, SHOT_A);
    Session_SetResources(&session, 2, 1);
    Session_RecordPlayerStatistics(&session, 7, 9);
    Session_AddGraze(&session, 500);
    Session_ReturnToOpening(&session, &m_Statistics);
    Session_ApplyOptions(&session, &m_Options);
    Session_CompleteStartup(&session, 123, true);
    CHECK_EQ_INT(g_Random->seed, 123);
    Session_BeginNormal(&session, CHARACTER_REIMU, SHOT_B);
    Session_RecordPlayerStatistics(&session, 11, 13);
    CHECK_EQ_INT(session.score[0], 1);
    CHECK_EQ_INT(session.graze, 500);
    Session_InitGameplay(&session);
    CHECK_EQ_INT(session.graze, 0);
    CHECK_EQ_INT(session.misses, 0);
    CHECK_EQ_INT(session.bombs_used, 0);
    CHECK_EQ_INT(session.lives, 2);
    CHECK_EQ_INT(session.bombs, 1);
    CHECK_EQ_INT(session.score[0], 1);
    Session_PrepareScore(&session);
    CHECK_EQ_INT(session.end_sequence, END_SEQUENCE_SCORE);
    Session_EndGameplay(&session, &m_Statistics, END_SEQUENCE_SCORE);
    Session_EndEnding(&session);
    Session_EndOpening(&session);
    CHECK_EQ_INT(session.program, PROGRAM_EXITED);
}
