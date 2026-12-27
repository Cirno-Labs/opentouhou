#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th095/th095_anm_builder.h"
#include "tests/th095/th095_data.h"
#include "th095/anm.h"
#include "th095/buttons.h"
#include "th095/game_time.h"
#include "th095/photo/print.h"
#include "th095/player.h"
#include "th095/progress.h"
#include "th095/replay.h"
#include "th095/result_menu.h"
#include "th095/saves.h"
#include "th095/scenes/result.h"
#include "th095/session.h"

#include "core/base/memory.h"
#include "core/host/null.h"
#include "core/io/writer.h"
#include "stg/chain.h"
#include "stg/replay_files.h"

#include <string.h>

// pause.anm's scripts.
#define M_PAUSE_SCRIPTS 21

static const TH095_DATA_FILE m_Version = { "th095_0102a.ver", "0102a" };
static char *m_Directory;

static const BUTTONS_SAMPLE m_None = {};
static const BUTTONS_SAMPLE m_Up = { .up = true };
static const BUTTONS_SAMPLE m_Down = { .down = true };
static const BUTTONS_SAMPLE m_Cancel = { .menu = true };
static const BUTTONS_SAMPLE m_Ok = { .photo = true };
static const BUTTONS_SAMPLE m_Right = { .right = true };
static const BUTTONS_SAMPLE m_Pick = { .pick = true };

static RESULT M_BeginHeld(const SCENE from)
{
    return OK;
}

static CHAIN_STATUS M_UpdateHeld(void)
{
    return CHAIN_CONTINUE;
}

// Stands for the stopped scene below the screen, and for the scenes that
// its choices switch to.
static const SCENE_STRATEGY m_Held = {
    .begin = M_BeginHeld,
    .update = M_UpdateHeld,
};

static const SCENE_STRATEGY *const m_Scenes[SCENE_COUNT] = {
    [SCENE_TITLE] = &m_Held,  [SCENE_OPTIONS] = &m_Held,
    [SCENE_SELECT] = &m_Held, [SCENE_GAMEPLAY] = &m_Held,
    [SCENE_HELP] = &m_Held,   [SCENE_RESULT] = &g_SceneResult,
};

// Each choice switches to a scene of its own, which the tests tell apart.
static const SCENE_EDGES m_Edges[SCENE_COUNT] = {
    [SCENE_GAMEPLAY] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_SCENE_CLEARED, .push = SCENE_RESULT },
        { .on = SCENE_EVENT_RETRY_SCENE, .switch_to = SCENE_OPTIONS },
        { .on = SCENE_EVENT_NEXT_SCENE, .switch_to = SCENE_SELECT },
        { .on = SCENE_EVENT_QUIT_SCENE, .switch_to = SCENE_TITLE },
        { .on = SCENE_EVENT_QUIT_REPLAY, .switch_to = SCENE_HELP }),
};

static RESULT M_BeginScene(const SCENE scene, const SCENE from)
{
    return SceneStrategy_Begin(m_Scenes[scene], from);
}

static const SCENE_FLOW m_Flow = {
    .edges = m_Edges,
    .scene_count = SCENE_COUNT,
    .first = SCENE_GAMEPLAY,
    .begin_scene = M_BeginScene,
    .end_scene = SceneStrategy_End,
};

// Writes pause.anm with its 21 scripts, loads it and begins the stopped
// scene.
static void M_Setup(const char *const case_name)
{
    m_Directory = TestDir_Prepare(case_name);
    Th095Data_WriteArchive(m_Directory, &m_Version, 1);
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 16, 16, "@");
    for (int32_t i = 0; i < M_PAUSE_SCRIPTS; i++) {
        AnmBuilder_End(anm, AnmBuilder_BeginScript(anm, i));
    }
    AnmBuilder_WriteFile(&builder, m_Directory, "pause.anm");
    GfxRecorder_Start();
    CHECK(Result_Log(Th095Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    Session_Reset();
    Progress_Reset();
    CHECK(Result_Log(ResultMenu_Load(), LOG_LEVEL_ERROR));
    CHECK(IS_OK(SceneStrategy_InitAll(m_Scenes, SCENE_COUNT)));
    Scene_Init(&m_Flow, &g_HeapAllocator);
    CHECK(Scene_Apply() == SCENE_APPLY_SWITCHED);
}

static void M_Teardown(void)
{
    Chain_Shutdown();
    ResultMenu_Remove();
    Anm_Shutdown();
    Th095Data_Unmount();
    GfxRecorder_Stop();
    GameTime_Resume();
    Mem_Free(m_Directory);
}

// Runs calcs with input held.
static void M_Run(const int32_t calcs, const BUTTONS_SAMPLE *const input)
{
    for (int32_t i = 0; i < calcs; i++) {
        Buttons_Latch(input);
        Buttons_Update();
        Chain_RunCalc();
    }
}

TEST(the_screen_opens_on_return_and_next_scene_picks_the_next)
{
    M_Setup("next_scene");
    Session_SetScene(2, 0);
    Scene_Notify(SCENE_EVENT_SCENE_CLEARED);
    M_Run(10, &m_None);
    CHECK(Scene_IsOpen(SCENE_RESULT));
    // Next scene is above return.
    M_Run(1, &m_Up);
    M_Run(1, &m_Ok);
    M_Run(8, &m_None);
    CHECK_EQ_INT(g_Session->level, 2);
    CHECK_EQ_INT(g_Session->scene, 1);
    CHECK(Scene_Apply() == SCENE_APPLY_SWITCHED);
    CHECK(Scene_IsOpen(SCENE_SELECT));
    M_Teardown();
}

TEST(the_cursor_skips_next_scene_after_the_last_scene_of_a_level)
{
    M_Setup("last_scene");
    const int32_t last = Saves_CountScenes(2) - 1;
    Session_SetScene(2, last);
    Scene_Notify(SCENE_EVENT_SCENE_CLEARED);
    M_Run(10, &m_None);
    M_Run(1, &m_Up);
    M_Run(1, &m_Ok);
    M_Run(8, &m_None);
    CHECK_EQ_INT(g_Session->scene, last);
    CHECK(g_Session->restarted);
    CHECK(Scene_Apply() == SCENE_APPLY_SWITCHED);
    CHECK(Scene_IsOpen(SCENE_OPTIONS));
    M_Teardown();
}

TEST(the_screen_saves_the_run_in_the_scene_record)
{
    M_Setup("record");
    Session_SetScene(1, 3);
    Session_AddScore(12340);
    Scene_Notify(SCENE_EVENT_SCENE_CLEARED);
    M_Run(1, &m_None);
    const SCORE_RECORD *const record = Progress_GetRecord(1, 3);
    CHECK(record->saved);
    CHECK((record->flags & SCORE_RECORD_CAPTURED) != 0);
    CHECK_EQ_INT(record->high_score, 12340);
    M_Teardown();
}

#define M_REPLAY_PATH "replay/th95_01.rpy"

// Records an empty replay and starts playing it.
static void M_StartPlayback(void)
{
    Replay_Select(nullptr);
    CHECK(Result_Log(Replay_Register(), LOG_LEVEL_ERROR));
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    const REPLAY_SAVE_INFO info = { .name = "AYA", .date = 1 };
    CHECK(Result_Log(Replay_Save(&writer, &info), LOG_LEVEL_ERROR));
    Replay_Discard();
    const size_t size = Writer_Tell(&writer);
    size_t capacity = 0;
    uint8_t *const data = Writer_TakeBuffer(&writer, &capacity);
    CHECK(Result_Ignore(Writer_Close(&writer)));
    ReplayFiles_Add(M_REPLAY_PATH, Mem_Dup(data, size), size);
    Allocator_Free(&g_HeapAllocator, data, capacity);
    Replay_Select(M_REPLAY_PATH);
    CHECK(Result_Log(Replay_Register(), LOG_LEVEL_ERROR));
    CHECK(Replay_IsPlaying());
}

static void M_StopPlayback(void)
{
    Replay_Discard();
    Replay_Select(nullptr);
    ReplayFiles_Clear();
}

TEST(over_a_replay_the_screen_keeps_no_record_and_end_leaves_it)
{
    M_Setup("playback_end");
    M_StartPlayback();
    Session_SetScene(1, 3);
    Session_AddScore(12340);
    Scene_Notify(SCENE_EVENT_SCENE_CLEARED);
    M_Run(10, &m_None);
    CHECK(!Progress_GetRecord(1, 3)->saved);
    CHECK_EQ_INT(ResultMenu_GetChoice(), 1);
    M_Run(1, &m_Ok);
    M_Run(8, &m_None);
    CHECK(Scene_Apply() == SCENE_APPLY_SWITCHED);
    CHECK(Scene_IsOpen(SCENE_HELP));
    M_StopPlayback();
    M_Teardown();
}

TEST(replay_over_a_replay_plays_it_again)
{
    M_Setup("playback_replay");
    M_StartPlayback();
    Scene_Notify(SCENE_EVENT_SCENE_CLEARED);
    M_Run(10, &m_None);
    M_Run(1, &m_Up);
    CHECK_EQ_INT(ResultMenu_GetChoice(), 0);
    M_Run(1, &m_Ok);
    M_Run(8, &m_None);
    CHECK(g_Session->restarted);
    CHECK(Scene_Apply() == SCENE_APPLY_SWITCHED);
    CHECK(Scene_IsOpen(SCENE_OPTIONS));
    M_StopPlayback();
    M_Teardown();
}

// Files a photo of score in slot and lets its shutter close.
static void M_TakePhoto(const int32_t slot, const int32_t score)
{
    const PHOTO_SCORE photo = { .score = score };
    PhotoPrint_Show(slot, (VEC3) { 0.0f, 200.0f, 0.0f }, 80, 60, &photo);
    M_Run(36, &m_None);
}

TEST(right_turns_the_prints_and_s_saves_the_one_shown)
{
    M_Setup("best_shot");
    CHECK(Result_Ignore(NullHost_OpenFiles(nullptr, m_Directory)));
    Saves_Load();
    CHECK(Result_Log(PhotoPrint_Register(), LOG_LEVEL_ERROR));
    PlayerCamera_SetPhotoLimit(3);
    M_TakePhoto(0, 300);
    M_TakePhoto(1, 700);
    M_TakePhoto(2, 500);
    Scene_Notify(SCENE_EVENT_SCENE_CLEARED);
    M_Run(11, &m_None);
    const SCORE_RECORD *const record = Progress_GetRecord(0, 0);
    // The best print shows first.
    M_Run(1, &m_Pick);
    CHECK_EQ_INT(record->best_shot.score, 700);
    M_Run(1, &m_Right);
    M_Run(1, &m_Pick);
    CHECK_EQ_INT(record->best_shot.score, 500);
    CHECK(record->saved);
    // The photo takes the null host's date.
    CHECK_EQ_INT(record->best_shot_time, 0);
    // Right wraps from the last print of the limit to the first.
    M_Run(1, &m_Right);
    M_Run(1, &m_Pick);
    CHECK_EQ_INT(record->best_shot.score, 300);
    PhotoPrint_Remove();
    Saves_Free();
    NullHost_CloseFiles();
    M_Teardown();
}

TEST(save_replay_opens_the_slots_and_cancel_gives_the_menu_back)
{
    M_Setup("save_replay");
    Session_SetScene(2, 0);
    Scene_Notify(SCENE_EVENT_SCENE_CLEARED);
    M_Run(10, &m_None);
    M_Run(1, &m_Down);
    M_Run(1, &m_Ok);
    M_Run(9, &m_None);
    CHECK(Scene_IsOpen(SCENE_RESULT));
    M_Run(1, &m_Cancel);
    CHECK_EQ_INT(ResultMenu_GetChoice(), 3);
    CHECK_EQ_INT(ResultMenu_GetFrames(), 1);
    // Next scene is above return, two above save replay.
    M_Run(10, &m_None);
    M_Run(1, &m_Up);
    M_Run(1, &m_None);
    M_Run(1, &m_Up);
    M_Run(1, &m_Ok);
    M_Run(8, &m_None);
    CHECK_EQ_INT(g_Session->scene, 1);
    M_Teardown();
}
