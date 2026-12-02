#include "tests/test.h"
#include "tests/th04/fakes/data.h"
#include "tests/th04/fakes/present.h"
#include "th04/display/video.h"
#include "th04/program.h"
#include "th04/settings.h"

#include "shell/null/files.h"

TEST(host_initializes_and_returns_without_a_fabricated_scene)
{
    CHECK_EQ_STR(g_GameDesc.id, "th04");
    CHECK_EQ_INT(g_GameDesc.logical_width, 640);
    CHECK_EQ_INT(g_GameDesc.logical_height, 400);
    CHECK(g_GameDesc.input_schema != nullptr);
    CHECK(g_GameDesc.input_schema->size != 0);
    CHECK_EQ_INT(g_GameDesc.input_schema->players, 1);
    CHECK_EQ_INT(g_GameDesc.data_file_count, 2);
    CHECK_EQ_STR(g_GameDesc.data_files[0], "幻想郷ED.DAT");
    CHECK_EQ_STR(g_GameDesc.data_files[1], "東方幻想.郷");
    CHECK(Result_Ignore(g_GameDesc.init()));
    const INPUT_SAMPLE input = { .up_right = true, .focus = true };
    CHECK(g_GameDesc.tick(&input));
    CHECK(!g_GameDesc.tick(&input));
    CHECK_EQ_INT(FakePresent_GetDrawCount(), 2);
    PROGRAM_VIEW view;
    Program_GetView(&view);
    CHECK_EQ_INT(view.input.actions, GAME_KEY_UP_RIGHT);
    CHECK(view.input.focus);
    CHECK_EQ_INT(view.clock.edges, 1);
    CHECK_EQ_INT(view.clock.count1, 1);
    CHECK_EQ_INT(view.random_seed, 1);
    g_GameDesc.shutdown();
    g_GameDesc.shutdown();
    CHECK(Result_Ignore(g_GameDesc.init()));
    g_GameDesc.shutdown();
    NullShell_CloseFiles();
}

TEST(host_rejects_invalid_settings_before_initialization)
{
    const SETTINGS saved = g_Settings;
    g_Settings.rank = 4;
    CHECK(!Result_Ignore(g_GameDesc.init()));
    g_GameDesc.shutdown();
    g_Settings = saved;
    g_Settings.lives = 0;
    CHECK(!Result_Ignore(g_GameDesc.init()));
    g_GameDesc.shutdown();
    g_Settings = saved;
    CHECK(Result_Ignore(g_GameDesc.init()));
    g_GameDesc.shutdown();
    NullShell_CloseFiles();
}

TEST(archive_errors_leave_shutdown_and_retry_valid)
{
    FakeData_FailMount(true);
    CHECK(!Result_Ignore(g_GameDesc.init()));
    g_GameDesc.shutdown();
    FakeData_FailMount(false);
    CHECK(Result_Ignore(g_GameDesc.init()));
    g_GameDesc.shutdown();
    NullShell_CloseFiles();
}

TEST(presentation_failure_releases_video_and_allows_retry)
{
    FakePresent_FailInit(true);
    CHECK(!Result_Ignore(g_GameDesc.init()));
    CHECK(g_Video->pages[0] == nullptr);
    CHECK(g_Video->pages[1] == nullptr);
    g_GameDesc.shutdown();
    FakePresent_FailInit(false);
    CHECK(Result_Ignore(g_GameDesc.init()));
    CHECK(g_Video->pages[0] != nullptr);
    g_GameDesc.shutdown();
    CHECK(g_Video->pages[0] == nullptr);
    NullShell_CloseFiles();
}
