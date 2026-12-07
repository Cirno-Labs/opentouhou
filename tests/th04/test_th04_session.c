#include "tests/test.h"
#include "th04/session.h"

#include "pc98/zun/random.h"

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
    Session_Init(&m_Options);
    const SESSION *const session = g_Session;
    Session_AdvanceMenuSeed();
    Session_AdvanceMenuSeed();
    Session_AdvanceMenuSeed();
    CHECK_EQ_INT(g_Random->seed, 1);
    CHECK_EQ_INT(Random_U15(), 346);
    CHECK_EQ_INT(session->seed, 3);
    Session_MarkLogoShown();
    Session_BeginNormal(CHARACTER_MARISA, SHOT_B);
    CHECK_EQ_INT(session->program, PROGRAM_MAIN);
    CHECK_EQ_INT(session->credit_lives, 6);
    CHECK_EQ_INT(session->credit_bombs, 0);
    CHECK_EQ_INT(session->lives, 0);
    CHECK_EQ_INT(Random_U15(), 1038);
    Random_Init(RANDOM_RING_END_CURSOR);
    Random_Fill(RANDOM_FILL_BACKWARD);
    Random_Rewind();
    const uint32_t seed = g_Random->seed;
    Random_RingU16();
    Session_AdvanceStage();
    CHECK_EQ_INT(session->stage, STAGE_TWO);
    CHECK_EQ_INT(session->resource_stage, STAGE_ONE);
    CHECK_EQ_INT(session->stage_character, '1');
    CHECK_EQ_INT(g_Random->seed, seed);
    CHECK_EQ_INT(g_Random->cursor, 1);
    Session_SetResourceStage(STAGE_TWO);
    CHECK_EQ_INT(session->resource_stage, STAGE_TWO);
    Session_ReturnToOpening(&m_Statistics);
    CHECK_EQ_INT(session->program, PROGRAM_OPENING);
    CHECK_EQ_INT(g_Random->seed, 1);
    CHECK_EQ_INT(g_Random->cursor, 0);
    CHECK_EQ_INT(session->seed, 3);
    CHECK(session->logo_shown);
    CHECK_EQ_INT(memcmp(session->score, m_Statistics.score, 8), 0);
}

TEST(selection_publishes_entry_and_loadout_without_replacing_op)
{
    for (unsigned extra = 0; extra < 2; extra++) {
        Session_Init(&m_Options);
        const SESSION *const session = g_Session;
        Session_BeginNormal(CHARACTER_MARISA, SHOT_B);
        Session_SetResources(2, 1);
        Session_RecordPlayerStatistics(7, 9);
        Session_AddGraze(500);
        Session_ReturnToOpening(&m_Statistics);
        Session_PrepareDemo();
        Random_Seed(123);
        Random_Init(RANDOM_RING_END_CURSOR);
        Random_Fill(RANDOM_FILL_BACKWARD);
        Random_Rewind();
        Random_RingU16();
        const RANDOM_STATE random = *g_Random;
        SESSION expected = *session;
        expected.stage = expected.resource_stage =
            extra != 0 ? STAGE_EXTRA : STAGE_ONE;
        expected.stage_character = extra != 0 ? '6' : '0';
        expected.credit_lives = extra != 0 ? 3 : 6;
        expected.credit_bombs = extra != 0 ? 2 : 0;
        expected.character = CHARACTER_REIMU;
        Session_PrepareSelection(extra != 0);
        CHECK_EQ_INT(memcmp(session, &expected, sizeof(*session)), 0);
        CHECK_EQ_INT(memcmp(g_Random, &random, sizeof(random)), 0);
        for (CHARACTER character = CHARACTER_REIMU; character < CHARACTER_COUNT;
             character++) {
            for (SHOT_TYPE shot = SHOT_A; shot < SHOT_COUNT; shot++) {
                expected.character = character;
                expected.shot = shot;
                Session_ChooseSelection(character, shot);
                CHECK_EQ_INT(memcmp(session, &expected, sizeof(*session)), 0);
                CHECK_EQ_INT(memcmp(g_Random, &random, sizeof(random)), 0);
            }
        }
    }
}

TEST(ending_is_published_before_main_is_replaced)
{
    Session_Init(&m_Options);
    const SESSION *const session = g_Session;
    Session_AdvanceMenuSeed();
    Session_BeginNormal(CHARACTER_REIMU, SHOT_A);
    Session_InitGameplay();
    Session_SetResources(2, 1);
    Session_RecordPlayerStatistics(4, 5);
    Session_AddGraze(UINT16_MAX);
    Session_AddGraze(2);
    CHECK_EQ_INT(session->graze, 1);
    Random_U15();
    const uint32_t seed = g_Random->seed;
    Session_PrepareEnding(END_SEQUENCE_BAD);
    CHECK_EQ_INT(session->program, PROGRAM_MAIN);
    CHECK_EQ_INT(session->ending_type, '1');
    CHECK_EQ_INT(session->end_sequence, END_SEQUENCE_BAD);
    CHECK_EQ_INT(g_Random->seed, seed);
    Session_EndGameplay(&m_Statistics, END_SEQUENCE_BAD);
    CHECK_EQ_INT(session->program, PROGRAM_ENDING);
    CHECK_EQ_INT(g_Random->seed, 1);
    CHECK_EQ_INT(session->misses, 4);
    CHECK_EQ_INT(session->bombs_used, 5);
    CHECK_EQ_INT(session->graze, 1);
    CHECK_EQ_INT(session->lives, 2);
    CHECK_EQ_INT(session->bombs, 1);
    CHECK_EQ_INT(session->statistics.frames, 90000);
    Random_U15();
    Session_BeginVerdict();
    CHECK_EQ_INT(g_Random->seed, session->seed);
    Session_CompleteVerdict(42);
    CHECK_EQ_INT(session->statistics.stage_frames, 42);
    CHECK_EQ_INT(session->statistics.frames, 90000);
    Session_EndEnding();
    CHECK_EQ_INT(session->program, PROGRAM_OPENING);
    CHECK_EQ_INT(g_Random->seed, 1);
}

TEST(demo_preparation_has_a_separate_live_and_resource_stage)
{
    Session_Init(&m_Options);
    const SESSION *const session = g_Session;
    Session_AdvanceMenuSeed();
    for (size_t i = 0; i < 9; i++) {
        const size_t at = i % ARRAY_SIZE(m_DemoStages);
        Session_PrepareDemo();
        CHECK_EQ_INT(session->program, PROGRAM_OPENING);
        CHECK(session->demo_prepared);
        CHECK_EQ_INT(session->demo, at + 1);
        CHECK_EQ_INT(session->stage, STAGE_ONE);
        CHECK_EQ_INT(session->demo_stage, m_DemoStages[at]);
        CHECK_EQ_INT(session->resource_stage, m_DemoStages[at]);
        CHECK_EQ_INT(session->character, m_DemoCharacters[at]);
        CHECK_EQ_INT(session->shot, m_DemoShots[at]);
        CHECK_EQ_INT(session->credit_lives, 3);
        CHECK_EQ_INT(session->credit_bombs, 3);
        Session_BeginDemo();
        CHECK(!session->demo_prepared);
        CHECK_EQ_INT(session->program, PROGRAM_MAIN);
        CHECK_EQ_INT(session->stage, STAGE_ONE);
        CHECK_EQ_INT(g_Random->seed, 1);
        Session_InitGameplay();
        Session_InitDemo();
        CHECK_EQ_INT(session->stage, m_DemoStages[at]);
        CHECK_EQ_INT(g_Random->seed, 318);
        Session_ReturnToOpening(&m_Statistics);
        CHECK_EQ_INT(session->options.rank, 2);
    }
}

TEST(extra_uses_fixed_resources_and_preserves_the_ending_type)
{
    Session_Init(&m_Options);
    const SESSION *const session = g_Session;
    Session_BeginNormal(CHARACTER_REIMU, SHOT_A);
    Session_PrepareEnding(END_SEQUENCE_BAD);
    Session_EndGameplay(&m_Statistics, END_SEQUENCE_BAD);
    Session_EndEnding();
    Session_BeginExtra(CHARACTER_MARISA, SHOT_B);
    CHECK_EQ_INT(session->stage, STAGE_EXTRA);
    CHECK_EQ_INT(session->resource_stage, STAGE_EXTRA);
    CHECK_EQ_INT(session->credit_lives, 3);
    CHECK_EQ_INT(session->credit_bombs, 2);
    Session_PrepareExtra();
    CHECK_EQ_INT(session->program, PROGRAM_MAIN);
    CHECK_EQ_INT(session->ending_type, '1');
    CHECK_EQ_INT(session->end_sequence, END_SEQUENCE_EXTRA);
    Session_EndGameplay(&m_Statistics, END_SEQUENCE_EXTRA);
    CHECK_EQ_INT(session->ending_type, '1');
    CHECK_EQ_INT(g_Random->seed, 1);
}

TEST(new_gameplay_clears_only_its_resident_counters)
{
    Session_Init(&m_Options);
    const SESSION *const session = g_Session;
    Session_BeginNormal(CHARACTER_REIMU, SHOT_A);
    Session_SetResources(2, 1);
    Session_RecordPlayerStatistics(7, 9);
    Session_AddGraze(500);
    Session_ReturnToOpening(&m_Statistics);
    Session_ApplyOptions(&m_Options);
    Session_CompleteStartup(123, true);
    CHECK_EQ_INT(g_Random->seed, 123);
    Session_BeginNormal(CHARACTER_REIMU, SHOT_B);
    Session_RecordPlayerStatistics(11, 13);
    CHECK_EQ_INT(session->score[0], 1);
    CHECK_EQ_INT(session->graze, 500);
    Session_InitGameplay();
    CHECK_EQ_INT(session->graze, 0);
    CHECK_EQ_INT(session->misses, 0);
    CHECK_EQ_INT(session->bombs_used, 0);
    CHECK_EQ_INT(session->lives, 2);
    CHECK_EQ_INT(session->bombs, 1);
    CHECK_EQ_INT(session->score[0], 1);
    Session_PrepareScore();
    CHECK_EQ_INT(session->end_sequence, END_SEQUENCE_SCORE);
    Session_EndGameplay(&m_Statistics, END_SEQUENCE_SCORE);
    Session_EndEnding();
    Session_EndOpening();
    CHECK_EQ_INT(session->program, PROGRAM_EXITED);
}
