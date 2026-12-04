#include "tests/shell_fake.h"
#include "tests/test.h"
#include "tests/th03/fakes/data.h"
#include "tests/th03/fakes/fake.h"
#include "tests/th03/fakes/saves.h"
#include "th03/audio.h"
#include "th03/display/palette.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/input.h"
#include "th03/program.h"

#include "core/audio.h"
#include "core/audio/backend.h"
#include "core/base/hook.h"
#include "shell/null.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>

static RESULT M_InitReference(void)
{
    Fake_Reset();
    g_Settings.fix_debouncing = false;
    return g_GameDesc.init();
}

static size_t m_Starts;
static size_t m_Edges;
static SESSION *m_Session;

static void M_Capture(void *const context, void *const data)
{
    SESSION *const session = data;
    m_Session = session;
}

static void M_Start(void *const context, void *const data)
{
    SESSION *const session = data;
    m_Starts++;
    m_Session = session;
    session->seed = 0x12345678;
}

static void M_VSync(void *const context, void *const data)
{
    PROGRAM_VIEW view;
    Program_GetView(&view);
    CHECK_EQ_INT(view.count2, m_Edges);
    CHECK_EQ_INT(g_Text->blink_frame, m_Edges & 127);
    CHECK_EQ_INT(view.seed, 0x12345678);
    CHECK_EQ_INT(view.input.players[0], 0);
    CHECK_EQ_INT(view.input.players[1], 0);
    m_Edges++;
}

TEST(startup_ticks_and_shutdown_repeat)
{
    for (size_t run = 0; run < 2; run++) {
        FakeShell_Reset();
        CHECK(Result_Ignore(M_InitReference()));
        INPUT_SAMPLE samples[2] = {};
        for (size_t i = 0; i < 60; i++) {
            samples[0].frame_microseconds += 16667;
            CHECK(g_GameDesc.tick(samples));
        }
        PROGRAM_VIEW view;
        Program_GetView(&view);
        CHECK_EQ_INT(g_Text->blink_frame, 56);
        CHECK_EQ_INT(view.program, PROGRAM_OPENING);
        CHECK_EQ_INT(Fake_CallCount("Opening_Begin"), 1);
        CHECK_EQ_INT(Fake_CallCount("Opening_Update"), 60);
        fake_Screens.opening.quit = true;
        CHECK(!g_GameDesc.tick(samples));
        CHECK_EQ_INT(g_FakeShell.save_settings_requests, 1);
        g_GameDesc.shutdown();
        g_GameDesc.shutdown();
        CHECK(!g_GameDesc.tick(samples));
        NullShell_CloseFiles();
    }
}

static void M_Mix(float *const samples, const uint32_t frames)
{
    const Uint64 deadline = SDL_GetTicks() + 5000;
    while (!AudioBackend_Mix(samples, frames)) {
        if (SDL_GetTicks() >= deadline) {
            TEST_FAIL("audio mixer lock timeout");
            return;
        }
        SDL_Delay(1);
    }
}

TEST(effect_pcm_uses_sampled_elapsed_time_and_shutdown_unbinds_it)
{
    FakeShell_Reset();
    CHECK(Result_Ignore(Audio_Init()));
    CHECK(Result_Ignore(M_InitReference()));
    INPUT_SAMPLE samples[2] = {};
    samples[0].origin_microseconds = 1000000;
    samples[0].frame_microseconds = 1000000;
    CHECK(g_GameDesc.tick(samples));
    Audio_PlayEffect(4);
    Audio_UpdateEffects();
    samples[0].frame_microseconds += 50000;
    CHECK(g_GameDesc.tick(samples));
    float pcm[4800];
    M_Mix(pcm, 2400);
    bool audible = false;
    for (size_t i = 0; i < ARRAY_SIZE(pcm); i++) {
        audible |= pcm[i] != 0;
    }
    CHECK(audible);
    CHECK(g_GameDesc.tick(samples));
    M_Mix(pcm, 2400);
    for (size_t i = 0; i < ARRAY_SIZE(pcm); i++) {
        CHECK(pcm[i] == 0);
    }
    g_GameDesc.shutdown();
    Audio_PlayEffect(4);
    Audio_UpdateEffects();
    M_Mix(pcm, 2400);
    for (size_t i = 0; i < ARRAY_SIZE(pcm); i++) {
        CHECK(pcm[i] == 0);
    }
    Audio_Shutdown();
    NullShell_CloseFiles();
}

TEST(failed_startup_can_be_shutdown_and_retried)
{
    g_Settings.rank = 4;
    CHECK(!Result_Ignore(M_InitReference()));
    g_GameDesc.shutdown();
    g_Settings.rank = 0;
    CHECK(Result_Ignore(M_InitReference()));
    g_GameDesc.shutdown();
    CHECK_EQ_INT(g_GameDesc.data_file_count, 2);
    CHECK_EQ_STR(g_GameDesc.data_files[0], "夢時空1.DAT");
    CHECK_EQ_STR(g_GameDesc.data_files[1], "夢時空2.DAT");
}

TEST(archive_failure_is_reported_before_the_program_can_tick)
{
    fake_DataFailure = true;
    CHECK(!Result_Ignore(M_InitReference()));
    INPUT_SAMPLE input[2] = {};
    CHECK(!g_GameDesc.tick(input));
    g_GameDesc.shutdown();
    fake_DataFailure = false;
    CHECK(Result_Ignore(M_InitReference()));
    g_GameDesc.shutdown();
    NullShell_CloseFiles();
}

TEST(music_load_failure_can_be_shutdown_and_retried)
{
    fake_MusicFailure = true;
    CHECK(!Result_Ignore(M_InitReference()));
    g_GameDesc.shutdown();
    g_GameDesc.shutdown();
    fake_MusicFailure = false;
    CHECK(Result_Ignore(M_InitReference()));
    g_GameDesc.shutdown();
    NullShell_CloseFiles();
}

TEST(invalid_scores_fail_before_the_program_can_tick_and_allow_retry)
{
    fake_ScoresFailure = true;
    CHECK(!Result_Ignore(M_InitReference()));
    INPUT_SAMPLE samples[2] = {};
    CHECK(!g_GameDesc.tick(samples));
    g_GameDesc.shutdown();
    fake_ScoresFailure = false;
    CHECK(Result_Ignore(M_InitReference()));
    g_GameDesc.shutdown();
    NullShell_CloseFiles();
}

TEST(unlocks_are_loaded_into_the_resident_session)
{
    Hook_Clear();
    CHECK(
        Result_Ignore(Hook_Subscribe(PROGRAM_EVENT_START, M_Capture, nullptr)));
    fake_CharactersUnlocked = true;
    CHECK(Result_Ignore(M_InitReference()));
    INPUT_SAMPLE input[2] = {};
    CHECK(g_GameDesc.tick(input));
    CHECK(m_Session->characters_unlocked);
    g_GameDesc.shutdown();
    fake_CharactersUnlocked = false;
    Hook_Clear();
    NullShell_CloseFiles();
}

TEST(original_settings_are_imported_before_the_resident_session_begins)
{
    const SETTINGS saved = g_Settings;
    fake_ImportSettings = true;
    Hook_Clear();
    CHECK(
        Result_Ignore(Hook_Subscribe(PROGRAM_EVENT_START, M_Capture, nullptr)));
    CHECK(Result_Ignore(M_InitReference()));
    INPUT_SAMPLE input[2] = {};
    CHECK(g_GameDesc.tick(input));
    CHECK_EQ_INT(m_Session->options.music, 0);
    CHECK_EQ_INT(m_Session->options.rank, 3);
    CHECK_EQ_INT(m_Session->options.keys, 2);
    g_GameDesc.shutdown();
    fake_ImportSettings = false;
    Hook_Clear();
    g_Settings = saved;
    NullShell_CloseFiles();
}

TEST(replay_hooks_start_once_and_sample_before_each_delivered_edge)
{
    m_Starts = 0;
    m_Edges = 0;
    Hook_Clear();
    const HOOK_SUBSCRIPTION hooks[] = {
        { PROGRAM_EVENT_START, M_Start, nullptr },
        { PROGRAM_EVENT_VSYNC, M_VSync, nullptr },
    };
    CHECK(Result_Ignore(Hook_SubscribeAll(hooks, ARRAY_SIZE(hooks))));
    CHECK(Result_Ignore(M_InitReference()));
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
    Hook_Clear();
    NullShell_CloseFiles();
}

static void M_StartVersus(void *const context, void *const data)
{
    SESSION *const session = data;
    m_Session = session;
    session->mode = SESSION_TWO_PLAYER;
    session->demo = 0;
}

static INPUT_SAMPLE m_Input[2];

// Runs one tick on m_Input and returns the names the screen fakes logged
// during it.
static bool M_Tick(char trace[256])
{
    const int first = Fake_CallTotal();
    const bool running = g_GameDesc.tick(m_Input);
    trace[0] = 0;
    for (int i = first; Fake_CallAt(i) != nullptr; i++) {
        const size_t used = strlen(trace);
        snprintf(
            trace + used, 256 - used, "%s%s", used != 0 ? " " : "",
            Fake_CallAt(i));
    }
    return running;
}

static void M_Begin(const HOOK_FN on_start)
{
    FakeShell_Reset();
    fake_ScoresSaved = 0;
    memset(m_Input, 0, sizeof(m_Input));
    Hook_Clear();
    CHECK(
        Result_Ignore(Hook_Subscribe(PROGRAM_EVENT_START, on_start, nullptr)));
    CHECK(Result_Ignore(M_InitReference()));
    char trace[256];
    CHECK(M_Tick(trace));
}

static void M_End(void)
{
    g_GameDesc.shutdown();
    Hook_Clear();
    NullShell_CloseFiles();
}

static PROGRAM_VIEW M_View(void)
{
    PROGRAM_VIEW view;
    Program_GetView(&view);
    return view;
}

static void M_Story(void)
{
    char trace[256];
    fake_Screens.opening.action = OPENING_STORY;
    CHECK(M_Tick(trace));
    CHECK_EQ_STR(trace, "Opening_Update Selection_Begin");
    fake_Screens.opening.action = OPENING_NONE;
    m_Session->paletted[0] = 1;
}

static void M_Battle(void)
{
    char trace[256];
    M_Story();
    fake_Screens.selection.complete = true;
    CHECK(M_Tick(trace));
    fake_Screens.selection.complete = false;
    fake_Screens.stage_intro.complete = true;
    CHECK(M_Tick(trace));
    CHECK_EQ_STR(trace, "StageIntro_Update Gameplay_Begin Gameplay_Update");
    fake_Screens.stage_intro.complete = false;
    CHECK_EQ_INT(M_View().program, PROGRAM_MAIN);
}

TEST(score_view_saves_once_and_returns_to_a_fresh_opening_process)
{
    M_Begin(M_Capture);
    char trace[256];
    fake_Screens.opening.action = OPENING_SCORES;
    CHECK(M_Tick(trace));
    CHECK_EQ_STR(trace, "Opening_Update Scores_Begin");
    fake_Screens.opening.action = OPENING_NONE;
    CHECK_EQ_INT(M_View().program, PROGRAM_MAINL);
    CHECK(m_Session->show_scores);
    CHECK_EQ_INT(m_Session->stage, 255);
    CHECK_EQ_INT(g_FakeShell.save_settings_requests, 1);
    fake_Screens.scores.save_scores = true;
    CHECK(M_Tick(trace));
    CHECK_EQ_STR(trace, "Scores_Update");
    CHECK_EQ_INT(fake_ScoresSaved, 1);
    fake_Screens.scores = (SCORES_EVENTS) { .complete = true };
    CHECK(M_Tick(trace));
    CHECK_EQ_STR(
        trace, "Scores_Update Selection_Init MusicRoom_Init Opening_Begin");
    CHECK_EQ_INT(M_View().program, PROGRAM_OPENING);
    CHECK_EQ_INT(fake_ScoresSaved, 1);
    M_End();
}

TEST(versus_restart_skips_title_and_cancel_returns_to_cold_title)
{
    M_Begin(M_StartVersus);
    CHECK_EQ_INT(Fake_CallCount("Opening_Begin"), 0);
    CHECK_EQ_INT(Selection_GetKind(), SELECTION_TWO_PLAYER);
    CHECK(!m_Session->cpu[0]);
    CHECK(!m_Session->cpu[1]);
    char trace[256];
    fake_Screens.selection.cancelled = true;
    CHECK(M_Tick(trace));
    CHECK_EQ_STR(trace, "Selection_Update Opening_Begin");
    CHECK_EQ_INT(M_View().mode, SESSION_NONE);
    M_End();
}

TEST(main_story_handoff_and_cancel_resume_the_opening_process)
{
    M_Begin(M_Capture);
    M_Story();
    CHECK_EQ_INT(Selection_GetKind(), SELECTION_STORY);
    CHECK_EQ_INT(M_View().mode, SESSION_STORY);
    CHECK_EQ_INT(M_View().paletted[1], 255);
    CHECK(m_Session->cpu[1]);
    CHECK(!m_Session->cpu[0]);
    char trace[256];
    fake_Screens.selection.cancelled = true;
    CHECK(M_Tick(trace));
    CHECK_EQ_STR(trace, "Selection_Update Opening_Return");
    CHECK_EQ_INT(M_View().mode, SESSION_STORY);
    M_End();
}

TEST(story_selection_completes_into_mainl_with_fresh_replay_clock_and_input)
{
    M_Begin(M_Capture);
    M_Story();
    char trace[256];
    fake_Screens.selection.complete = true;
    CHECK(M_Tick(trace));
    CHECK_EQ_STR(trace, "Selection_Update StageIntro_Begin");
    const PROGRAM_VIEW view = M_View();
    CHECK_EQ_INT(view.program, PROGRAM_MAINL);
    CHECK_EQ_INT(view.paletted[0], 1);
    CHECK_EQ_INT(view.paletted[1], m_Session->opponents[0]);
    CHECK(Session_GetCharacter(view.paletted[1]) >= 0);
    CHECK_EQ_INT(view.count1, 0);
    CHECK_EQ_INT(view.count2, 0);
    CHECK_EQ_INT(view.input.single, 0);
    CHECK_EQ_INT(view.input.players[0], 0);
    CHECK_EQ_INT(g_FakeShell.save_settings_requests, 1);
    M_End();
}

TEST(opening_demo_enters_the_stage_intro)
{
    M_Begin(M_Capture);
    char trace[256];
    fake_Screens.opening.action = OPENING_DEMO;
    CHECK(M_Tick(trace));
    CHECK_EQ_STR(trace, "Opening_Update StageIntro_Begin");
    CHECK_EQ_INT(M_View().program, PROGRAM_MAINL);
    M_End();
}

TEST(stage_intro_hands_off_to_the_battle_in_the_same_tick)
{
    M_Begin(M_Capture);
    M_Battle();
    char trace[256];
    fake_Screens.gameplay.result = GAMEPLAY_QUIT;
    CHECK(M_Tick(trace));
    CHECK_EQ_STR(
        trace,
        "Gameplay_Update Gameplay_End Selection_Init MusicRoom_Init "
        "Opening_Begin");
    CHECK_EQ_INT(M_View().program, PROGRAM_OPENING);
    M_End();
}

TEST(battle_start_failure_stops_the_program)
{
    M_Begin(M_Capture);
    M_Story();
    char trace[256];
    fake_Screens.selection.complete = true;
    CHECK(M_Tick(trace));
    fake_Screens.selection.complete = false;
    Fake_Return(Gameplay_Begin, 1);
    fake_Screens.stage_intro.complete = true;
    CHECK(!M_Tick(trace));
    M_End();
}

TEST(story_loss_runs_winner_scores_and_game_over)
{
    for (size_t resume = 0; resume < 2; resume++) {
        M_Begin(M_Capture);
        M_Battle();
        char trace[256];
        m_Session->winner = 1;
        fake_Screens.gameplay.result = GAMEPLAY_COMPLETE;
        CHECK(M_Tick(trace));
        CHECK_EQ_STR(trace, "Gameplay_Update Gameplay_End Winner_Begin");
        fake_Screens.gameplay.result = GAMEPLAY_RUNNING;
        CHECK_EQ_INT(m_Session->stage, 1);
        fake_Screens.winner.complete = true;
        CHECK(M_Tick(trace));
        CHECK_EQ_STR(trace, "Winner_Update Scores_Begin");
        fake_Screens.winner.complete = false;
        CHECK(!m_Session->show_scores);
        fake_Screens.scores.complete = true;
        CHECK(M_Tick(trace));
        CHECK_EQ_STR(trace, "Scores_Update GameOver_Begin");
        fake_Screens.scores.complete = false;
        fake_Screens.game_over.result =
            resume != 0 ? GAME_OVER_RESUME : GAME_OVER_EXIT;
        CHECK(M_Tick(trace));
        CHECK_EQ_STR(
            trace,
            resume != 0 //
                ? "GameOver_Update StageIntro_Begin"
                : "GameOver_Update Selection_Init MusicRoom_Init "
                  "Opening_Begin");
        CHECK_EQ_INT(
            M_View().program, resume != 0 ? PROGRAM_MAINL : PROGRAM_OPENING);
        M_End();
    }
}

TEST(versus_loss_runs_winner_before_the_next_selection)
{
    M_Begin(M_Capture);
    M_Battle();
    char trace[256];
    m_Session->mode = SESSION_TWO_PLAYER;
    fake_Screens.gameplay.result = GAMEPLAY_COMPLETE;
    CHECK(M_Tick(trace));
    CHECK_EQ_STR(trace, "Gameplay_Update Gameplay_End Winner_Begin");
    fake_Screens.gameplay.result = GAMEPLAY_RUNNING;
    fake_Screens.winner.complete = true;
    CHECK(M_Tick(trace));
    CHECK_EQ_STR(
        trace, "Winner_Update Selection_Init MusicRoom_Init Selection_Begin");
    CHECK_EQ_INT(M_View().program, PROGRAM_OPENING);
    CHECK_EQ_INT(M_View().mode, SESSION_TWO_PLAYER);
    CHECK_EQ_INT(Selection_GetKind(), SELECTION_TWO_PLAYER);
    CHECK_EQ_INT(fake_ScoresSaved, 0);
    M_End();
}

TEST(story_wins_prepare_the_next_background_or_play_each_dialogue)
{
    for (int32_t part = -1; part < 2; part++) {
        M_Begin(M_Capture);
        M_Battle();
        char trace[256];
        m_Session->stage = 6 + part;
        m_Session->opponents[6] = 3;
        m_Session->opponents[7] = 15;
        m_Session->opponents[8] = 17;
        m_Session->winner = 0;
        fake_Screens.gameplay.result = GAMEPLAY_COMPLETE;
        CHECK(M_Tick(trace));
        fake_Screens.gameplay.result = GAMEPLAY_RUNNING;
        CHECK_EQ_INT(m_Session->stage, 7 + part);
        CHECK_EQ_INT(
            m_Session->paletted[1],
            part < 0 //
                ? 3
                : part == 0 //
                    ? 15
                    : 17);
        if (part == 1) {
            CHECK_EQ_STR(
                trace,
                "Gameplay_Update Gameplay_End Cutscene_Begin "
                "Cutscene_Update");
        } else {
            CHECK_EQ_STR(trace, "Gameplay_Update Gameplay_End Winner_Begin");
            if (part < 0) {
                fake_Screens.winner.caption_ready = true;
                CHECK(M_Tick(trace));
                CHECK_EQ_STR(
                    trace,
                    "Winner_Update StageIntro_DrawBackground Winner_Update");
                fake_Screens.winner.caption_ready = false;
            }
            fake_Screens.winner.complete = true;
            CHECK(M_Tick(trace));
            CHECK_EQ_STR(
                trace,
                part < 0 //
                    ? "Winner_Update StageIntro_Begin"
                    : "Winner_Update Cutscene_Begin Cutscene_Update");
            fake_Screens.winner.complete = false;
        }
        if (part >= 0) {
            CHECK_EQ_INT(fake_Screens.script, 100 + part);
            if (part == 1) {
                CHECK_EQ_INT(M_View().count2, 0);
            }
            m_Input[0].ok = true;
            fake_Screens.cutscene.sensed = true;
            CHECK(M_Tick(trace));
            CHECK_EQ_STR(trace, "Cutscene_Update");
            CHECK_EQ_INT(M_View().input.single, GAME_KEY_OK);
            m_Input[0].ok = false;
            fake_Screens.cutscene.sensed = false;
            fake_Screens.cutscene.complete = true;
            CHECK(M_Tick(trace));
            CHECK_EQ_STR(trace, "Cutscene_Update StageIntro_Begin");
        }
        CHECK_EQ_INT(M_View().program, PROGRAM_MAINL);
        M_End();
    }
}

TEST(music_room_returns_to_the_same_opening_menu_iteration)
{
    M_Begin(M_Capture);
    char trace[256];
    fake_Screens.opening.action = OPENING_MUSIC;
    CHECK(M_Tick(trace));
    CHECK_EQ_STR(trace, "Opening_Update MusicRoom_Begin MusicRoom_Update");
    fake_Screens.opening.action = OPENING_NONE;
    CHECK(M_Tick(trace));
    CHECK_EQ_STR(trace, "MusicRoom_Update");
    fake_Screens.music_room.complete = true;
    CHECK(M_Tick(trace));
    CHECK_EQ_STR(trace, "MusicRoom_Update Opening_Return");
    fake_Screens.music_room.complete = false;
    CHECK(M_Tick(trace));
    CHECK_EQ_STR(trace, "Opening_Update");
    CHECK_EQ_INT(M_View().program, PROGRAM_OPENING);
    CHECK_EQ_INT(g_FakeShell.save_settings_requests, 0);
    M_End();
}
