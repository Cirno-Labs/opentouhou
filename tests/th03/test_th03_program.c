#include "tests/shell_fake.h"
#include "tests/test.h"
#include "tests/th03/fakes/data.h"
#include "tests/th03/fakes/fake.h"
#include "tests/th03/fakes/saves.h"
#include "tests/th03/fakes/scene.h"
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
        CHECK_EQ_INT(g_Text->blink_frame, 56);
        CHECK_EQ_INT(Fake_CallCount("Scene_Init"), 1);
        CHECK_EQ_INT(Fake_CallCount("Scene_Update"), 61);
        Fake_Return(Scene_Update, false);
        CHECK(!g_GameDesc.tick(samples));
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

TEST(a_scene_of_another_original_program_restarts_its_clock_and_input)
{
    FakeShell_Reset();
    CHECK(Result_Ignore(M_InitReference()));
    INPUT_SAMPLE samples[2] = {};
    samples[0].shot = true;
    for (size_t i = 0; i < 60; i++) {
        samples[0].frame_microseconds += 16667;
        CHECK(g_GameDesc.tick(samples));
    }
    Input_Keep(g_Input, true);
    fake_Scene.scene = SCENE_SELECTION;
    Program_Enter(SCENE_TITLE);
    fake_Scene.scene = SCENE_TITLE;
    Program_Enter(SCENE_NONE);
    PROGRAM_VIEW view;
    Program_GetView(&view);
    CHECK_EQ_INT(view.program, PROGRAM_OPENING);
    CHECK_EQ_INT(view.count2, 0);
    CHECK_EQ_INT(view.input.single, 0);
    for (size_t i = 0; i < 60; i++) {
        samples[0].frame_microseconds += 16667;
        CHECK(g_GameDesc.tick(samples));
    }
    Input_Keep(g_Input, true);
    fake_Scene.scene = SCENE_MUSIC_ROOM;
    Program_Enter(SCENE_TITLE);
    Program_GetView(&view);
    CHECK_EQ_INT(view.program, PROGRAM_OPENING);
    CHECK(view.count2 != 0);
    CHECK(view.input.single != 0);
    fake_Scene.scene = SCENE_STAGE_INTRO;
    Program_Enter(SCENE_SELECTION);
    Program_GetView(&view);
    CHECK_EQ_INT(view.program, PROGRAM_MAINL);
    CHECK_EQ_INT(view.count2, 0);
    CHECK_EQ_INT(view.input.single, 0);
    fake_Scene.scene = SCENE_BATTLE;
    Program_Enter(SCENE_STAGE_INTRO);
    Program_GetView(&view);
    CHECK_EQ_INT(view.program, PROGRAM_MAIN);
    fake_Scene.scene = SCENE_STAGE_INTRO;
    g_GameDesc.shutdown();
    NullShell_CloseFiles();
}
