#include "tests/test.h"
#include "th05/session.h"

#include "core/base/hook.h"

static const SESSION *m_Announced;

static void M_Start(void *const arg, void *const data)
{
    m_Announced = data;
}

TEST(init_copies_the_settings_and_clears_the_run)
{
    SETTINGS settings = *g_Settings;
    settings.rank = 3;
    settings.lives = 5;
    Settings_Set(&settings);
    Session_Init();
    CHECK_EQ_INT(g_Session->options.rank, 3);
    CHECK_EQ_INT(g_Session->options.lives, 5);
    CHECK_EQ_INT(g_Session->character, CHARACTER_REIMU);
    CHECK_EQ_INT(g_Session->stage, STAGE_ONE);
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
