#include "tests/host_fake.h"
#include "tests/test.h"
#include "tests/test_strings.h"
#include "tests/th05/fakes/data.h"
#include "th05/display/text.h"
#include "th05/display/video.h"
#include "th05/input.h"
#include "th05/program.h"
#include "th05/session.h"
#include "th05/settings.h"
#include "th05/wait.h"

#include "core/base/hook.h"
#include "pc98/zun/palette.h"

static RESULT M_Init(void)
{
    TestStrings_UseInHost(FakeHost_Edit());
    return g_GameDesc.init();
}

static int32_t m_Starts;

static void M_Start(void *const arg, void *const data)
{
    const SESSION *const session = data;
    CHECK(session == g_Session);
    m_Starts++;
}

TEST(host_runs_the_opening_until_the_host_quits)
{
    CHECK_EQ_STR(g_GameDesc.id, "th05");
    CHECK_EQ_INT(g_GameDesc.logical_width, 640);
    CHECK_EQ_INT(g_GameDesc.logical_height, 400);
    CHECK(g_GameDesc.input_schema != nullptr);
    CHECK(g_GameDesc.input_schema->size != 0);
    CHECK_EQ_INT(g_GameDesc.input_schema->players, 1);
    m_Starts = 0;
    CHECK(Result_Ignore(Hook_Subscribe(PROGRAM_EVENT_START, M_Start, nullptr)));
    CHECK(Result_Ignore(M_Init()));
    CHECK_EQ_INT(m_Starts, 1);
    const INPUT_SAMPLE input = { .focus = true };
    CHECK(g_GameDesc.tick(&input));
    CHECK(g_GameDesc.tick(&input));
    g_GameDesc.shutdown();
    g_GameDesc.shutdown();
    CHECK(Result_Ignore(M_Init()));
    CHECK_EQ_INT(m_Starts, 2);
    g_GameDesc.shutdown();
    Hook_Clear();
}

TEST(host_requires_the_three_original_archives)
{
    CHECK_EQ_INT(g_GameDesc.data_file_count, 3);
    CHECK_EQ_STR(g_GameDesc.data_files[0], "怪綺談1.DAT");
    CHECK_EQ_STR(g_GameDesc.data_files[1], "怪綺談2.DAT");
    CHECK_EQ_STR(g_GameDesc.data_files[2], "MUSIC.DAT");
}

TEST(host_imports_the_factory_options_without_original_files)
{
    CHECK(Result_Ignore(M_Init()));
    CHECK_EQ_INT(g_Settings->bombs, 3);
    CHECK_EQ_INT(g_Settings->bgm, 1);
    CHECK(!g_Settings->setup_complete);
    CHECK_EQ_INT(g_Session->options.bombs, 3);
    CHECK_EQ_INT(g_Session->options.bgm, 1);
    g_GameDesc.shutdown();
}

TEST(host_rejects_invalid_settings_and_unwinds)
{
    const SETTINGS saved = *g_Settings;
    SETTINGS settings = saved;
    settings.bombs = 4;
    Settings_Set(&settings);
    CHECK(!Result_Ignore(M_Init()));
    g_GameDesc.shutdown();
    settings = saved;
    settings.lives = 0;
    Settings_Set(&settings);
    CHECK(!Result_Ignore(M_Init()));
    g_GameDesc.shutdown();
    Settings_Set(&saved);
    CHECK(Result_Ignore(M_Init()));
    g_GameDesc.shutdown();
}

TEST(host_owns_the_pages_and_shows_the_stock_palette)
{
    CHECK(Result_Ignore(M_Init()));
    CHECK(g_Video->pages[0] != nullptr);
    CHECK(g_Video->pages[1] != nullptr);
    CHECK_EQ_INT(g_Palette->tone, 100);
    CHECK_EQ_INT(g_Video->palette[1].red, 0);
    CHECK_EQ_INT(g_Video->palette[1].blue, 255);
    CHECK_EQ_INT(g_Video->palette[7].green, 255);
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    CHECK_EQ_INT(g_WaitVSync->edges, 0);
    g_GameDesc.shutdown();
    CHECK(g_Video->pages[0] == nullptr);
    CHECK(!Wait_HandlerInstalled());
}

TEST(text_blink_follows_the_original_s_refresh_count)
{
    CHECK(Result_Ignore(M_Init()));
    INPUT_SAMPLE input = { .focus = true };
    CHECK(g_GameDesc.tick(&input));
    CHECK_EQ_INT(g_Text->blink_frame, 2);
    input.scanout_microseconds = 2220843;
    CHECK(g_GameDesc.tick(&input));
    CHECK_EQ_INT(g_Text->blink_frame, 127);
    input.scanout_microseconds = 2220844;
    CHECK(g_GameDesc.tick(&input));
    CHECK_EQ_INT(g_Text->blink_frame, 0);
    input.scanout_microseconds = 1865600000;
    CHECK(g_GameDesc.tick(&input));
    CHECK_EQ_INT(g_Text->blink_frame, 49);
    g_GameDesc.shutdown();
}

TEST(archive_errors_leave_shutdown_and_retry_valid)
{
    FakeData_FailMount(true);
    CHECK(!Result_Ignore(M_Init()));
    CHECK(g_Video->pages[0] == nullptr);
    g_GameDesc.shutdown();
    FakeData_FailMount(false);
    CHECK(Result_Ignore(M_Init()));
    g_GameDesc.shutdown();
}
