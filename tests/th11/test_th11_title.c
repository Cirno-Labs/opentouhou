#include "tests/gfx_recorder.h"
#include "tests/host_fake.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th11/th11_data.h"
#include "tests/th11/th11_loading.h"
#include "th11/anm.h"
#include "th11/ascii.h"
#include "th11/frame_timing.h"
#include "th11/game.h"
#include "th11/loading.h"
#include "th11/menu.h"
#include "th11/progress.h"
#include "th11/replay.h"
#include "th11/saves.h"
#include "th11/scenes/title.h"
#include "th11/settings.h"
#include "th11/sound.h"

#include "core/base/hook.h"
#include "core/base/memory.h"
#include "core/io/file.h"
#include "core/io/writer.h"
#include "stg/replay_files.h"

#include <string.h>

static char *m_Directory;
static int32_t m_Starts;
static bool m_ActiveInput;
static double m_ClockAtStart;

static SCENE_FLOW m_Flow;
static SCENE_EVENT_START_ARGS m_Launch;
static int32_t m_Launches;

static RESULT M_GameplayBegin(const SCENE from)
{
    CHECK_EQ_INT(g_SceneStack->payload_size, sizeof(m_Launch));
    memcpy(&m_Launch, g_SceneStack->payload, sizeof(m_Launch));
    m_Launches++;
    return OK;
}

static CHAIN_STATUS M_GameplayUpdate(void)
{
    return CHAIN_CONTINUE;
}

static const SCENE_STRATEGY m_Gameplay = {
    .begin = M_GameplayBegin,
    .update = M_GameplayUpdate,
    .calc_priority = 6,
};

static RESULT M_BeginScene(const SCENE scene, const SCENE from)
{
    return scene == SCENE_GAMEPLAY //
        ? SceneStrategy_Begin(&m_Gameplay, from)
        : g_SceneFlow.begin_scene(scene, from);
}

static void M_AllowGameplay(void)
{
    m_Flow = g_SceneFlow;
    m_Flow.begin_scene = M_BeginScene;
    Scene_Init(&m_Flow, &g_HeapAllocator);
    m_Launches = 0;
    memset(&m_Launch, 0, sizeof(m_Launch));
}

static void M_Start(void *const arg, void *const data)
{
    m_Starts++;
    m_ClockAtStart = g_FrameTiming->clock_seconds;
    CHECK(g_Loading->frames >= 180);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_ENTER);
    CHECK(Anm_GetFile(1) == nullptr);
    if (m_ActiveInput) {
        const BUTTONS_SAMPLE sample = { .down = true, .digit_5 = true };
        Buttons_Latch(&sample);
    }
}

static bool M_Tick(const uint32_t word)
{
    const BUTTONS_SAMPLE sample = Buttons_DecodeWord(word);
    Gfx_BeginTick((GFX_COLOR) {});
    const bool running = Game_Tick(&sample);
    Gfx_EndTick();
    return running;
}

static void M_Frames(const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        CHECK(M_Tick(0));
    }
}

static void M_Setup(void)
{
    m_Directory = TestDir_Prepare("title");
    Th11Loading_WriteFiles(m_Directory);
    const TH11_DATA_FILE version = { "th11_0100a.ver", "0100a" };
    Th11Data_WriteArchive(m_Directory, &version, 1);
    GfxRecorder_Start();
    CHECK(Result_Ignore(Th11Data_Mount(m_Directory)));
    FakeHost_Reset();
    Saves_Load();
    Settings_Reset();
    Title_Reset();
    m_Starts = 0;
    m_ActiveInput = false;
    CHECK(Result_Ignore(Hook_Subscribe(TITLE_EVENT_START, M_Start, nullptr)));
    CHECK(Result_Ignore(Game_Init()));
    CHECK(Result_Ignore(Loading_Register()));
}

static void M_Teardown(void)
{
    Game_Shutdown();
    Saves_Free();
    Hook_Unsubscribe(TITLE_EVENT_START, M_Start, nullptr);
    ReplayFiles_Clear();
    Th11Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

static void M_Ready(void)
{
    M_Frames(181);
    CHECK_EQ_INT(m_Starts, 1);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_MAIN);
    CHECK_EQ_INT(g_Menu->phase, 1);
    M_Frames(83);
    CHECK_EQ_INT(g_Menu->phase, 2);
}

static void M_Choose(void)
{
    CHECK(M_Tick(BUTTONS_MASK_ok));
    M_Frames(22);
}

static void M_ActivePage(void)
{
    M_Frames(9);
    CHECK_EQ_INT(g_Menu->phase, 2);
}

TEST(loading_boundary_precedes_buttons_and_first_controller_calc)
{
    M_Setup();
    M_Frames(179);
    CHECK_EQ_INT(m_Starts, 0);
    CHECK_EQ_INT(g_Loading->frames, 179);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_ENTER);
    M_Frames(1);
    CHECK_EQ_INT(m_Starts, 0);
    m_ActiveInput = true;
    Gfx_BeginTick((GFX_COLOR) {});
    CHECK(Game_Tick(&(BUTTONS_SAMPLE) {
        .frame_microseconds = UINT64_C(1700000001250000),
        .origin_microseconds = UINT64_C(1700000000000000),
    }));
    Gfx_EndTick();
    CHECK(m_ClockAtStart == 1.25);
    CHECK_EQ_INT(m_Starts, 1);
    CHECK_EQ_INT(g_Buttons->pressed, BUTTONS_MASK_down);
    CHECK_EQ_INT(Buttons_GetDigit(), 5);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_MAIN);
    CHECK_EQ_INT(g_Menu->timer.current, 1);
    CHECK(Anm_GetFile(2) != nullptr);
    M_Teardown();
}

TEST(title_opening_milestones_music_and_locked_extra)
{
    M_Setup();
    M_Frames(181);
    CHECK(Menu_IsShown(79) && Menu_IsShown(83));
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].count, 8);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].disabled[0], 1);
    M_Frames(4);
    CHECK_EQ_INT(g_SoundEvents->command_count, 0);
    M_Frames(1);
    CHECK_EQ_INT(g_SoundEvents->command_count, 2);
    CHECK_EQ_INT(g_SoundEvents->commands[0].kind, SOUND_MUSIC_PREPARE);
    CHECK_EQ_INT(g_SoundEvents->commands[1].kind, SOUND_MUSIC_PLAY);
    CHECK(g_Progress->settings.bgm_heard[0]);
    M_Frames(64);
    CHECK_EQ_INT(g_Menu->timer.current, 70);
    M_Frames(1);
    CHECK_EQ_INT(g_Menu->phase, 1);
    M_Frames(11);
    CHECK_EQ_INT(g_Menu->phase, 2);
    CHECK(M_Tick(BUTTONS_MASK_down));
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection, 2);
    CHECK(M_Tick(0));
    CHECK(M_Tick(BUTTONS_MASK_up | BUTTONS_MASK_down));
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection, 2);
    CHECK(M_Tick(BUTTONS_MASK_cancel));
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection, 7);
    CHECK_EQ_INT(g_Menu->phase, 2);
    CHECK(M_Tick(0));
    CHECK(M_Tick(BUTTONS_MASK_cancel));
    CHECK_EQ_INT(g_Menu->phase, 4);
    M_Teardown();
}

TEST(selection_forward_and_cancel_preserve_menu_preferences)
{
    M_Setup();
    M_Ready();
    M_Choose();
    CHECK(Scene_IsOpen(SCENE_SELECT));
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_DIFFICULTY);
    M_ActivePage();
    CHECK(M_Tick(BUTTONS_MASK_down));
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection, 2);
    CHECK(M_Tick(BUTTONS_MASK_ok));
    M_Frames(16);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_CHARACTER);
    M_ActivePage();
    CHECK_EQ_INT(g_MenuChoices->difficulty, 2);
    CHECK(M_Tick(BUTTONS_MASK_right));
    CHECK(M_Tick(BUTTONS_MASK_ok));
    M_Frames(16);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_PARTNER);
    M_ActivePage();
    CHECK(M_Tick(BUTTONS_MASK_down));
    CHECK(M_Tick(BUTTONS_MASK_cancel));
    M_Frames(8);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_CHARACTER);
    CHECK_EQ_INT(g_MenuChoices->saved_partner, 1);
    M_ActivePage();
    CHECK(M_Tick(BUTTONS_MASK_cancel));
    M_Frames(8);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_DIFFICULTY);
    CHECK_EQ_INT(g_MenuChoices->saved_character, 1);
    M_ActivePage();
    CHECK(M_Tick(BUTTONS_MASK_cancel));
    M_Frames(8);
    CHECK(!Scene_IsOpen(SCENE_SELECT));
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_MAIN);
    CHECK_EQ_INT(g_MenuChoices->preferred_difficulty, 2);
    M_Teardown();
}

TEST(demo_table_is_bounded)
{
    CHECK(Title_GetDemoPath(-1) == nullptr);
    CHECK(Title_GetDemoPath(4) == nullptr);
    CHECK(strcmp(Title_GetDemoPath(0), "demo/demo3.rpy") == 0);
    CHECK(strcmp(Title_GetDemoPath(1), "demo/demo2.rpy") == 0);
    CHECK(strcmp(Title_GetDemoPath(2), "demo/demo1.rpy") == 0);
    CHECK(strcmp(Title_GetDemoPath(3), "demo/demo0.rpy") == 0);
}

TEST(choices_survive_transient_menu_shutdown_and_reset_only_on_cold_start)
{
    M_Setup();
    M_Ready();
    MENU_CHOICES choices = *g_MenuChoices;
    choices.character = 1;
    choices.saved_partner = 2;
    Menu_SetChoices(&choices);
    Game_Shutdown();
    CHECK_EQ_INT(g_MenuChoices->character, 1);
    CHECK_EQ_INT(g_MenuChoices->saved_partner, 2);
    CHECK(Result_Ignore(Game_Init()));
    CHECK(Result_Ignore(Loading_Register()));
    M_Frames(181);
    CHECK_EQ_INT(g_Menu->timer.current, 71);
    CHECK_EQ_INT(g_MenuChoices->saved_partner, 2);
    M_Teardown();
    Title_Reset();
    CHECK_EQ_INT(g_MenuChoices->character, 0);
    CHECK_EQ_INT(g_MenuChoices->difficulty, 1);
}

static void M_OpenPage(
    const MENU_SCREEN screen, const MENU_CHOICES *const choices,
    const int32_t selection)
{
    Menu_SetChoices(choices);
    Menu_Push(MENU_CURSOR_PRIMARY);
    Menu_Select(MENU_CURSOR_PRIMARY, selection);
    Menu_SetScreen(screen);
    Scene_Notify(SCENE_EVENT_OPEN_SELECT);
    M_Frames(1);
}

TEST(extra_locks_character_and_partner_then_cancel_restores_difficulty)
{
    M_Setup();
    M_Ready();
    Progress_MarkEnding(1, 1, 1, true);
    MENU_CHOICES choices = *g_MenuChoices;
    choices.difficulty = 4;
    choices.preferred_difficulty = 4;
    choices.saved_difficulty = 3;
    choices.saved_character = 0;
    M_OpenPage(MENU_SCREEN_DIFFICULTY, &choices, 0);
    M_ActivePage();
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].count, 1);
    CHECK(M_Tick(BUTTONS_MASK_ok));
    M_Frames(16);
    M_ActivePage();
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_CHARACTER);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection, 1);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].disabled[0], 0);
    CHECK(M_Tick(BUTTONS_MASK_ok));
    M_Frames(16);
    M_ActivePage();
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_PARTNER);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection, 1);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].disabled_count, 2);
    CHECK(M_Tick(BUTTONS_MASK_down));
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection, 1);
    CHECK(M_Tick(BUTTONS_MASK_cancel));
    M_Frames(8);
    M_ActivePage();
    CHECK(M_Tick(BUTTONS_MASK_cancel));
    M_Frames(8);
    M_ActivePage();
    CHECK(M_Tick(BUTTONS_MASK_cancel));
    M_Frames(8);
    CHECK_EQ_INT(g_MenuChoices->difficulty, 3);
    CHECK_EQ_INT(g_MenuChoices->preferred_difficulty, 3);
    M_Teardown();
}

TEST(practice_locks_rows_draws_scores_and_launches_raw_shortcut)
{
    M_Setup();
    M_AllowGameplay();
    M_Ready();
    MENU_CHOICES choices = *g_MenuChoices;
    choices.practice = true;
    choices.practice_stage = 5;
    M_OpenPage(MENU_SCREEN_PARTNER, &choices, 2);
    M_ActivePage();
    CHECK(M_Tick(BUTTONS_MASK_ok));
    M_Frames(12);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_PRACTICE_STAGE);
    M_Frames(24);
    CHECK_EQ_INT(g_Menu->phase, 2);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection, 5);
    CHECK(M_Tick(BUTTONS_MASK_ok));
    CHECK_EQ_INT(g_Menu->phase, 2);
    CHECK_EQ_INT(g_MenuChoices->practice_stage, 5);
    bool locked_text = false;
    for (int32_t i = 0; i < g_AsciiText->string_count; i++) {
        const ASCII_STRING *const text = &g_AsciiText->strings[i];
        if (strcmp(text->text, "Stage 6  ---------") == 0) {
            locked_text = true;
            CHECK_EQ_INT(text->color, 0xffdfdfdfu);
            CHECK(text->shadow);
            CHECK(text->pos.x == 168.0f && text->pos.y == 306.0f);
        }
    }
    CHECK(locked_text);
    Progress_MarkStageCleared(0, 2, 1, 6);
    CHECK(M_Tick(0));
    CHECK(M_Tick(BUTTONS_MASK_ok | 0x80000000u));
    CHECK_EQ_INT(g_Menu->phase, 3);
    CHECK_EQ_INT(g_MenuChoices->practice_shortcut, 9);
    M_Frames(42);
    CHECK_EQ_INT(m_Launches, 1);
    CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
    CHECK_EQ_INT(m_Launch.kind, SCENE_EVENT_START_GAME);
    CHECK_EQ_INT(m_Launch.stage, 6);
    CHECK_EQ_INT(m_Launch.character, 0);
    CHECK_EQ_INT(m_Launch.partner, 2);
    CHECK_EQ_INT(m_Launch.difficulty, 1);
    CHECK(m_Launch.practice);
    CHECK_EQ_INT(m_Launch.practice_shortcut, 9);
    M_Teardown();
}

TEST(normal_and_extra_launch_their_first_stage)
{
    for (int32_t extra = 0; extra < 2; extra++) {
        M_Setup();
        M_AllowGameplay();
        M_Ready();
        Progress_OpenAllPractice();
        MENU_CHOICES choices = *g_MenuChoices;
        choices.character = 1;
        choices.difficulty = extra != 0 ? 4 : 2;
        M_OpenPage(MENU_SCREEN_PARTNER, &choices, 1);
        M_ActivePage();
        CHECK(M_Tick(BUTTONS_MASK_ok));
        M_Frames(42);
        CHECK_EQ_INT(m_Launches, 1);
        CHECK_EQ_INT(m_Launch.stage, extra != 0 ? 7 : 1);
        CHECK_EQ_INT(m_Launch.character, 1);
        CHECK_EQ_INT(m_Launch.partner, 1);
        CHECK_EQ_INT(m_Launch.difficulty, choices.difficulty);
        CHECK(!m_Launch.practice);
        M_Teardown();
    }
}

TEST(return_from_a_game_runs_the_loading_sprite_one_frame)
{
    M_Setup();
    M_AllowGameplay();
    M_Ready();
    MENU_CHOICES choices = *g_MenuChoices;
    M_OpenPage(MENU_SCREEN_PARTNER, &choices, 0);
    M_ActivePage();
    CHECK(M_Tick(BUTTONS_MASK_ok));
    M_Frames(42);
    CHECK_EQ_INT(m_Launches, 1);
    // Stands in for the end of the game, which shows the loading sprite.
    Ascii_StartLoadingSprite(16, (VEC3) { 480.0f, 392.0f, 0.0f });
    Scene_Notify(SCENE_EVENT_DONE);
    M_Frames(1);
    CHECK(g_AsciiText->loading_sprite != 0);
    M_Frames(1);
    CHECK_EQ_INT(g_AsciiText->loading_sprite, 0);
    M_Teardown();
}

static int32_t M_CountMusicPrepares(void)
{
    int32_t count = 0;
    for (int32_t i = 0; i < g_SoundEvents->command_count; i++) {
        count += g_SoundEvents->commands[i].kind == SOUND_MUSIC_PREPARE;
    }
    return count;
}

TEST(replay_return_updates_the_replay_list_in_the_enter_calc)
{
    M_Setup();
    M_AllowGameplay();
    M_Ready();
    MENU_CHOICES choices = *g_MenuChoices;
    M_OpenPage(MENU_SCREEN_PARTNER, &choices, 0);
    M_ActivePage();
    CHECK(M_Tick(BUTTONS_MASK_ok));
    M_Frames(42);
    CHECK_EQ_INT(m_Launches, 1);
    Title_SetReplayReturn();
    Scene_Notify(SCENE_EVENT_DONE);
    M_Frames(1);
    CHECK(!Scene_IsOpen(SCENE_REPLAYS));
    M_Frames(1);
    CHECK(Scene_IsOpen(SCENE_REPLAYS));
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_REPLAYS);
    CHECK_EQ_INT(g_Menu->phase, 1);
    CHECK_EQ_INT(g_Menu->timer.current, 1);
    // The music waits five calcs after the enter calc, so the timers ran
    // once in it.
    const int32_t prepares = M_CountMusicPrepares();
    M_Frames(4);
    CHECK_EQ_INT(M_CountMusicPrepares(), prepares);
    M_Frames(1);
    CHECK_EQ_INT(M_CountMusicPrepares(), prepares + 1);
    M_Teardown();
}

static void M_KeepDemo(void)
{
    uint8_t body[0x100] = {};
    body[0x58] = 1;
    body[0x70] = 3;
    REPLAY_FILE replay = {
        .name = "demo",
        .character = 1,
        .partner = 2,
        .difficulty = 3,
        .last_stage = 3,
        .body = body,
        .body_size = sizeof(body),
    };
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    CHECK(Result_Log(Replay_Write(&writer, &replay), LOG_LEVEL_ERROR));
    size_t size;
    uint8_t *const data = Writer_TakeBuffer(&writer, &size);
    CHECK(Result_Ignore(Writer_Close(&writer)));
    ReplayFiles_Add(Title_GetDemoPath(0), data, size);
}

TEST(idle_uses_low_word_and_demo_metadata_then_restores_only_difficulty)
{
    M_Setup();
    M_AllowGameplay();
    M_KeepDemo();
    M_Ready();
    CHECK(M_Tick(BUTTONS_MASK_down));
    M_Frames(1799);
    CHECK_EQ_INT(m_Launches, 0);
    CHECK(M_Tick(BUTTONS_MASK_confirm));
    CHECK_EQ_INT(m_Launches, 0);
    CHECK(M_Tick(0));
    CHECK_EQ_INT(m_Launches, 1);
    CHECK_EQ_INT(m_Launch.kind, SCENE_EVENT_START_DEMO);
    CHECK_EQ_INT(m_Launch.stage, 3);
    CHECK_EQ_INT(m_Launch.character, 1);
    CHECK_EQ_INT(m_Launch.partner, 2);
    CHECK_EQ_INT(m_Launch.difficulty, 3);
    CHECK(strcmp(m_Launch.replay_path, "demo/demo3.rpy") == 0);
    Scene_Notify(SCENE_EVENT_DONE);
    // The menu waits one frame after the demo before it runs.
    M_Frames(2);
    CHECK_EQ_INT(g_MenuChoices->difficulty, 1);
    CHECK_EQ_INT(g_MenuChoices->character, 1);
    CHECK_EQ_INT(g_MenuChoices->partner, 2);
    CHECK_EQ_INT(g_MenuChoices->preferred_difficulty, 1);
    M_Teardown();
}

TEST(second_cancel_quits_and_requests_music_stop)
{
    M_Setup();
    M_Ready();
    CHECK(M_Tick(BUTTONS_MASK_cancel));
    CHECK(M_Tick(0));
    CHECK(M_Tick(BUTTONS_MASK_cancel));
    M_Frames(21);
    CHECK(!M_Tick(0));
    const int32_t count = g_SoundEvents->command_count;
    CHECK(count > 0);
    CHECK_EQ_INT(g_SoundEvents->commands[count - 1].kind, SOUND_MUSIC_STOP);
    M_Teardown();
}

TEST(practice_cancel_restores_the_partner_cursor)
{
    M_Setup();
    M_Ready();
    MENU_CHOICES choices = *g_MenuChoices;
    choices.character = 1;
    choices.practice = true;
    choices.practice_stage = 2;
    M_OpenPage(MENU_SCREEN_PARTNER, &choices, 2);
    M_ActivePage();
    CHECK(M_Tick(BUTTONS_MASK_ok));
    M_Frames(36);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_PRACTICE_STAGE);
    CHECK(M_Tick(BUTTONS_MASK_down));
    CHECK(M_Tick(BUTTONS_MASK_cancel));
    M_Frames(8);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_PARTNER);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection, 2);
    CHECK_EQ_INT(g_MenuChoices->practice_stage, 3);
    M_Teardown();
}

TEST(partial_title_load_failure_frees_both_slots_and_restarts)
{
    M_Setup();
    char *const path = TestDir_Join(m_Directory, "title_v.anm");
    CHECK(Result_Ignore(File_Remove(path)));
    M_Frames(1);
    CHECK(!M_Tick(0));
    CHECK(Anm_GetFile(MENU_ANM_SLOT) == nullptr);
    CHECK(Anm_GetFile(MENU_V_ANM_SLOT) == nullptr);
    Mem_Free(path);
    M_Teardown();
    M_Setup();
    M_Ready();
    M_Teardown();
}

TEST(cold_fixture_drops_cached_unlocks_from_the_previous_game)
{
    M_Setup();
    Progress_OpenAllPractice();
    Progress_CountPlay(0, 0);
    CHECK(Progress_HasAnyClear());
    CHECK(Progress_GetRecord(0, 0)->practice[1][5].open);
    M_Teardown();
    M_Setup();
    CHECK(!Progress_HasAnyClear());
    CHECK(!Progress_GetRecord(0, 0)->practice[1][5].open);
    CHECK_EQ_INT(Progress_GetRecord(0, 0)->play_count, 0);
    M_Ready();
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].disabled_count, 1);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].disabled[0], 1);
    M_Teardown();
}

TEST(options_route_pushes_over_title_and_returns_to_its_entry)
{
    M_Setup();
    M_Ready();
    Menu_Select(MENU_CURSOR_PRIMARY, 6);
    M_Choose();
    CHECK(Scene_IsOpen(SCENE_OPTIONS));
    CHECK(Scene_IsOpen(SCENE_TITLE));
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_OPTIONS);
    M_ActivePage();
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].count, 5);
    CHECK(M_Tick(BUTTONS_MASK_cancel));
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection, 4);
    CHECK(M_Tick(0));
    CHECK(M_Tick(BUTTONS_MASK_cancel));
    M_Frames(12);
    CHECK(!Scene_IsOpen(SCENE_OPTIONS));
    CHECK(Scene_IsOpen(SCENE_TITLE));
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_MAIN);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection, 6);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].count, 8);
    M_Teardown();
}
