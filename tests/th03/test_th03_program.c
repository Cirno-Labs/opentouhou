#include "tests/test.h"
#include "tests/th03/fakes/data.h"
#include "tests/th03/fakes/music.h"
#include "tests/th03/fakes/saves.h"
#include "th03/input.h"
#include "th03/program.h"

#include "shell/null.h"

TEST(startup_ticks_and_shutdown_repeat)
{
    for (size_t run = 0; run < 2; run++) {
        CHECK(Result_Ignore(g_GameDesc.init()));
        INPUT_SAMPLE samples[2] = {};
        for (size_t i = 0; i < 60; i++) {
            samples[0].frame_microseconds += 16667;
            CHECK(g_GameDesc.tick(samples));
        }
        PROGRAM_VIEW view;
        Program_GetView(&view);
        CHECK(view.initialized);
        CHECK_EQ_INT(view.ticks, 60);
        CHECK_EQ_INT(view.refreshes, 56);
        CHECK_EQ_INT(view.session.paletted[0], 1);
        samples[0].cancel = true;
        CHECK(!g_GameDesc.tick(samples));
        g_GameDesc.shutdown();
        g_GameDesc.shutdown();
        Program_GetView(&view);
        CHECK(!view.initialized);
        CHECK(!g_GameDesc.tick(samples));
        NullShell_CloseFiles();
    }
}

TEST(failed_startup_can_be_shutdown_and_retried)
{
    g_Settings.rank = 4;
    CHECK(!Result_Ignore(g_GameDesc.init()));
    g_GameDesc.shutdown();
    g_Settings.rank = 0;
    CHECK(Result_Ignore(g_GameDesc.init()));
    g_GameDesc.shutdown();
    CHECK_EQ_INT(g_GameDesc.data_file_count, 2);
    CHECK_EQ_STR(g_GameDesc.data_files[0], "夢時空1.DAT");
    CHECK_EQ_STR(g_GameDesc.data_files[1], "夢時空2.DAT");
}

TEST(archive_failure_is_reported_before_the_program_can_tick)
{
    fake_DataFailure = true;
    CHECK(!Result_Ignore(g_GameDesc.init()));
    INPUT_SAMPLE input[2] = {};
    CHECK(!g_GameDesc.tick(input));
    g_GameDesc.shutdown();
    fake_DataFailure = false;
    CHECK(Result_Ignore(g_GameDesc.init()));
    g_GameDesc.shutdown();
    NullShell_CloseFiles();
}

TEST(partially_loaded_assets_can_be_released_and_retried)
{
    fake_MusicFailure = true;
    CHECK(!Result_Ignore(g_GameDesc.init()));
    g_GameDesc.shutdown();
    g_GameDesc.shutdown();
    fake_MusicFailure = false;
    CHECK(Result_Ignore(g_GameDesc.init()));
    g_GameDesc.shutdown();
    NullShell_CloseFiles();
}

TEST(unlocks_are_loaded_into_the_resident_session)
{
    fake_CharactersUnlocked = true;
    CHECK(Result_Ignore(g_GameDesc.init()));
    PROGRAM_VIEW view;
    Program_GetView(&view);
    CHECK(view.session.characters_unlocked);
    g_GameDesc.shutdown();
    fake_CharactersUnlocked = false;
    NullShell_CloseFiles();
}
