#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/test_fonts.h"
#include "tests/th095/th095_anm_builder.h"
#include "tests/th095/th095_data.h"
#include "th095/anm.h"
#include "th095/buttons.h"
#include "th095/game_time.h"
#include "th095/progress.h"
#include "th095/replay.h"
#include "th095/result_menu.h"
#include "th095/scenes/pause.h"
#include "th095/session.h"

#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/io/writer.h"
#include "stg/chain.h"
#include "stg/replay_files.h"

#include <SDL3/SDL.h>
#include <string.h>

// pause.anm's scripts.
#define M_PAUSE_SCRIPTS 21
#define M_LABEL_SCRIPT 9

static const TH095_DATA_FILE m_Version = { "th095_0102a.ver", "0102a" };
static char *m_Directory;

static const BUTTONS_SAMPLE m_None = {};
static const BUTTONS_SAMPLE m_Menu = { .menu = true };
static const BUTTONS_SAMPLE m_Down = { .down = true };
static const BUTTONS_SAMPLE m_Ok = { .photo = true };

static RESULT M_BeginHeld(const SCENE from)
{
    return OK;
}

static CHAIN_STATUS M_UpdateHeld(void)
{
    return CHAIN_CONTINUE;
}

// Stands for the stopped scene below the menu, and for the scenes that
// retry and quit switch to.
static const SCENE_STRATEGY m_Held = {
    .begin = M_BeginHeld,
    .update = M_UpdateHeld,
};

static const SCENE_STRATEGY *const m_Scenes[SCENE_COUNT] = {
    [SCENE_TITLE] = &m_Held,       [SCENE_OPTIONS] = &m_Held,
    [SCENE_HELP] = &m_Held,        [SCENE_GAMEPLAY] = &m_Held,
    [SCENE_PAUSE] = &g_ScenePause,
};

// Retry switches to the options and the end of a replay to the help, so
// that the test tells them from quit.
static const SCENE_EDGES m_Edges[SCENE_COUNT] = {
    [SCENE_GAMEPLAY] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_PAUSE, .push = SCENE_PAUSE },
        { .on = SCENE_EVENT_SCENE_FAILED, .push = SCENE_PAUSE },
        { .on = SCENE_EVENT_RETRY_SCENE, .switch_to = SCENE_OPTIONS },
        { .on = SCENE_EVENT_QUIT_SCENE, .switch_to = SCENE_TITLE },
        { .on = SCENE_EVENT_QUIT_REPLAY, .switch_to = SCENE_HELP }),
    [SCENE_PAUSE] =
        SCENE_EDGES_OF({ .on = SCENE_EVENT_RESUME_SCENE, .pop = true }),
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

// Writes text.anm with scripts 0 to M_LABEL_SCRIPT + 1, each holding a
// sprite of 128 by 32 pixels: the label's second line its own, below the
// one that the others share.
static void M_WriteText(void)
{
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 256, 64, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 128.0f, 32.0f);
    AnmBuilder_AddSprite(anm, 1, 0.0f, 32.0f, 128.0f, 32.0f);
    for (int32_t i = 0; i <= M_LABEL_SCRIPT + 1; i++) {
        const uint32_t args[1] = { i == M_LABEL_SCRIPT + 1 ? 1u : 0u };
        const int32_t script = AnmBuilder_BeginScript(anm, i);
        AnmBuilder_Instr(anm, script, 3, 0, 0, args, 1);
        AnmBuilder_Instr(anm, script, 63, 0, 0, args, 0);
        AnmBuilder_End(anm, script);
    }
    AnmBuilder_WriteFile(&builder, m_Directory, "text.anm");
}

// Writes pause.anm with its 21 scripts, text.anm and sprt/help.txt with
// three labels of group 0 around one of group 1, loads pause.anm and
// begins the stopped scene.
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
    M_WriteText();
    static const char help[] =
        "# labels\r\n"
        "level:0\r\nA%%\r\nB\r\n"
        "level:1\r\nC\r\nD\r\n"
        "level:0\r\nE\r\nF\r\n"
        "level:0\r\nG\r\nH\r\n"
        "end\r\n"
        "level:0\r\nI\r\nJ\r\n";
    char *const sprt = Str_Format("%s/sprt", m_Directory);
    SDL_CreateDirectory(sprt);
    Mem_Free(sprt);
    Th095Data_WriteFile(m_Directory, "sprt/help.txt", help, strlen(help));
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

TEST(menu_pauses_at_full_speed_and_resumes_8_frames_after_menu_again)
{
    M_Setup("pause");
    GameTime_SlowDown(0.25f);
    Scene_Notify(SCENE_EVENT_PAUSE);
    M_Run(1, &m_None);
    CHECK(Scene_IsOpen(SCENE_PAUSE));
    CHECK(GameTime_GetSpeed() == 1.0f);
    // The menu ignores its first 10 frames.
    M_Run(1, &m_Menu);
    M_Run(8, &m_None);
    M_Run(1, &m_Menu);
    M_Run(7, &m_None);
    CHECK(Scene_IsOpen(SCENE_PAUSE));
    M_Run(1, &m_None);
    CHECK(!Scene_IsOpen(SCENE_PAUSE));
    CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
    CHECK(GameTime_GetSpeed() == 0.25f);
    M_Teardown();
}

TEST(retry_in_the_pause_menu_keeps_the_scene_held_until_the_switch)
{
    M_Setup("pause_retry");
    Scene_Notify(SCENE_EVENT_PAUSE);
    M_Run(10, &m_None);
    M_Run(1, &m_Down);
    M_Run(1, &m_Ok);
    M_Run(8, &m_None);
    CHECK(Scene_IsOpen(SCENE_PAUSE));
    CHECK(Scene_IsSwitching());
    CHECK(g_Session->restarted);
    CHECK(Scene_Apply() == SCENE_APPLY_SWITCHED);
    CHECK(Scene_IsOpen(SCENE_OPTIONS));
    M_Teardown();
}

TEST(quit_in_the_failed_menu_returns_to_the_title)
{
    M_Setup("failed_quit");
    Scene_Notify(SCENE_EVENT_SCENE_FAILED);
    M_Run(10, &m_None);
    M_Run(1, &m_Down);
    M_Run(1, &m_Ok);
    M_Run(8, &m_None);
    CHECK(!g_Session->restarted);
    CHECK(Scene_Apply() == SCENE_APPLY_SWITCHED);
    CHECK(Scene_IsOpen(SCENE_TITLE));
    M_Teardown();
}

TEST(the_failed_menu_shows_the_next_of_the_files_labels)
{
    M_Setup("labels");
    // The cursor stands on the last of group 0's three labels.
    Progress_TakeNextLabel(0, 10);
    Progress_TakeNextLabel(0, 10);
    Scene_Notify(SCENE_EVENT_SCENE_FAILED);
    M_Run(1, &m_None);
    // The menu took the last label and moved the cursor back to the first.
    CHECK_EQ_INT(Progress_TakeNextLabel(0, 10), 0);
    M_Teardown();
}

// Copies the pixels of text.anm's texture.
static uint8_t *M_CopyText(void)
{
    const IMAGE *const image = Anm_GetTextureImage(ANM_SLOT_TEXTURE(0, 0));
    CHECK(image != nullptr);
    return Mem_Dup(image->pixels, (size_t)image->width * image->height * 4);
}

// Returns whether the label sprite holds what text renders to it.
static bool M_LabelShows(const uint8_t *const shown, const char *const text)
{
    ANM_VM vm = {};
    Anm_StartScript(&vm, 0, M_LABEL_SCRIPT);
    vm.font_width = 18;
    vm.font_height = 18;
    CHECK(IS_OK(Anm_RenderText(&vm, 0xffe0c0u, 0x300000u, "%s", text)));
    uint8_t *const pixels = M_CopyText();
    const bool same = memcmp(pixels, shown, 256 * 64 * 4) == 0;
    Mem_Free(pixels);
    return same;
}

TEST(a_failed_label_shows_each_double_percent_as_one)
{
    TestFonts_UseBuiltin();
    M_Setup("label_percent");
    CHECK(Result_Log(Anm_InitText(nullptr), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Anm_Load(0, "text.anm"), LOG_LEVEL_ERROR));
    Scene_Notify(SCENE_EVENT_SCENE_FAILED);
    M_Run(1, &m_None);
    uint8_t *const shown = M_CopyText();
    CHECK(!M_LabelShows(shown, "A%%"));
    CHECK(M_LabelShows(shown, "A%"));
    Mem_Free(shown);
    Anm_ShutdownText();
    M_Teardown();
}

TEST(save_replay_in_the_failed_menu_opens_the_slots_until_cancel)
{
    M_Setup("failed_save");
    Scene_Notify(SCENE_EVENT_SCENE_FAILED);
    M_Run(10, &m_None);
    M_Run(1, &m_Down);
    M_Run(1, &m_None);
    M_Run(1, &m_Down);
    M_Run(1, &m_Ok);
    M_Run(9, &m_None);
    CHECK(Scene_IsOpen(SCENE_PAUSE));
    CHECK(Scene_Apply() == SCENE_APPLY_NOTHING);
    M_Run(1, &m_Menu);
    CHECK_EQ_INT(ResultMenu_GetChoice(), 2);
    CHECK_EQ_INT(ResultMenu_GetFrames(), 1);
    M_Teardown();
}

TEST(the_failed_menu_over_a_replay_ends_it_without_a_label)
{
    M_Setup("playback_end");
    M_StartPlayback();
    Scene_Notify(SCENE_EVENT_SCENE_FAILED);
    M_Run(10, &m_None);
    CHECK_EQ_INT(ResultMenu_GetChoice(), 1);
    CHECK_EQ_INT(Progress_TakeNextLabel(0, 10), 0);
    M_Run(1, &m_Ok);
    M_Run(7, &m_None);
    CHECK(Scene_Apply() == SCENE_APPLY_NOTHING);
    M_Run(1, &m_None);
    CHECK(Scene_Apply() == SCENE_APPLY_SWITCHED);
    CHECK(Scene_IsOpen(SCENE_HELP));
    M_StopPlayback();
    M_Teardown();
}

TEST(replay_in_the_failed_menu_over_a_replay_plays_it_again)
{
    M_Setup("playback_replay");
    M_StartPlayback();
    Scene_Notify(SCENE_EVENT_SCENE_FAILED);
    M_Run(10, &m_None);
    M_Run(1, &m_Down);
    CHECK_EQ_INT(ResultMenu_GetChoice(), 0);
    M_Run(1, &m_Ok);
    M_Run(8, &m_None);
    CHECK(g_Session->restarted);
    CHECK(Scene_Apply() == SCENE_APPLY_SWITCHED);
    CHECK(Scene_IsOpen(SCENE_OPTIONS));
    M_StopPlayback();
    M_Teardown();
}
