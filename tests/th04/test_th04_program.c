#include "tests/test.h"
#include "tests/th04/fakes/audio_output.h"
#include "tests/th04/fakes/data.h"
#include "tests/th04/fakes/dialogue.h"
#include "tests/th04/fakes/ending.h"
#include "tests/th04/fakes/fonts.h"
#include "tests/th04/fakes/game_over.h"
#include "tests/th04/fakes/gameplay.h"
#include "tests/th04/fakes/music_room.h"
#include "tests/th04/fakes/opening.h"
#include "tests/th04/fakes/present.h"
#include "tests/th04/fakes/registration.h"
#include "tests/th04/fakes/scores.h"
#include "tests/th04/fakes/selection.h"
#include "th04/display/text.h"
#include "th04/display/video.h"
#include "th04/hooks.h"
#include "th04/input.h"
#include "th04/program.h"
#include "th04/settings.h"

#include "shell/null/files.h"

static unsigned m_Edges;
static uint64_t m_Frame;
static FAKE_OPENING_STEP m_HookSteps[128];

static void M_VSync(void *const context)
{
    CHECK(m_Edges < ARRAY_SIZE(m_HookSteps));
    m_HookSteps[m_Edges] = FakeOpening_Observe();
    m_Edges++;
}

static void M_Reset(void)
{
    FakeGameplay_Reset();
    FakeDialogue_Reset();
    FakeGameOver_Reset();
    FakeRegistration_Reset();
    FakeEnding_Reset();
    FakeOpening_Reset();
    FakeSelection_Reset();
    FakeScores_Reset();
    FakeMusicRoom_Reset();
    FakeAudioOutput_Reset();
    FakeFonts_FailLoad(false);
    m_Edges = 0;
    m_Frame = 0;
    Hooks_Set((HOOKS) {});
}

static bool M_Tick(const INPUT_SAMPLE *const input)
{
    INPUT_SAMPLE sample = *input;
    sample.frame_microseconds = m_Frame / 60 * UINT64_C(1000000)
        + m_Frame % 60 * UINT64_C(1000000) / 60;
    sample.origin_microseconds = 0;
    sample.scanout_microseconds = sample.frame_microseconds;
    m_Frame++;
    return g_GameDesc.tick(&sample);
}

TEST(host_runs_opening_at_timer_deadlines_and_physical_edges)
{
    M_Reset();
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
    Hooks_Set((HOOKS) { .on_vsync = M_VSync });
    FakeOpening_QuitAfter(2);
    const INPUT_SAMPLE input = { .up_right = true, .focus = true };
    CHECK(M_Tick(&input));
    CHECK(M_Tick(&input));
    CHECK(!M_Tick(&input));
    CHECK_EQ_INT(FakePresent_GetDrawCount(), 3);
    CHECK_EQ_INT(m_Edges, 2);
    CHECK_EQ_INT(m_HookSteps[0].chip_time, 665573);
    CHECK_EQ_INT(m_HookSteps[0].edges, 0);
    CHECK_EQ_INT(m_HookSteps[0].count, 0);
    CHECK_EQ_INT(m_HookSteps[0].blink, 1);
    CHECK_EQ_INT(m_HookSteps[1].chip_time, 1331186);
    CHECK_EQ_INT(m_HookSteps[1].edges, 1);
    CHECK_EQ_INT(m_HookSteps[1].blink, 1);
    CHECK_EQ_INT(FakeOpening_GetSteps(), 7);
    CHECK_EQ_INT(FakeOpening_GetStep(0).chip_time, 0);
    CHECK_EQ_INT(FakeOpening_GetStep(1).chip_time, 0);
    CHECK_EQ_INT(FakeOpening_GetStep(3).chip_time, 665573);
    CHECK_EQ_INT(FakeOpening_GetStep(3).edges, 1);
    CHECK_EQ_INT(FakeOpening_GetStep(3).count, 1);
    CHECK_EQ_INT(FakeOpening_GetStep(3).blink, 1);
    CHECK_EQ_INT(FakeOpening_GetStep(5).chip_time, 737280);
    for (size_t step = 0; step < FakeOpening_GetSteps(); step++) {
        CHECK_EQ_INT(FakeOpening_GetStep(step).actions, GAME_KEY_BOMB);
    }
    Hooks_Set((HOOKS) {});
    g_GameDesc.shutdown();
    g_GameDesc.shutdown();
    CHECK(Result_Ignore(g_GameDesc.init()));
    g_GameDesc.shutdown();
    NullShell_CloseFiles();
}

TEST(host_rejects_invalid_settings_before_initialization)
{
    M_Reset();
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
    M_Reset();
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
    M_Reset();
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

TEST(timer_tied_to_host_endpoint_runs_before_the_edge_continuation)
{
    M_Reset();
    CHECK(Result_Ignore(g_GameDesc.init()));
    Hooks_Set((HOOKS) { .on_vsync = M_VSync });
    const INPUT_SAMPLE input = {};
    for (unsigned tick = 0; tick < 72; tick++) {
        CHECK(M_Tick(&input));
    }
    const size_t before = FakeOpening_GetSteps();
    const unsigned edges = m_Edges;
    const uint8_t blink = g_Text->blink_frame;
    CHECK(M_Tick(&input));
    const size_t after = FakeOpening_GetSteps();
    CHECK(after >= before + 2);
    CHECK_EQ_INT(m_Edges, edges + 1);
    for (size_t step = before; step + 1 < after; step++) {
        CHECK(FakeOpening_GetStep(step).chip_time < 47923200);
    }
    const FAKE_OPENING_STEP endpoint = FakeOpening_GetStep(after - 1);
    CHECK_EQ_INT(endpoint.chip_time, 47923200);
    CHECK_EQ_INT(endpoint.edges, edges + 1);
    CHECK_EQ_INT(endpoint.blink, blink);
    CHECK_EQ_INT(m_HookSteps[edges].chip_time, 47923200);
    CHECK_EQ_INT(m_HookSteps[edges].edges, edges);
    Hooks_Set((HOOKS) {});
    g_GameDesc.shutdown();
    NullShell_CloseFiles();
}

TEST(text_blink_samples_scanout_independently_of_irq_edges)
{
    M_Reset();
    CHECK(Result_Ignore(g_GameDesc.init()));
    Hooks_Set((HOOKS) { .on_vsync = M_VSync });
    INPUT_SAMPLE sample = {};
    CHECK(g_GameDesc.tick(&sample));
    CHECK_EQ_INT(g_Text->blink_frame, 1);
    sample.scanout_microseconds = 1000000;
    CHECK(g_GameDesc.tick(&sample));
    CHECK_EQ_INT(g_Text->blink_frame, 57);
    CHECK(g_GameDesc.tick(&sample));
    CHECK_EQ_INT(g_Text->blink_frame, 57);
    CHECK(m_Edges != 0);
    sample.scanout_microseconds = 1865600000;
    CHECK(g_GameDesc.tick(&sample));
    CHECK_EQ_INT(g_Text->blink_frame, 48);
    Hooks_Set((HOOKS) {});
    g_GameDesc.shutdown();
    NullShell_CloseFiles();
}

TEST(font_and_opening_failures_release_partial_initialization)
{
    for (unsigned stage = 0; stage < 3; stage++) {
        M_Reset();
        FakeFonts_FailLoad(stage == 0);
        FakeOpening_Fail(
            stage == 1 //
                ? FAKE_OPENING_LOAD
                : stage == 2 //
                    ? FAKE_OPENING_BEGIN
                    : FAKE_OPENING_OK);
        CHECK(!Result_Ignore(g_GameDesc.init()));
        CHECK(!FakeFonts_IsLoaded());
        CHECK(!FakeOpening_IsActive());
        CHECK(g_Video->pages[0] == nullptr);
        g_GameDesc.shutdown();
        M_Reset();
        CHECK(Result_Ignore(g_GameDesc.init()));
        CHECK(FakeOpening_IsActive());
        g_GameDesc.shutdown();
        CHECK(!FakeFonts_IsLoaded());
        CHECK(!FakeOpening_IsActive());
        NullShell_CloseFiles();
    }
}

TEST(attract_demo_enters_main_with_its_recorded_stage)
{
    for (OPENING_ACTION action = OPENING_DEMO; action <= OPENING_DEMO;
         action++) {
        M_Reset();
        CHECK(Result_Ignore(g_GameDesc.init()));
        FakeOpening_SetAction(action);
        const INPUT_SAMPLE input = {};
        CHECK(M_Tick(&input));
        CHECK_EQ_INT(FakeOpening_GetSteps(), 1);
        CHECK_EQ_INT(FakePresent_GetDrawCount(), 1);
        CHECK(FakeGameplay_IsActive());
        const SESSION session = FakeGameplay_GetSession();
        CHECK_EQ_INT(session.program, PROGRAM_MAIN);
        CHECK_EQ_INT(session.demo, 1);
        CHECK_EQ_INT(session.demo_stage, STAGE_FOUR);
        CHECK(M_Tick(&input));
        CHECK_EQ_INT(FakeAudioOutput_GetDriver()->control.fade.speed, 0);
        g_GameDesc.shutdown();
        CHECK(!FakeOpening_IsActive());
        CHECK(!FakeFonts_IsLoaded());
        NullShell_CloseFiles();
    }
}

TEST(fresh_main_clears_selection_or_attract_input_before_startup)
{
    const OPENING_ACTION actions[] = {
        OPENING_GAME,
        OPENING_EXTRA,
        OPENING_DEMO,
    };
    for (size_t i = 0; i < ARRAY_SIZE(actions); i++) {
        M_Reset();
        CHECK(Result_Ignore(g_GameDesc.init()));
        FakeOpening_SetAction(actions[i]);
        const INPUT_SAMPLE held = { .ok = true, .focus = true };
        CHECK(M_Tick(&held));
        if (actions[i] != OPENING_DEMO) {
            CHECK_EQ_INT(g_Program.run.input.actions, GAME_KEY_OK);
            CHECK(g_Program.run.input.focus);
            FakeSelection_Complete(false);
            CHECK(M_Tick(&held));
        }
        CHECK(FakeGameplay_IsActive());
        CHECK_EQ_INT(g_Program.run.input.actions, 0);
        CHECK(!g_Program.run.input.focus);
        g_GameDesc.shutdown();
        NullShell_CloseFiles();
    }
}

TEST(opening_and_audio_failures_stop_without_admitting_a_physical_edge)
{
    for (unsigned stage = 0; stage < 2; stage++) {
        M_Reset();
        CHECK(Result_Ignore(g_GameDesc.init()));
        Hooks_Set((HOOKS) { .on_vsync = M_VSync });
        if (stage == 0) {
            FakeOpening_Fail(FAKE_OPENING_UPDATE);
        } else {
            FakeAudioOutput_FailNextRender();
        }
        const INPUT_SAMPLE input = {};
        if (stage == 1) {
            CHECK(M_Tick(&input));
        }
        CHECK(!M_Tick(&input));
        CHECK_EQ_INT(m_Edges, 0);
        CHECK_EQ_INT(FakePresent_GetDrawCount(), stage);
        Hooks_Set((HOOKS) {});
        g_GameDesc.shutdown();
        CHECK(!FakeOpening_IsActive());
        NullShell_CloseFiles();
    }
}

TEST(selection_cancellation_returns_to_the_suspended_menu)
{
    for (OPENING_ACTION action = OPENING_GAME; action <= OPENING_EXTRA;
         action++) {
        M_Reset();
        CHECK(Result_Ignore(g_GameDesc.init()));
        FakeOpening_SetAction(action);
        const INPUT_SAMPLE input = { .ok = true };
        CHECK(M_Tick(&input));
        CHECK(FakeSelection_IsActive());
        const SESSION session = FakeSelection_GetSession();
        CHECK_EQ_INT(session.program, PROGRAM_OPENING);
        CHECK_EQ_INT(
            session.stage, action == OPENING_EXTRA ? STAGE_EXTRA : STAGE_ONE);
        const size_t steps = FakeOpening_GetSteps();
        CHECK(M_Tick(&input));
        CHECK_EQ_INT(FakeOpening_GetSteps(), steps);
        FakeSelection_Complete(true);
        CHECK(M_Tick(&input));
        CHECK(!FakeSelection_IsActive());
        CHECK(FakeOpening_GetSteps() > steps);
        CHECK_EQ_INT(FakeOpening_GetStep(steps).actions, GAME_KEY_OK);
        CHECK_EQ_INT(FakeAudioOutput_GetDriver()->control.fade.speed, 0);
        g_GameDesc.shutdown();
        NullShell_CloseFiles();
    }
}

TEST(selection_choice_fades_music_before_entering_main)
{
    for (OPENING_ACTION action = OPENING_GAME; action <= OPENING_EXTRA;
         action++) {
        M_Reset();
        CHECK(Result_Ignore(g_GameDesc.init()));
        FakeOpening_SetAction(action);
        const INPUT_SAMPLE input = {};
        CHECK(M_Tick(&input));
        CHECK(M_Tick(&input));
        CHECK_EQ_INT(FakeAudioOutput_GetDriver()->control.fade.speed, 0);
        FakeSelection_Complete(false);
        CHECK(M_Tick(&input));
        CHECK(FakeGameplay_IsActive());
        CHECK(!FakeOpening_IsActive());
        CHECK(FakeGameplay_GetClock().active);
        CHECK_EQ_INT(FakeAudioOutput_GetDriver()->control.fade.speed, 10);
        const SESSION session = FakeGameplay_GetSession();
        CHECK_EQ_INT(session.program, PROGRAM_MAIN);
        CHECK_EQ_INT(session.character, CHARACTER_MARISA);
        CHECK_EQ_INT(session.shot, SHOT_B);
        CHECK_EQ_INT(
            session.stage, action == OPENING_EXTRA ? STAGE_EXTRA : STAGE_ONE);
        g_GameDesc.shutdown();
        CHECK(!FakeSelection_IsActive());
        NullShell_CloseFiles();
    }
}

TEST(selection_load_failure_releases_preloaded_opening_assets)
{
    M_Reset();
    FakeSelection_FailLoad(true);
    CHECK(!Result_Ignore(g_GameDesc.init()));
    CHECK(!FakeFonts_IsLoaded());
    CHECK(!FakeOpening_IsActive());
    CHECK(!FakeSelection_IsActive());
    g_GameDesc.shutdown();
    M_Reset();
    CHECK(Result_Ignore(g_GameDesc.init()));
    g_GameDesc.shutdown();
    NullShell_CloseFiles();
}

TEST(scores_and_music_suspend_opening_and_return_the_shared_latch)
{
    for (OPENING_ACTION action = OPENING_SCORES; action <= OPENING_MUSIC;
         action++) {
        M_Reset();
        CHECK(Result_Ignore(g_GameDesc.init()));
        FakeOpening_SetAction(action);
        const INPUT_SAMPLE input = { .ok = true };
        CHECK(M_Tick(&input));
        CHECK(
            action == OPENING_SCORES //
                ? FakeScores_IsActive()
                : FakeMusicRoom_IsActive());
        const size_t steps = FakeOpening_GetSteps();
        CHECK(M_Tick(&input));
        CHECK_EQ_INT(FakeOpening_GetSteps(), steps);
        if (action == OPENING_SCORES) {
            FakeScores_Complete();
        } else {
            FakeMusicRoom_Complete();
        }
        CHECK(M_Tick(&input));
        CHECK(!FakeScores_IsActive() && !FakeMusicRoom_IsActive());
        CHECK(FakeOpening_GetSteps() > steps);
        CHECK_EQ_INT(FakeOpening_GetStep(steps).actions, GAME_KEY_OK);
        g_GameDesc.shutdown();
        NullShell_CloseFiles();
    }
}

TEST(scores_and_music_failures_release_partial_and_active_screens)
{
    for (unsigned stage = 0; stage < 4; stage++) {
        M_Reset();
        if (stage < 2) {
            FakeScores_FailLoad(stage == 0);
            FakeMusicRoom_FailLoad(stage == 1);
            CHECK(!Result_Ignore(g_GameDesc.init()));
        } else {
            CHECK(Result_Ignore(g_GameDesc.init()));
            FakeOpening_SetAction(stage == 2 ? OPENING_SCORES : OPENING_MUSIC);
            FakeScores_FailUpdate(stage == 2);
            FakeMusicRoom_FailUpdate(stage == 3);
            const INPUT_SAMPLE sample = {};
            CHECK(!M_Tick(&sample));
        }
        g_GameDesc.shutdown();
        CHECK(!FakeScores_IsActive() && !FakeMusicRoom_IsActive());
        CHECK(!FakeFonts_IsLoaded());
        NullShell_CloseFiles();
        M_Reset();
        CHECK(Result_Ignore(g_GameDesc.init()));
        g_GameDesc.shutdown();
        NullShell_CloseFiles();
    }
}

TEST(main_pause_and_quit_preserve_the_clock_epoch)
{
    M_Reset();
    CHECK(Result_Ignore(g_GameDesc.init()));
    FakeOpening_SetAction(OPENING_GAME);
    const INPUT_SAMPLE input = {};
    CHECK(M_Tick(&input));
    FakeSelection_Complete(false);
    CHECK(M_Tick(&input));
    FakeGameplay_Request(GAMEPLAY_PAUSE);
    CHECK(M_Tick(&input));
    const WAIT_CLOCK paused = FakeGameplay_GetClock();
    CHECK(M_Tick(&input));
    const WAIT_CLOCK later = FakeGameplay_GetClock();
    CHECK(later.edges > paused.edges);
    CHECK(later.count1 > paused.count1);
    FakeGameplay_CompletePause(false);
    CHECK(M_Tick(&input));
    CHECK_EQ_INT(FakeGameplay_GetPauseResumes(), 1);
    CHECK(FakeGameplay_GetClock().count1 > later.count1);
    FakeGameplay_Request(GAMEPLAY_PAUSE);
    CHECK(M_Tick(&input));
    Video_ScrollUp(123);
    for (uint8_t page = 0; page < 2; page++) {
        Video_AccessPage(page);
        Video_WritePixel(0, 0, 7);
        Video_WritePixel(VIDEO_VISIBLE_SIZE, 0, 5);
    }
    Video_ShowPage(1);
    FakeGameplay_CompletePause(true);
    CHECK(M_Tick(&input));
    CHECK_EQ_INT(g_Video->scroll, 0);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK_EQ_INT(g_Video->pages[0][0], 0);
    CHECK_EQ_INT(g_Video->pages[1][0], 0);
    CHECK_EQ_INT(g_Video->pages[0][VIDEO_VISIBLE_SIZE], 5);
    CHECK_EQ_INT(g_Video->pages[1][VIDEO_VISIBLE_SIZE], 5);
    CHECK_EQ_INT(FakeGameplay_GetPauseResumes(), 2);
    CHECK(!FakeGameplay_IsActive());
    CHECK(FakeOpening_IsActive());
    const SESSION session = FakeGameplay_GetSession();
    CHECK_EQ_INT(session.program, PROGRAM_OPENING);
    CHECK_EQ_INT(session.statistics.frames, 123);
    CHECK_EQ_INT(session.score[2], 4);
    g_GameDesc.shutdown();
    NullShell_CloseFiles();
}

TEST(gameplay_load_failure_releases_preloaded_owners)
{
    M_Reset();
    FakeGameplay_FailLoad(true);
    CHECK(!Result_Ignore(g_GameDesc.init()));
    CHECK(!FakeFonts_IsLoaded());
    CHECK(!FakeOpening_IsActive());
    CHECK(!FakeGameplay_IsActive());
    g_GameDesc.shutdown();
    NullShell_CloseFiles();
}

TEST(dialogue_returns_to_the_same_main_call_and_shared_input)
{
    M_Reset();
    CHECK(Result_Ignore(g_GameDesc.init()));
    FakeOpening_SetAction(OPENING_GAME);
    const INPUT_SAMPLE sample = {};
    CHECK(M_Tick(&sample));
    FakeSelection_Complete(false);
    CHECK(M_Tick(&sample));
    CHECK(FakeDialogue_IsActive());
    const GAMEPLAY_EVENT requests[] = {
        GAMEPLAY_DIALOGUE_BEFORE_BOSS,
        GAMEPLAY_DIALOGUE_AFTER_BOSS,
    };
    for (size_t i = 0; i < ARRAY_SIZE(requests); i++) {
        FakeGameplay_Request(requests[i]);
        CHECK(M_Tick(&sample));
        CHECK(FakeDialogue_IsShowing());
        CHECK_EQ_INT(FakeDialogue_GetStarts(), i + 1);
        CHECK_EQ_INT(FakeDialogue_GetStage(), STAGE_ONE);
        CHECK_EQ_INT(FakeDialogue_GetCharacter(), CHARACTER_MARISA);
        const WAIT_CLOCK before = FakeGameplay_GetClock();
        CHECK(M_Tick(&sample));
        CHECK(FakeGameplay_GetClock().edges > before.edges);
        CHECK_EQ_INT(FakeGameplay_GetDialogueResumes(), i);
        FakeDialogue_Complete(
            (INPUT_FRAME) { .actions = GAME_KEY_BOMB, .focus = true });
        CHECK(M_Tick(&sample));
        CHECK(!FakeDialogue_IsShowing());
        CHECK_EQ_INT(FakeGameplay_GetDialogueResumes(), i + 1);
        CHECK_EQ_INT(FakeGameplay_GetDialogueInput().actions, GAME_KEY_BOMB);
        CHECK(FakeGameplay_GetDialogueInput().focus);
        CHECK(FakeGameplay_IsActive());
    }
    FakeGameplay_Request(GAMEPLAY_RETURN_OPENING);
    CHECK(M_Tick(&sample));
    CHECK(!FakeDialogue_IsActive());
    CHECK(!FakeGameplay_IsActive());
    CHECK(FakeOpening_IsActive());
    g_GameDesc.shutdown();
    NullShell_CloseFiles();
}

TEST(dialogue_failure_unwinds_before_main_and_font_owners)
{
    M_Reset();
    FakeDialogue_FailLoad(true);
    CHECK(!Result_Ignore(g_GameDesc.init()));
    CHECK(!FakeFonts_IsLoaded());
    g_GameDesc.shutdown();
    FakeDialogue_FailLoad(false);
    CHECK(Result_Ignore(g_GameDesc.init()));
    FakeOpening_SetAction(OPENING_GAME);
    const INPUT_SAMPLE sample = {};
    CHECK(M_Tick(&sample));
    FakeSelection_Complete(false);
    CHECK(M_Tick(&sample));
    FakeGameplay_Request(GAMEPLAY_DIALOGUE_BEFORE_BOSS);
    FakeDialogue_FailUpdate(true);
    CHECK(!M_Tick(&sample));
    CHECK(FakeDialogue_IsActive());
    CHECK(FakeGameplay_IsActive());
    g_GameDesc.shutdown();
    CHECK(!FakeDialogue_IsActive());
    CHECK(!FakeGameplay_IsActive());
    CHECK(!FakeFonts_IsLoaded());
    NullShell_CloseFiles();
}

TEST(game_over_continue_returns_to_the_same_main_and_input)
{
    M_Reset();
    CHECK(Result_Ignore(g_GameDesc.init()));
    FakeOpening_SetAction(OPENING_GAME);
    const INPUT_SAMPLE sample = {};
    CHECK(M_Tick(&sample));
    FakeSelection_Complete(false);
    CHECK(M_Tick(&sample));
    FakeGameplay_Request(GAMEPLAY_GAME_OVER);
    CHECK(M_Tick(&sample));
    CHECK(FakeGameOver_IsActive());
    const WAIT_CLOCK before = FakeGameOver_GetClock();
    CHECK(M_Tick(&sample));
    CHECK(FakeGameOver_GetClock().edges > before.edges);
    FakeGameOver_Complete(
        GAME_OVER_CONTINUE,
        (INPUT_FRAME) { .actions = GAME_KEY_SHOT, .focus = true });
    CHECK(M_Tick(&sample));
    CHECK(!FakeGameOver_IsActive());
    CHECK(FakeGameplay_IsActive() && FakeDialogue_IsActive());
    CHECK_EQ_INT(FakeGameplay_GetGameOverResumes(), 1);
    CHECK_EQ_INT(FakeGameplay_GetGameOverInput().actions, GAME_KEY_SHOT);
    CHECK(FakeGameplay_GetGameOverInput().focus);
    CHECK_EQ_INT(FakeGameplay_GetSession().program, PROGRAM_MAIN);
    g_GameDesc.shutdown();
    NullShell_CloseFiles();
}

TEST(game_over_refusal_replaces_main_then_delays_registration)
{
    M_Reset();
    CHECK(Result_Ignore(g_GameDesc.init()));
    FakeOpening_SetAction(OPENING_GAME);
    const INPUT_SAMPLE sample = {};
    CHECK(M_Tick(&sample));
    FakeSelection_Complete(false);
    CHECK(M_Tick(&sample));
    FakeGameplay_Request(GAMEPLAY_GAME_OVER);
    CHECK(M_Tick(&sample));
    const uint64_t edge = FakeGameOver_GetClock().edges;
    FakeGameOver_Complete(
        GAME_OVER_SCORE,
        (INPUT_FRAME) { .actions = GAME_KEY_SHOT, .focus = true });
    CHECK(M_Tick(&sample));
    CHECK(!FakeGameOver_IsActive());
    CHECK(!FakeGameplay_IsActive() && !FakeDialogue_IsActive());
    CHECK(!FakeRegistration_IsActive() && !FakeOpening_IsActive());
    CHECK_EQ_INT(FakeGameplay_GetGameOverResumes(), 0);
    SESSION session = FakeGameplay_GetSession();
    CHECK_EQ_INT(session.program, PROGRAM_ENDING);
    CHECK_EQ_INT(session.end_sequence, END_SEQUENCE_SCORE);
    CHECK_EQ_INT(g_Program.run.input.actions, 0);
    CHECK(!g_Program.run.input.focus);
    CHECK_EQ_INT(session.statistics.frames, 123);
    CHECK_EQ_INT(session.score[2], 4);
    for (unsigned frame = 0; frame < 130 && !FakeRegistration_IsActive();
         frame++) {
        CHECK(M_Tick(&sample));
    }
    CHECK(FakeRegistration_IsActive());
    CHECK(FakeRegistration_GetClock().edges > edge);
    CHECK(FakeRegistration_GetClock().count1 >= 100);
    CHECK(FakeRegistration_GetClock().count2 >= 100);
    session = FakeRegistration_GetSession();
    CHECK_EQ_INT(session.character, CHARACTER_MARISA);
    CHECK_EQ_INT(session.statistics.frames, 123);
    FakeRegistration_Complete();
    CHECK(M_Tick(&sample));
    CHECK(!FakeRegistration_IsActive());
    CHECK_EQ_INT(FakeEnding_GetScreen(), FAKE_ENDING_VERDICT);
    CHECK(!FakeOpening_IsActive());
    CHECK_EQ_INT(FakeGameplay_GetSession().program, PROGRAM_ENDING);
    FakeEnding_Complete();
    CHECK(M_Tick(&sample));
    CHECK(FakeOpening_IsActive());
    CHECK_EQ_INT(FakeEnding_GetScreen(), FAKE_ENDING_NONE);
    CHECK_EQ_INT(FakeGameplay_GetSession().program, PROGRAM_OPENING);
    g_GameDesc.shutdown();
    CHECK(!FakeFonts_IsLoaded());
    NullShell_CloseFiles();
}

TEST(game_over_and_registration_failures_release_their_borrows)
{
    for (unsigned variant = 0; variant < 4; variant++) {
        M_Reset();
        FakeGameOver_FailLoad(variant == 0);
        FakeRegistration_FailLoad(variant == 1);
        const RESULT result = g_GameDesc.init();
        if (variant < 2) {
            CHECK(!Result_Ignore(result));
        } else {
            CHECK(Result_Ignore(result));
            FakeOpening_SetAction(OPENING_GAME);
            const INPUT_SAMPLE sample = {};
            CHECK(M_Tick(&sample));
            FakeSelection_Complete(false);
            CHECK(M_Tick(&sample));
            FakeGameplay_Request(GAMEPLAY_GAME_OVER);
            CHECK(M_Tick(&sample));
            if (variant == 2) {
                FakeGameOver_FailUpdate(true);
            } else {
                FakeGameOver_Complete(GAME_OVER_SCORE, (INPUT_FRAME) {});
                for (unsigned frame = 0;
                     frame < 130 && !FakeRegistration_IsActive(); frame++) {
                    CHECK(M_Tick(&sample));
                }
                CHECK(FakeRegistration_IsActive());
                FakeRegistration_FailUpdate(true);
            }
            CHECK(!M_Tick(&sample));
        }
        g_GameDesc.shutdown();
        CHECK(!FakeGameOver_IsActive() && !FakeRegistration_IsActive());
        CHECK(!FakeGameplay_IsActive() && !FakeDialogue_IsActive());
        CHECK(!FakeFonts_IsLoaded());
        NullShell_CloseFiles();
    }
}

static void M_EnterEnding(const END_SEQUENCE sequence, const int32_t rank)
{
    M_Reset();
    CHECK(Result_Ignore(g_GameDesc.init()));
    FakeOpening_SetAction(OPENING_GAME);
    const INPUT_SAMPLE sample = {};
    CHECK(M_Tick(&sample));
    FakeSelection_Complete(false);
    CHECK(M_Tick(&sample));
    FakeGameplay_PrepareEnding(sequence, rank);
    for (unsigned frame = 0;
         frame < 400 && FakeEnding_GetScreen() == FAKE_ENDING_NONE
         && !FakeRegistration_IsActive();
         frame++) {
        CHECK(M_Tick(&sample));
    }
    CHECK(!FakeGameplay_IsActive());
    CHECK(!FakeDialogue_IsActive() && !FakeOpening_IsActive());
    CHECK_EQ_INT(FakeGameplay_GetSession().statistics.frames, 123);
}

static void M_CompleteEndingScreen(const FAKE_ENDING_SCREEN screen)
{
    CHECK_EQ_INT(FakeEnding_GetScreen(), screen);
    FakeEnding_Complete();
    const INPUT_SAMPLE sample = {};
    CHECK(M_Tick(&sample));
}

TEST(fresh_op_clears_previous_process_input_before_begin)
{
    for (unsigned from_ending = 0; from_ending < 2; from_ending++) {
        if (from_ending != 0) {
            M_EnterEnding(END_SEQUENCE_EXTRA, 1);
            FakeRegistration_Complete();
            const INPUT_SAMPLE sample = {};
            CHECK(M_Tick(&sample));
            M_CompleteEndingScreen(FAKE_ENDING_CONGRATULATIONS);
            FakeEnding_Complete();
        } else {
            M_Reset();
            CHECK(Result_Ignore(g_GameDesc.init()));
            FakeOpening_SetAction(OPENING_GAME);
            const INPUT_SAMPLE sample = {};
            CHECK(M_Tick(&sample));
            FakeSelection_Complete(false);
            CHECK(M_Tick(&sample));
            FakeGameplay_Request(GAMEPLAY_RETURN_OPENING);
        }
        g_Program.run.input = (INPUT_FRAME) {
            .actions = GAME_KEY_OK | GAME_KEY_LEFT,
            .focus = true,
        };
        // Stop at OP Begin, before the fake samples its own startup key.
        FakeOpening_Fail(FAKE_OPENING_BEGIN);
        const INPUT_SAMPLE held = { .ok = true, .focus = true };
        CHECK(!M_Tick(&held));
        CHECK_EQ_INT(g_Program.run.session.program, PROGRAM_OPENING);
        CHECK_EQ_INT(g_Program.run.input.actions, 0);
        CHECK(!g_Program.run.input.focus);
        g_GameDesc.shutdown();
        NullShell_CloseFiles();
    }
}

TEST(normal_endings_run_cutscene_staff_verdict_then_registration)
{
    const SETTINGS saved = g_Settings;
    for (unsigned variant = 0; variant < 3; variant++) {
        g_Settings.rank = variant == 2 ? 0 : 1;
        const END_SEQUENCE sequence =
            variant == 0 ? END_SEQUENCE_GOOD : END_SEQUENCE_BAD;
        M_EnterEnding(sequence, variant == 2 ? 0 : 1);
        CHECK_EQ_INT(FakeEnding_GetSession().end_sequence, sequence);
        M_CompleteEndingScreen(FAKE_ENDING_CUTSCENE);
        M_CompleteEndingScreen(FAKE_ENDING_STAFF);
        M_CompleteEndingScreen(FAKE_ENDING_VERDICT);
        if (variant != 1) {
            M_CompleteEndingScreen(FAKE_ENDING_CONGRATULATIONS);
        }
        CHECK_EQ_INT(FakeEnding_GetScreen(), FAKE_ENDING_NONE);
        CHECK(!FakeRegistration_IsActive());
        const INPUT_SAMPLE sample = {};
        for (unsigned frame = 0; frame < 130 && !FakeRegistration_IsActive();
             frame++) {
            CHECK(M_Tick(&sample));
        }
        CHECK(FakeRegistration_IsActive());
        FakeRegistration_Complete();
        CHECK(M_Tick(&sample));
        CHECK(FakeOpening_IsActive());
        CHECK_EQ_INT(FakeGameplay_GetSession().program, PROGRAM_OPENING);
        g_GameDesc.shutdown();
        NullShell_CloseFiles();
    }
    g_Settings = saved;
}

TEST(extra_registers_before_congratulations_and_verdict)
{
    M_EnterEnding(END_SEQUENCE_EXTRA, 1);
    CHECK(FakeRegistration_IsActive());
    CHECK_EQ_INT(FakeEnding_GetScreen(), FAKE_ENDING_NONE);
    FakeRegistration_Complete();
    const INPUT_SAMPLE sample = {};
    CHECK(M_Tick(&sample));
    CHECK_EQ_INT(FakeEnding_GetSession().end_sequence, END_SEQUENCE_EXTRA);
    M_CompleteEndingScreen(FAKE_ENDING_CONGRATULATIONS);
    M_CompleteEndingScreen(FAKE_ENDING_VERDICT);
    CHECK(FakeOpening_IsActive());
    CHECK(!FakeRegistration_IsActive());
    g_GameDesc.shutdown();
    NullShell_CloseFiles();
}

TEST(bad_dialogue_and_game_over_use_the_main_ending_fade)
{
    for (unsigned variant = 0; variant < 2; variant++) {
        M_Reset();
        CHECK(Result_Ignore(g_GameDesc.init()));
        FakeOpening_SetAction(OPENING_GAME);
        const INPUT_SAMPLE sample = {};
        CHECK(M_Tick(&sample));
        FakeSelection_Complete(false);
        CHECK(M_Tick(&sample));
        if (variant == 0) {
            FakeGameplay_Request(GAMEPLAY_DIALOGUE_BAD_ENDING);
            CHECK(M_Tick(&sample));
            CHECK(FakeDialogue_IsShowing());
            CHECK_EQ_INT(FakeDialogue_GetStage(), STAGE_FIVE);
            CHECK_EQ_INT(FakeDialogue_GetCharacter(), CHARACTER_MARISA);
            FakeDialogue_Complete((INPUT_FRAME) { .actions = GAME_KEY_SHOT });
        } else {
            FakeGameplay_Request(GAMEPLAY_GAME_OVER);
            CHECK(M_Tick(&sample));
            FakeGameOver_Complete(GAME_OVER_BAD_ENDING, (INPUT_FRAME) {});
        }
        CHECK(M_Tick(&sample));
        CHECK(FakeGameplay_IsActive());
        CHECK_EQ_INT(FakeGameplay_GetSession().program, PROGRAM_MAIN);
        CHECK_EQ_INT(FakeGameplay_GetSession().end_sequence, END_SEQUENCE_BAD);
        CHECK_EQ_INT(FakeEnding_GetScreen(), FAKE_ENDING_NONE);
        for (unsigned frame = 0;
             frame < 400 && FakeEnding_GetScreen() == FAKE_ENDING_NONE;
             frame++) {
            CHECK(M_Tick(&sample));
        }
        CHECK_EQ_INT(FakeEnding_GetScreen(), FAKE_ENDING_CUTSCENE);
        CHECK(!FakeGameplay_IsActive() && !FakeDialogue_IsActive());
        CHECK_EQ_INT(FakeEnding_GetSession().end_sequence, END_SEQUENCE_BAD);
        CHECK_EQ_INT(FakeEnding_GetSession().statistics.frames, 123);
        g_GameDesc.shutdown();
        NullShell_CloseFiles();
    }
}

TEST(ending_load_and_update_failures_release_their_borrows)
{
    for (FAKE_ENDING_SCREEN screen = FAKE_ENDING_CUTSCENE;
         screen <= FAKE_ENDING_CONGRATULATIONS; screen++) {
        M_Reset();
        FakeEnding_FailLoad(screen);
        CHECK(!Result_Ignore(g_GameDesc.init()));
        g_GameDesc.shutdown();
        CHECK(!FakeFonts_IsLoaded());
        CHECK_EQ_INT(FakeEnding_GetScreen(), FAKE_ENDING_NONE);
        NullShell_CloseFiles();
    }
    for (unsigned variant = 0; variant < 2; variant++) {
        M_EnterEnding(END_SEQUENCE_GOOD, 1);
        if (variant != 0) {
            M_CompleteEndingScreen(FAKE_ENDING_CUTSCENE);
        }
        FakeEnding_FailUpdate(true);
        const INPUT_SAMPLE sample = {};
        CHECK(!M_Tick(&sample));
        g_GameDesc.shutdown();
        CHECK_EQ_INT(FakeEnding_GetScreen(), FAKE_ENDING_NONE);
        CHECK(!FakeFonts_IsLoaded());
        NullShell_CloseFiles();
    }
}
