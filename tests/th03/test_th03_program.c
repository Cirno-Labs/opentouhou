#include "tests/host_fake.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th03/fakes/data.h"
#include "tests/th03/fakes/fake.h"
#include "tests/th03/fakes/scene.h"
#include "th03/audio.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/input.h"
#include "th03/program.h"

#include "core/audio.h"
#include "core/audio/backend.h"
#include "core/base/hook.h"
#include "core/base/memory.h"
#include "core/host.h"
#include "core/host/null.h"
#include "core/vfs.h"
#include "pc98/zun/palette.h"

#include <SDL3/SDL.h>
#include <string.h>

static void M_SetDifficulty(const int32_t difficulty)
{
    SETTINGS settings = *g_Settings;
    settings.difficulty = difficulty;
    Settings_Set(&settings);
}

static RESULT M_InitReference(void)
{
    Fake_Reset();
    SETTINGS settings = *g_Settings;
    settings.fix_debouncing = false;
    Settings_Set(&settings);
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
    CHECK_EQ_INT(g_WaitVSync->count2, m_Edges);
    CHECK_EQ_INT(g_Text->blink_frame, m_Edges & 127);
    CHECK_EQ_INT(g_Session->seed, 0x12345678);
    CHECK_EQ_INT(g_InputKept->players[0], 0);
    CHECK_EQ_INT(g_InputKept->players[1], 0);
    m_Edges++;
}

TEST(startup_ticks_and_shutdown_repeat)
{
    for (size_t run = 0; run < 2; run++) {
        FakeHost_Reset();
        CHECK(Result_Ignore(M_InitReference()));
        INPUT_SAMPLE samples[2] = {};
        for (size_t i = 0; i < 60; i++) {
            samples[0].frame_microseconds += 16667;
            CHECK(g_GameDesc.tick(samples));
        }
        CHECK_EQ_INT(g_Text->blink_frame, 56);
        CHECK_EQ_INT(Fake_CallCount("Scene_Register"), 1);
        CHECK_EQ_INT(Fake_CallCount("Scene_Update"), 60);
        Fake_Return(Scene_Update, false);
        CHECK(!g_GameDesc.tick(samples));
        g_GameDesc.shutdown();
        g_GameDesc.shutdown();
        CHECK(!g_GameDesc.tick(samples));
        NullHost_CloseFiles();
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
    FakeHost_Reset();
    CHECK(Result_Ignore(Audio_Init()));
    CHECK(Result_Ignore(M_InitReference()));
    INPUT_SAMPLE samples[2] = {};
    samples[0].origin_microseconds = 1000000;
    samples[0].frame_microseconds = 1000000;
    CHECK(g_GameDesc.tick(samples));
    Audio_PlayEffect(4);
    Audio_UpdateEffects();
    samples[0].frame_microseconds += 100000;
    CHECK(g_GameDesc.tick(samples));
    float pcm[9600];
    M_Mix(pcm, 4800);
    bool audible = false;
    for (size_t i = 0; i < ARRAY_SIZE(pcm); i++) {
        audible |= pcm[i] != 0;
    }
    CHECK(audible);
    CHECK(g_GameDesc.tick(samples));
    M_Mix(pcm, 4800);
    for (size_t i = 0; i < ARRAY_SIZE(pcm); i++) {
        CHECK(pcm[i] == 0);
    }
    g_GameDesc.shutdown();
    Audio_PlayEffect(4);
    Audio_UpdateEffects();
    M_Mix(pcm, 4800);
    for (size_t i = 0; i < ARRAY_SIZE(pcm); i++) {
        CHECK(pcm[i] == 0);
    }
    Audio_Shutdown();
    NullHost_CloseFiles();
}

TEST(failed_startup_can_be_shutdown_and_retried)
{
    M_SetDifficulty(4);
    CHECK(!Result_Ignore(M_InitReference()));
    g_GameDesc.shutdown();
    M_SetDifficulty(0);
    CHECK(Result_Ignore(M_InitReference()));
    g_GameDesc.shutdown();
    CHECK_EQ_INT(g_GameDesc.data_file_count, 3);
    CHECK_EQ_STR(g_GameDesc.data_files[0], "夢時空1.DAT");
    CHECK_EQ_STR(g_GameDesc.data_files[1], "夢時空2.DAT");
    CHECK_EQ_STR(g_GameDesc.data_files[2], "TOUHOU.DAT");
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
    NullHost_CloseFiles();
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
    NullHost_CloseFiles();
}

TEST(original_settings_are_imported_before_the_resident_session_begins)
{
    const SETTINGS saved = *g_Settings;
    char *const original = TestDir_Prepare("original");
    char *const path = TestDir_Join(original, "yume.cfg");
    const uint8_t yume[8] = { 0, 2, 3 };
    TestDir_Write(path, yume, sizeof(yume));
    Mem_Free(path);
    CHECK(Result_Ignore(Vfs_MountDir(Host_GetFiles(), "", original, 0, false)));
    Mem_Free(original);
    Hook_Clear();
    CHECK(
        Result_Ignore(Hook_Subscribe(PROGRAM_EVENT_START, M_Capture, nullptr)));
    CHECK(Result_Ignore(M_InitReference()));
    INPUT_SAMPLE input[2] = {};
    CHECK(g_GameDesc.tick(input));
    CHECK_EQ_INT(m_Session->options.music, 0);
    CHECK_EQ_INT(m_Session->options.difficulty, 3);
    CHECK_EQ_INT(m_Session->options.keys, 2);
    g_GameDesc.shutdown();
    Hook_Clear();
    Settings_Set(&saved);
    NullHost_CloseFiles();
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
    NullHost_CloseFiles();
}

TEST(a_scene_of_another_original_program_restarts_its_clock_and_input)
{
    FakeHost_Reset();
    CHECK(Result_Ignore(M_InitReference()));
    INPUT_SAMPLE samples[2] = {};
    samples[0].shot = true;
    for (size_t i = 0; i < 60; i++) {
        samples[0].frame_microseconds += 16667;
        CHECK(g_GameDesc.tick(samples));
    }
    Input_KeepMerged(g_Input);
    fake_Scene.stack.scenes[0] = SCENE_SELECT;
    fake_Scene.enter(SCENE_TITLE);
    fake_Scene.stack.scenes[0] = SCENE_TITLE;
    fake_Scene.enter(SCENE_NONE);
    CHECK_EQ_INT(*g_ProgramKind, PROGRAM_OPENING);
    CHECK_EQ_INT(g_WaitVSync->count2, 0);
    CHECK_EQ_INT(g_InputKept->single, 0);
    for (size_t i = 0; i < 60; i++) {
        samples[0].frame_microseconds += 16667;
        CHECK(g_GameDesc.tick(samples));
    }
    Input_KeepMerged(g_Input);
    fake_Scene.stack.scenes[0] = SCENE_MUSIC_ROOM;
    fake_Scene.enter(SCENE_TITLE);
    CHECK_EQ_INT(*g_ProgramKind, PROGRAM_OPENING);
    CHECK(g_WaitVSync->count2 != 0);
    CHECK(g_InputKept->single != 0);
    fake_Scene.stack.scenes[0] = SCENE_STAGE_INTRO;
    fake_Scene.enter(SCENE_SELECT);
    CHECK_EQ_INT(*g_ProgramKind, PROGRAM_MAINL);
    CHECK_EQ_INT(g_WaitVSync->count2, 0);
    CHECK_EQ_INT(g_InputKept->single, 0);
    fake_Scene.stack.scenes[0] = SCENE_BATTLE;
    fake_Scene.enter(SCENE_STAGE_INTRO);
    CHECK_EQ_INT(*g_ProgramKind, PROGRAM_MAIN);
    fake_Scene.stack.scenes[0] = SCENE_STAGE_INTRO;
    g_GameDesc.shutdown();
    NullHost_CloseFiles();
}

static void M_ShowLogo(void *const arg, void *const data)
{
    SESSION *const session = data;
    session->logo_shown = true;
}

TEST(a_shown_logo_starts_the_program_at_the_opening)
{
    FakeHost_Reset();
    Hook_Clear();
    CHECK(Result_Ignore(
        Hook_Subscribe(PROGRAM_EVENT_START, M_ShowLogo, nullptr)));
    CHECK(Result_Ignore(M_InitReference()));
    const INPUT_SAMPLE samples[2] = {};
    CHECK(g_GameDesc.tick(samples));
    CHECK_EQ_INT(fake_Scene.first, SCENE_OPENING);
    g_GameDesc.shutdown();
    Hook_Clear();
    NullHost_CloseFiles();
}
