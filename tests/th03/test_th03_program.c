#include "tests/shell_fake.h"
#include "tests/test.h"
#include "tests/th03/fakes/data.h"
#include "tests/th03/fakes/saves.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/hooks.h"
#include "th03/input.h"
#include "th03/program.h"

#include "shell/null.h"

static size_t m_Starts;
static size_t m_Edges;

static void M_Start(void *const context, SESSION *const session)
{
    m_Starts++;
    session->seed = 0x12345678;
}

static void M_VSync(void *const context)
{
    PROGRAM_VIEW view;
    Program_GetView(&view);
    CHECK_EQ_INT(view.count1, 0);
    CHECK_EQ_INT(view.count2, m_Edges);
    CHECK_EQ_INT(view.refreshes, m_Edges);
    CHECK_EQ_INT(view.session.seed, 0x12345678);
    CHECK_EQ_INT(view.input.players[0], 0);
    CHECK_EQ_INT(view.input.players[1], 0);
    m_Edges++;
}

TEST(startup_ticks_and_shutdown_repeat)
{
    for (size_t run = 0; run < 2; run++) {
        FakeShell_Reset();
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
        CHECK_EQ_INT(g_Text->blink_frame, 56);
        CHECK_EQ_INT(g_Video->mode, VIDEO_400_LINES);
        CHECK_EQ_INT(view.session.paletted[0], 0);
        for (size_t i = 0; i < 150; i++) {
            CHECK(g_GameDesc.tick(samples));
        }
        Program_GetView(&view);
        CHECK_EQ_INT(view.opening.phase, OPENING_IDLE);
        samples[0].cancel = true;
        bool running = true;
        for (size_t i = 0; i < 30 && running; i++) {
            running = g_GameDesc.tick(samples);
        }
        CHECK(!running);
        CHECK_EQ_INT(g_FakeShell.save_settings_requests, 1);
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

TEST(music_load_failure_can_be_shutdown_and_retried)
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

TEST(replay_hooks_start_once_and_sample_before_each_delivered_edge)
{
    m_Starts = 0;
    m_Edges = 0;
    Hooks_Set((HOOKS) { .on_start = M_Start, .on_vsync = M_VSync });
    CHECK(Result_Ignore(g_GameDesc.init()));
    INPUT_SAMPLE samples[2] = {};
    samples[0].p1_up = true;
    samples[0].shot = true;
    samples[0].p2_down = true;
    samples[0].p2_bomb = true;
    for (size_t frame = 0; frame < 60; frame++) {
        CHECK(g_GameDesc.tick(samples));
    }
    CHECK_EQ_INT(m_Starts, 1);
    CHECK_EQ_INT(m_Edges, 56);
    g_GameDesc.shutdown();
    Hooks_Set((HOOKS) {});
    NullShell_CloseFiles();
}

static void M_StartVersus(void *const context, SESSION *const session)
{
    session->mode = SESSION_TWO_PLAYER;
    session->demo = 0;
}

TEST(versus_restart_skips_title_and_cancel_returns_to_cold_title)
{
    FakeShell_Reset();
    Hooks_Set((HOOKS) { .on_start = M_StartVersus });
    CHECK(Result_Ignore(g_GameDesc.init()));
    INPUT_SAMPLE input[2] = {};
    CHECK(g_GameDesc.tick(input));
    PROGRAM_VIEW view;
    Program_GetView(&view);
    CHECK_EQ_INT(view.scene, PROGRAM_SELECTION);
    CHECK_EQ_INT(view.selection.kind, SELECTION_TWO_PLAYER);
    CHECK(!view.session.cpu[0]);
    CHECK(!view.session.cpu[1]);
    input[0].cancel = true;
    for (size_t i = 0; i < 55; i++) {
        CHECK(g_GameDesc.tick(input));
    }
    Program_GetView(&view);
    CHECK_EQ_INT(view.scene, PROGRAM_TITLE_MENU);
    CHECK_EQ_INT(view.session.mode, SESSION_NONE);
    CHECK(view.session.fast_title);
    CHECK_EQ_INT(view.opening.phase, OPENING_TITLE);
    g_GameDesc.shutdown();
    Hooks_Set((HOOKS) {});
    NullShell_CloseFiles();
}

TEST(main_story_handoff_and_cancel_resume_the_opening_process)
{
    FakeShell_Reset();
    CHECK(Result_Ignore(g_GameDesc.init()));
    INPUT_SAMPLE input[2] = {};
    for (size_t i = 0; i < 210; i++) {
        CHECK(g_GameDesc.tick(input));
    }
    input[0].ok = true;
    PROGRAM_VIEW view;
    for (size_t i = 0; i < 30; i++) {
        CHECK(g_GameDesc.tick(input));
    }
    Program_GetView(&view);
    CHECK_EQ_INT(view.scene, PROGRAM_SELECTION);
    CHECK_EQ_INT(view.selection.kind, SELECTION_STORY);
    CHECK_EQ_INT(view.session.mode, SESSION_STORY);
    CHECK_EQ_INT(view.session.paletted[1], 255);
    CHECK(view.session.cpu[1]);
    CHECK(!view.session.cpu[0]);
    input[0].ok = false;
    input[0].cancel = true;
    for (size_t i = 0; i < 45; i++) {
        CHECK(g_GameDesc.tick(input));
    }
    Program_GetView(&view);
    CHECK_EQ_INT(view.scene, PROGRAM_TITLE_MENU);
    CHECK_EQ_INT(view.session.mode, SESSION_STORY);
    CHECK(view.session.fast_title);
    g_GameDesc.shutdown();
    NullShell_CloseFiles();
}

TEST(story_selection_completes_into_mainl_with_a_fresh_clock_and_input)
{
    FakeShell_Reset();
    CHECK(Result_Ignore(g_GameDesc.init()));
    INPUT_SAMPLE input[2] = {};
    for (size_t i = 0; i < 210; i++) {
        CHECK(g_GameDesc.tick(input));
    }
    input[0].ok = true;
    for (size_t i = 0; i < 30; i++) {
        CHECK(g_GameDesc.tick(input));
    }
    input[0].ok = false;
    input[0].shot = true;
    PROGRAM_VIEW view;
    Program_GetView(&view);
    CHECK_EQ_INT(view.scene, PROGRAM_SELECTION);
    for (size_t i = 0; i < 200 && view.scene == PROGRAM_SELECTION; i++) {
        CHECK(g_GameDesc.tick(input));
        Program_GetView(&view);
    }
    CHECK_EQ_INT(view.scene, PROGRAM_STAGE_INTRO);
    CHECK_EQ_INT(view.program, PROGRAM_MAINL);
    CHECK_EQ_INT(view.session.paletted[0], 1);
    CHECK_EQ_INT(view.session.paletted[1], view.session.opponents[0]);
    CHECK(Session_Character(view.session.paletted[1]) >= 0);
    CHECK_EQ_INT(view.count1, 0);
    CHECK_EQ_INT(view.count2, 0);
    CHECK_EQ_INT(view.input.single, 0);
    CHECK_EQ_INT(view.input.players[0], 0);
    CHECK_EQ_INT(g_FakeShell.save_settings_requests, 1);
    g_GameDesc.shutdown();
    NullShell_CloseFiles();
}
