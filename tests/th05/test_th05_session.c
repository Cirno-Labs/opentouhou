#include "tests/test.h"
#include "tests/th05/th05_session.h"
#include "th05/session.h"

#include "core/base/hook.h"
#include "pc98/zun/random.h"

#include <string.h>

static const SETTINGS m_Options = {
    .rank = 2,
    .lives = 5,
    .bombs = 1,
    .bgm = 2,
    .sound_effects = 1,
    .turbo = true,
    .setup_complete = true,
};

static const SESSION *m_Announced;

static void M_Start(void *const arg, void *const data)
{
    m_Announced = data;
}

static void M_Begin(void)
{
    Settings_Set(&m_Options);
    Random_Init(RANDOM_RING_END_CURSOR);
    Session_Init();
}

TEST(init_copies_the_settings_and_clears_the_run)
{
    M_Begin();
    const SESSION *const session = g_Session;
    CHECK_EQ_INT(session->options.rank, 2);
    CHECK_EQ_INT(session->options.lives, 5);
    CHECK_EQ_INT(session->character, CHARACTER_REIMU);
    CHECK_EQ_INT(session->stage, STAGE_ONE);
    CHECK_EQ_INT(session->end_sequence, END_SEQUENCE_SCORE);
    CHECK_EQ_INT(session->seed, 0);
    CHECK_EQ_INT(session->demo, 0);
    CHECK_EQ_INT(g_Random->seed, 1);
    Settings_Reset();
}

TEST(announce_raises_the_start_event_with_the_session)
{
    m_Announced = nullptr;
    CHECK(Result_Ignore(Hook_Subscribe(PROGRAM_EVENT_START, M_Start, nullptr)));
    Session_Init();
    Session_Announce();
    CHECK(m_Announced == g_Session);
    Hook_Clear();
}

// randring_fill writes the ring from its last byte, and the reader's last
// word takes the cursor that follows the ring as its high byte.
TEST(ring_refill_runs_backward_and_ends_on_the_cursor)
{
    M_Begin();
    RANDOM_STATE expected = { 0 };
    RandomState_Seed(&expected, 318);
    const uint16_t first = RandomState_U15(&expected);
    const uint16_t second = RandomState_U15(&expected);
    Random_Seed(318);
    Random_Fill(RANDOM_FILL_BACKWARD);
    Random_Rewind();
    CHECK_EQ_INT(g_Random->ring[255], first & 0xff);
    CHECK_EQ_INT(g_Random->ring[254], second & 0xff);
    for (size_t i = 0; i < 255; i++) {
        Random_RingU16();
    }
    CHECK_EQ_INT(Random_RingU16(), 0xff00 | (first & 0xff));
    CHECK_EQ_INT(g_Random->cursor, 0);
}

TEST(main_starts_on_the_menu_seed)
{
    M_Begin();
    const SESSION *const session = g_Session;
    Session_AdvanceMenuSeed();
    Session_AdvanceMenuSeed();
    Session_AdvanceMenuSeed();
    CHECK_EQ_INT(g_Random->seed, 1);
    CHECK_EQ_INT(Random_U15(), 346);
    CHECK_EQ_INT(session->seed, 3);
    Session_BeginNormal(CHARACTER_YUUKA);
    CHECK_EQ_INT(session->character, CHARACTER_YUUKA);
    CHECK_EQ_INT(session->stage, STAGE_ONE);
    CHECK_EQ_INT(session->credit_lives, 5);
    CHECK_EQ_INT(session->credit_bombs, 1);
    CHECK_EQ_INT(session->end_sequence, END_SEQUENCE_IN_GAME);
    CHECK_EQ_INT(Random_U15(), 1038);
}

TEST(selection_keeps_the_character_and_stops_the_demos)
{
    for (unsigned extra = 0; extra < 2; extra++) {
        M_Begin();
        SESSION *const session = TestSession_Edit();
        session->demo = 3;
        Session_ChooseSelection(CHARACTER_MIMA);
        Random_Seed(123);
        const RANDOM_STATE random = *g_Random;
        SESSION expected = *session;
        expected.stage = expected.resource_stage =
            extra != 0 ? STAGE_EXTRA : STAGE_ONE;
        expected.credit_lives = extra != 0 ? 3 : 5;
        expected.credit_bombs = extra != 0 ? 3 : 1;
        expected.demo = 0;
        Session_PrepareSelection(extra != 0);
        CHECK_EQ_INT(memcmp(session, &expected, sizeof(*session)), 0);
        CHECK_EQ_INT(memcmp(g_Random, &random, sizeof(random)), 0);
        for (CHARACTER character = CHARACTER_REIMU; character < CHARACTER_COUNT;
             character++) {
            expected.character = character;
            Session_ChooseSelection(character);
            CHECK_EQ_INT(memcmp(session, &expected, sizeof(*session)), 0);
        }
    }
}

TEST(selection_of_a_normal_game_clears_the_ending_route)
{
    M_Begin();
    Session_BeginExtra(CHARACTER_REIMU);
    Session_PrepareSelection(true);
    CHECK_EQ_INT(g_Session->end_sequence, END_SEQUENCE_IN_GAME);
    Session_PrepareSelection(false);
    CHECK_EQ_INT(g_Session->end_sequence, END_SEQUENCE_SCORE);
}

TEST(a_new_run_clears_every_score)
{
    M_Begin();
    SESSION *const session = TestSession_Edit();
    memset(session->score, 7, sizeof(session->score));
    memset(session->high_score, 7, sizeof(session->high_score));
    memset(session->stage_scores, 7, sizeof(session->stage_scores));
    Session_BeginExtra(CHARACTER_MARISA);
    CHECK_EQ_INT(session->character, CHARACTER_MARISA);
    CHECK_EQ_INT(session->stage, STAGE_EXTRA);
    CHECK_EQ_INT(session->resource_stage, STAGE_EXTRA);
    CHECK_EQ_INT(session->credit_lives, 3);
    CHECK_EQ_INT(session->credit_bombs, 3);
    static const uint8_t zero[SESSION_STAGE_SCORES][8] = { 0 };
    CHECK_EQ_INT(memcmp(session->score, zero[0], 8), 0);
    CHECK_EQ_INT(memcmp(session->high_score, zero[0], 8), 0);
    CHECK_EQ_INT(memcmp(session->stage_scores, zero, sizeof(zero)), 0);
}
