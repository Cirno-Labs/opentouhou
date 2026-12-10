#include "tests/test.h"
#include "th05/session.h"

#include "core/base/hook.h"
#include "pc98/zun/random.h"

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
