#include "tests/chain_probe.h"
#include "tests/gfx_recorder.h"
#include "tests/host_fake.h"
#include "tests/scene_test.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th06/anm_builder.h"
#include "tests/th06/fakes/fake.h"
#include "tests/th06/th06_data.h"
#include "th06/anm.h"
#include "th06/ascii.h"
#include "th06/buttons.h"
#include "th06/data.h"
#include "th06/game_time.h"
#include "th06/playfield.h"
#include "th06/progress.h"
#include "th06/replay.h"
#include "th06/saves.h"
#include "th06/scene.h"
#include "th06/session.h"
#include "th06/settings.h"
#include "th06/sound.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/image.h"
#include "core/io/file.h"
#include "core/io/writer.h"
#include "stg/chain.h"

#include <math.h>
#include <string.h>

static const char *const m_AnmFiles[] = {
    "data/title01.anm",  "data/title02.anm",  "data/title03.anm",
    "data/title04.anm",  "data/title01s.anm", "data/title04s.anm",
    "data/select01.anm", "data/select02.anm", "data/select03.anm",
    "data/select04.anm", "data/select05.anm", "data/slpl00a.anm",
    "data/slpl00b.anm",  "data/slpl01a.anm",  "data/slpl01b.anm",
    "data/replay00.anm", "data/result00.anm", "data/result01.anm",
    "data/result02.anm", "data/result03.anm", "data/music00.anm",
    "data/music01.anm",  "data/music02.anm",
};

static char *m_Directory;
static BUTTONS_SAMPLE m_Input;
static void M_WriteImage(const char *const name)
{
    IMAGE image = Image_Create(4, 4, &g_HeapAllocator);
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    Image_EncodePng(&image, &writer);
    size_t size;
    uint8_t *const bytes = Writer_TakeBuffer(&writer, &size);
    Result_Ignore(Writer_Close(&writer));
    Th06Data_WriteFile(m_Directory, name, bytes, size);
    Allocator_Free(&g_HeapAllocator, bytes, size);
    Image_Free(&image);
}

static void M_WriteData(const char *const case_name)
{
    m_Directory = TestDir_Prepare(case_name);
    Th06Data_WriteArchives(m_Directory, -1);
    const char *const dirs[] = { "data/title", "data/result" };
    for (size_t i = 0; i < 2; i++) {
        char *const dir = TestDir_Join(m_Directory, dirs[i]);
        CHECK(Result_Log(File_MakeDir(dir), LOG_LEVEL_ERROR));
        Mem_Free(dir);
    }
    for (size_t i = 0; i < sizeof(m_AnmFiles) / sizeof(m_AnmFiles[0]); i++) {
        ANM_BUILDER builder;
        AnmBuilder_Init(&builder, 32, 32);
        builder.blank_texture = true;
        AnmBuilder_AddSprite(&builder, 0, 0.0f, 0.0f, 16.0f, 16.0f);
        uint8_t bytes[ANM_BUILDER_MAX_SIZE];
        const size_t size = AnmBuilder_Build(&builder, bytes);
        Th06Data_WriteFile(m_Directory, m_AnmFiles[i], bytes, size);
    }
    M_WriteImage("data/title/title00.jpg");
    M_WriteImage("data/title/select00.jpg");
    M_WriteImage("data/result/result.jpg");
    M_WriteImage("data/result/music.jpg");
    Th06Data_WriteFile(m_Directory, "data/musiccmt.txt", "", 0);
}

static void M_Setup(const char *const case_name)
{
    GameTime_Resume();
    M_WriteData(case_name);
    CHECK(Result_Log(Th06Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GfxRecorder_Start();
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    GameTime_Freeze(false);
    Playfield_Reset();
    Session_Reset();
    Saves_Load();
    Settings_Reset();
    Buttons_Clear();
    Buttons_SetSharedFocus(false);
    memset(&m_Input, 0, sizeof(m_Input));
    Sound_Reset();
    fake_Gameplay = (FAKE_GAMEPLAY) {};
    CHECK(Result_Log(Scene_Register(), LOG_LEVEL_ERROR));
}

static void M_Teardown(void)
{
    Chain_Shutdown();
    Ascii_Reset();
    Saves_Free();
    Anm_Shutdown();
    GfxRecorder_Stop();
    Th06Data_Unmount();
    Sound_Reset();
    Mem_Free(m_Directory);
}

static CHAIN_RUN M_Tick(void)
{
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    Ascii_Reset();
    Buttons_Latch(&m_Input);
    const CHAIN_RUN run = Chain_RunCalc();
    GameTime_Resume();
    Sound_Reset();
    return run;
}

static void M_Run(const int32_t ticks)
{
    for (int32_t i = 0; i < ticks; i++) {
        M_Tick();
    }
}

static void M_Press(const BUTTONS_SAMPLE input)
{
    m_Input = input;
    M_Tick();
    memset(&m_Input, 0, sizeof(m_Input));
    M_Tick();
}

static const BUTTONS_SAMPLE m_Shoot = { .shoot = true };
static const BUTTONS_SAMPLE m_Down = { .down = true };
static const BUTTONS_SAMPLE m_Up = { .up = true };
static const BUTTONS_SAMPLE m_Right = { .right = true };

// Switches to scene in a tick that also runs its first calc.
static void M_Begin(const SCENE scene)
{
    SceneTest_SwitchTo(&g_SceneFlow, scene);
    M_Tick();
    CHECK_EQ_INT(SceneTest_Bottom(), scene);
}

// Begins the replay menu, which only a game goes to.
static void M_BeginReplays(void)
{
    M_Begin(SCENE_GAMEPLAY);
    Scene_Notify(SCENE_EVENT_REPLAY_END);
    M_Tick();
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_TITLE);
}

// Opens the title menu from the title: the second calc takes the key.
static void M_OpenTitleMenu(void)
{
    M_Begin(SCENE_TITLE);
    M_Press(m_Shoot);
    M_Run(20);
}

// Goes from the title menu entry at the cursor through the difficulty,
// character and shot selects, confirming each.
static void M_ConfirmSelects(void)
{
    M_Press(m_Shoot);
    M_Run(60);
    M_Press(m_Shoot);
    M_Run(30);
    M_Press(m_Shoot);
    M_Run(30);
    M_Press(m_Shoot);
}

static bool M_TitleRemoved(void)
{
    for (const CHAIN_ELEM *elem = ChainProbe_GetCalc()->next; elem != nullptr;
         elem = elem->next) {
        if (elem->priority == 2) {
            return false;
        }
    }
    return true;
}

TEST(start_sets_up_a_game_from_the_settings)
{
    M_Setup("start");
    SETTINGS settings = *g_Settings;
    settings.lives = 4;
    settings.bombs = 0;
    Settings_Set(&settings);
    M_OpenTitleMenu();
    M_ConfirmSelects();
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_GAMEPLAY);
    CHECK(M_TitleRemoved());
    CHECK_EQ_INT(g_Session->run.difficulty, 1);
    CHECK_EQ_INT(g_Session->run.character, 0);
    CHECK_EQ_INT(g_Session->run.shot_type, 0);
    CHECK_EQ_INT(g_Session->run.stage, 0);
    CHECK_EQ_INT(g_Session->player.lives, 4);
    CHECK_EQ_INT(g_Session->player.bombs, 0);
    CHECK(!g_Session->run.in_replay);
    CHECK(!g_Session->run.in_practice);
    CHECK_EQ_INT(g_Settings->difficulty, 1);
    M_Teardown();
}

TEST(the_selects_choose_difficulty_character_and_shot)
{
    M_Setup("choose");
    M_OpenTitleMenu();
    M_Press(m_Shoot);
    M_Run(60);
    M_Press(m_Down);
    M_Press(m_Down);
    M_Press(m_Shoot);
    M_Run(30);
    M_Press((BUTTONS_SAMPLE) { .left = true });
    M_Press(m_Shoot);
    M_Run(30);
    M_Press(m_Down);
    M_Press(m_Shoot);
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_GAMEPLAY);
    CHECK_EQ_INT(g_Session->run.difficulty, 3);
    CHECK_EQ_INT(g_Session->run.character, 1);
    CHECK_EQ_INT(g_Session->run.shot_type, 1);
    CHECK_EQ_INT(g_Settings->difficulty, 3);
    M_Teardown();
}

TEST(the_cursor_skips_a_locked_extra_start)
{
    M_Setup("extra_locked");
    M_OpenTitleMenu();
    M_Press(m_Down);
    M_Press(m_Shoot);
    CHECK(g_Session->run.in_practice);
    M_Teardown();
}

TEST(extra_start_needs_a_clear_and_starts_with_two_lives)
{
    M_Setup("extra");
    SETTINGS settings = *g_Settings;
    settings.lives = 4;
    settings.bombs = 0;
    Settings_Set(&settings);
    M_OpenTitleMenu();
    Progress_MarkCleared(1, 2, false);
    M_Press(m_Down);
    M_Press(m_Shoot);
    M_Run(60);
    M_Press(m_Shoot);
    M_Run(30);
    M_Press(m_Shoot);
    M_Run(30);
    M_Press(m_Shoot);
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_GAMEPLAY);
    CHECK_EQ_INT(g_Session->run.difficulty, 4);
    CHECK_EQ_INT(g_Session->run.character, 0);
    CHECK_EQ_INT(g_Session->run.shot_type, 1);
    CHECK_EQ_INT(g_Session->run.stage, 6);
    CHECK_EQ_INT(g_Session->player.lives, 2);
    CHECK_EQ_INT(g_Session->player.bombs, 3);
    CHECK_EQ_INT(g_Settings->difficulty, 4);
    M_Teardown();
}

TEST(practice_starts_at_a_cleared_stage)
{
    M_Setup("practice");
    SETTINGS settings = *g_Settings;
    settings.lives = 0;
    Settings_Set(&settings);
    M_OpenTitleMenu();
    Progress_MarkCleared(0, 0, true);
    M_Press(m_Down);
    M_Press(m_Shoot);
    M_Run(60);
    M_Press(m_Up);
    M_Press(m_Shoot);
    M_Run(30);
    M_Press(m_Shoot);
    M_Run(30);
    M_Press(m_Shoot);
    M_Run(30);
    M_Press(m_Up);
    M_Press(m_Shoot);
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_GAMEPLAY);
    CHECK(g_Session->run.in_practice);
    CHECK_EQ_INT(g_Session->run.difficulty, 0);
    CHECK_EQ_INT(g_Session->run.stage, 4);
    CHECK_EQ_INT(g_Session->run.last_practice_stage, 4);
    CHECK_EQ_INT(g_Session->player.lives, 2);
    CHECK_EQ_INT(g_Session->player.bombs, 3);
    M_Teardown();
}

static uint8_t *M_ReplayBytes(
    const int32_t first, const bool indeterminate, size_t *const size)
{
    REPLAY_FRAME frames[] = { { 0, 0 }, { 5, 0x81 }, { 9999999, 0 } };
    REPLAY_STAGE second = {
        .lives = 4,
        .bombs = 1,
        .frames = frames,
        .frame_count = 3,
    };
    REPLAY_STAGE third = {
        .lives = 1,
        .bombs = 2,
        .frames = frames,
        .frame_count = 3,
    };
    REPLAY_FILE file = {
        .shot = 3,
        .difficulty = 2,
        .stages = { [3] = &third },
    };
    file.stages[first] = &second;
    const REPLAY_SAVE_INFO info = {
        .name = "REPLAY",
        .date = "01/02/03",
        .achieved_frames = indeterminate ? 0.0f : 1.0f,
        .expected_frames = indeterminate ? 0.0f : 1.0f,
    };
    CHECK(Result_Log(Replay_Prepare(&info, &file), LOG_LEVEL_ERROR));
    if (indeterminate) {
        CHECK(isnan(file.slowdown));
        file.slowdown = copysignf(file.slowdown, -1.0f);
    }
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    const uint8_t random[4] = { 70, 1, 2, 3 };
    memcpy(file.random, random, sizeof(file.random));
    CHECK(Result_Log(Replay_Write(&writer, &file), LOG_LEVEL_ERROR));
    uint8_t *const data = Writer_TakeBuffer(&writer, size);
    Result_Ignore(Writer_Close(&writer));
    return data;
}

static void M_PutReplay(const int32_t slot, const int32_t first)
{
    size_t size;
    uint8_t *const data = M_ReplayBytes(first, false, &size);
    char *const path = Saves_GetSlotPath(slot);
    Saves_PutReplayFile(path, data, size);
    Mem_Free(path);
}

static void M_WriteReplay(const char *const name, const int32_t first)
{
    size_t size;
    uint8_t *const data = M_ReplayBytes(first, false, &size);
    Th06Data_WriteFile(m_Directory, name, data, size);
    Allocator_Free(&g_HeapAllocator, data, size);
}

TEST(replay_stage_slowdown_keeps_the_original_indeterminate_text)
{
    for (int32_t indeterminate = 0; indeterminate <= 1; indeterminate++) {
        M_Setup(indeterminate ? "slowdown_nan" : "slowdown_finite");
        size_t size;
        uint8_t *const data = M_ReplayBytes(1, indeterminate != 0, &size);
        char *const path = Saves_GetSlotPath(0);
        Saves_PutReplayFile(path, data, size);
        Mem_Free(path);
        M_BeginReplays();
        M_Press(m_Shoot);
        M_Run(40);
        Ascii_Reset();
        Gfx_BeginTick((GFX_COLOR) {});
        Chain_RunDraw();
        Gfx_EndTick();
        int32_t found = 0;
        for (int32_t i = 0; i < g_AsciiText->string_count; i++) {
            const ASCII_STRING *const string = &g_AsciiText->strings[i];
            if (strchr(string->text, '%') != nullptr) {
                CHECK_EQ_STR(
                    string->text,
                    indeterminate ? "       -nan(ind)%" : "       0.000%");
                found++;
            }
        }
        CHECK_EQ_INT(found, 1);
        M_Teardown();
    }
}

TEST(a_replay_starts_with_the_lives_of_its_first_stage)
{
    M_Setup("replay");
    M_PutReplay(6, 2);
    M_BeginReplays();
    M_Press(m_Shoot);
    M_Run(40);
    M_Press(m_Down);
    M_Press(m_Shoot);
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_GAMEPLAY);
    CHECK(M_TitleRemoved());
    CHECK(g_Session->run.in_replay);
    CHECK_EQ_STR(fake_Gameplay.start.replay_path, "replay/th6_07.rpy");
    CHECK_EQ_INT(g_Session->run.difficulty, 2);
    CHECK_EQ_INT(g_Session->run.character, 1);
    CHECK_EQ_INT(g_Session->run.shot_type, 1);
    CHECK_EQ_INT(g_Session->run.stage, 2);
    CHECK_EQ_INT(g_Session->player.lives, 4);
    CHECK_EQ_INT(g_Session->player.bombs, 1);
    M_Teardown();
}

TEST(the_replay_stage_cursor_skips_absent_stages)
{
    M_Setup("replay_skip");
    M_PutReplay(0, 1);
    M_BeginReplays();
    M_Press(m_Shoot);
    M_Run(40);
    M_Press(m_Down);
    M_Press(m_Down);
    M_Press(m_Shoot);
    CHECK_EQ_INT(g_Session->run.stage, 0);
    M_Teardown();
}

TEST(the_demo_starts_after_720_idle_calcs)
{
    M_Setup("demo");
    M_Begin(SCENE_TITLE);
    M_Run(719);
    CHECK(SceneTest_Bottom() != SCENE_GAMEPLAY);
    M_Tick();
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_GAMEPLAY);
    CHECK(g_Session->run.in_demo);
    CHECK(g_Session->run.in_replay);
    CHECK_EQ_STR(fake_Gameplay.start.replay_path, "data/demo/demo00.rpy");
    CHECK_EQ_INT(g_Session->run.stage, 3);
    CHECK_EQ_INT(g_Session->run.difficulty, 3);
    M_Teardown();
}

TEST(input_restarts_the_demo_count)
{
    M_Setup("demo_input");
    M_Begin(SCENE_TITLE);
    M_Run(699);
    memset(&m_Input, 0, sizeof(m_Input));
    m_Input.skip = true;
    M_Tick();
    memset(&m_Input, 0, sizeof(m_Input));
    M_Run(701);
    CHECK(SceneTest_Bottom() != SCENE_GAMEPLAY);
    M_Teardown();
}

TEST(the_options_change_and_restore_the_settings)
{
    M_Setup("options");
    M_OpenTitleMenu();
    for (int32_t i = 0; i < 5; i++) {
        M_Press(m_Down);
    }
    M_Press(m_Shoot);
    M_Run(32);
    M_Press(m_Right);
    CHECK_EQ_INT(g_Settings->lives, 3);
    M_Press((BUTTONS_SAMPLE) { .left = true });
    M_Press((BUTTONS_SAMPLE) { .left = true });
    M_Press((BUTTONS_SAMPLE) { .left = true });
    M_Press((BUTTONS_SAMPLE) { .left = true });
    CHECK_EQ_INT(g_Settings->lives, 4);
    M_Press(m_Down);
    M_Press(m_Right);
    CHECK_EQ_INT(g_Settings->bombs, 0);
    M_Press(m_Down);
    M_Press(m_Down);
    M_Press(m_Right);
    CHECK_EQ_INT(g_Settings->music, SETTINGS_MUSIC_MIDI);
    M_Press(m_Down);
    M_Press(m_Right);
    CHECK(!g_Settings->sound);
    M_Press(m_Down);
    M_Press(m_Down);
    M_Press(m_Shoot);
    CHECK_EQ_INT(g_Settings->lives, 2);
    CHECK_EQ_INT(g_Settings->bombs, 3);
    CHECK_EQ_INT(g_Settings->music, SETTINGS_MUSIC_WAVE);
    CHECK(g_Settings->sound);
    M_Teardown();
}

TEST(options_opened_with_cancel_start_at_the_cancel_row)
{
    M_Setup("options_cancel");
    M_OpenTitleMenu();
    for (int32_t i = 0; i < 5; i++) {
        M_Press(m_Down);
    }
    M_Press((BUTTONS_SAMPLE) { .shoot = true, .bomb = true });
    M_Run(32);
    M_Press(m_Right);
    CHECK_EQ_INT(g_Settings->lives, 2);
    M_Teardown();
}

TEST(the_scores_entry_leaves_after_60_frames)
{
    M_Setup("scores");
    M_OpenTitleMenu();
    for (int32_t i = 0; i < 3; i++) {
        M_Press(m_Down);
    }
    M_Press(m_Shoot);
    M_Run(58);
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_TITLE);
    M_Run(2);
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_SCORE_BROWSE);
    CHECK(M_TitleRemoved());
    M_Teardown();
}

TEST(quit_leaves_after_60_frames)
{
    M_Setup("quit");
    M_OpenTitleMenu();
    M_Press((BUTTONS_SAMPLE) { .quit = true });
    M_Run(59);
    CHECK_EQ_INT(M_Tick(), CHAIN_RUN_QUIT);
    M_Teardown();
}

TEST(the_cursor_starts_on_the_entry_of_the_previous_scene)
{
    M_Setup("cursor");
    M_Begin(SCENE_MUSIC_ROOM);
    M_OpenTitleMenu();
    M_Press(m_Shoot);
    M_Run(61);
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_MUSIC_ROOM);
    M_Teardown();
}

TEST(a_practice_game_returns_to_the_practice_entry)
{
    M_Setup("cursor_practice");
    M_Begin(SCENE_GAMEPLAY);
    Session_SetPractice(true);
    M_OpenTitleMenu();
    CHECK(!g_Session->run.in_practice);
    M_Press(m_Shoot);
    CHECK(g_Session->run.in_practice);
    M_Teardown();
}

TEST(leaving_removes_the_title)
{
    M_Setup("remove");
    M_Begin(SCENE_TITLE);
    CHECK(!M_TitleRemoved());
    M_Begin(SCENE_SCORE_BROWSE);
    CHECK(M_TitleRemoved());
    M_Teardown();
}

static const char *const m_PadNames[9] = {
    "south",     "east",      "west",       "start", "dpad_up",
    "dpad_down", "dpad_left", "dpad_right", "north",
};

static void M_SetUpApp(void)
{
    FakeHost_Reset();
    static const BUTTONS_SAMPLE no_input;
    for (int32_t device = 0; device < INPUT_DEVICE_COUNT; device++) {
        FakeHost_SetDeviceInput(
            (INPUT_DEVICE)device, &no_input, sizeof(no_input));
    }
    for (size_t action = 0; action < 9; action++) {
        INPUT_BINDING *const bindings = g_FakeHost.bindings[0][action];
        CHECK(Input_BindingFromName("z", &bindings[0]));
        CHECK(Input_BindingFromName(m_PadNames[action], &bindings[1]));
        g_FakeHost.binding_counts[0][action] = 2;
    }
    g_FakeHost.fullscreen = true;
}

static void M_CheckRequest(
    const int32_t index, const char kind, const size_t action,
    const char *const name)
{
    CHECK(index < g_FakeHost.request_count);
    const FAKE_HOST_REQUEST *const request = &g_FakeHost.requests[index];
    char request_name[INPUT_BINDING_NAME_SIZE] = "";
    if (request->kind == 'b' || request->kind == 'u') {
        Input_BindingName(request->binding, request_name);
    }
    CHECK_EQ_INT(request->kind, kind);
    CHECK_EQ_INT(request->action, action);
    CHECK_EQ_STR(request_name, name);
}

static void M_OpenOptions(void)
{
    M_OpenTitleMenu();
    for (int32_t i = 0; i < 5; i++) {
        M_Press(m_Down);
    }
    M_Press(m_Shoot);
    M_Run(32);
}

static void M_OpenKeyConfig(void)
{
    M_OpenOptions();
    for (int32_t i = 0; i < 7; i++) {
        M_Press(m_Down);
    }
    M_Press(m_Shoot);
    M_Run(32);
}

static void M_PressPad(const char *const name)
{
    CHECK(Input_BindingFromName(name, &g_FakeHost.pad_press));
    g_FakeHost.pad_pending = true;
    M_Tick();
}

static void M_LeaveKeyConfig(void)
{
    for (int32_t i = 0; i < 10; i++) {
        M_Press(m_Down);
    }
    M_Press(m_Shoot);
}

TEST(a_pad_press_takes_the_row_and_swaps_the_other_row)
{
    M_Setup("pad_swap");
    M_SetUpApp();
    M_OpenKeyConfig();
    M_PressPad("east");
    CHECK_EQ_INT(g_FakeHost.request_count, 0);
    Buttons_SetSharedFocus(true);
    M_LeaveKeyConfig();
    CHECK(!g_Buttons->shared_focus);
    CHECK_EQ_INT(g_FakeHost.request_count, 4);
    M_CheckRequest(0, 'u', 0, "south");
    M_CheckRequest(1, 'b', 0, "east");
    M_CheckRequest(2, 'u', 1, "east");
    M_CheckRequest(3, 'b', 1, "south");
    FakeHost_Reset();
    M_Teardown();
}

TEST(shoot_and_focus_may_share_a_pad_button)
{
    M_Setup("pad_share");
    M_SetUpApp();
    M_OpenKeyConfig();
    M_PressPad("west");
    M_LeaveKeyConfig();
    CHECK(g_Buttons->shared_focus);
    CHECK_EQ_INT(g_FakeHost.request_count, 2);
    M_CheckRequest(0, 'u', 0, "south");
    M_CheckRequest(1, 'b', 0, "west");
    Buttons_SetSharedFocus(false);
    FakeHost_Reset();
    M_Teardown();
}

TEST(a_joystick_button_counts_and_a_stick_does_not)
{
    M_Setup("pad_joystick");
    M_SetUpApp();
    M_OpenKeyConfig();
    M_PressPad("left_stick_up");
    M_Press(m_Down);
    M_PressPad("joy_button_12");
    for (int32_t i = 0; i < 9; i++) {
        M_Press(m_Down);
    }
    M_Press(m_Shoot);
    CHECK_EQ_INT(g_FakeHost.request_count, 2);
    M_CheckRequest(0, 'u', 1, "east");
    M_CheckRequest(1, 'b', 1, "joy_button_12");
    FakeHost_Reset();
    M_Teardown();
}

TEST(the_dpad_moves_the_key_config_cursor_and_binds_nothing)
{
    M_Setup("pad_dpad");
    M_SetUpApp();
    M_OpenKeyConfig();
    CHECK(Input_BindingFromName("dpad_down", &g_FakeHost.pad_press));
    g_FakeHost.pad_pending = true;
    M_Press(m_Down);
    M_PressPad("north");
    for (int32_t i = 0; i < 9; i++) {
        M_Press(m_Down);
    }
    M_Press(m_Shoot);
    CHECK_EQ_INT(g_FakeHost.request_count, 4);
    M_CheckRequest(0, 'u', 1, "east");
    M_CheckRequest(1, 'b', 1, "north");
    M_CheckRequest(2, 'u', 8, "north");
    M_CheckRequest(3, 'b', 8, "east");
    FakeHost_Reset();
    M_Teardown();
}

TEST(the_pad_defaults_set_the_original_table_after_a_pad_reset)
{
    M_Setup("pad_defaults");
    M_SetUpApp();
    M_OpenKeyConfig();
    for (int32_t i = 0; i < 9; i++) {
        M_Press(m_Down);
    }
    M_Press(m_Shoot);
    M_Press(m_Down);
    M_Press(m_Shoot);
    CHECK_EQ_INT(g_FakeHost.request_count, 5);
    M_CheckRequest(0, 'r', 0, "");
    M_CheckRequest(1, 'u', 2, "west");
    M_CheckRequest(2, 'b', 2, "south");
    M_CheckRequest(3, 'u', 3, "start");
    M_CheckRequest(4, 'u', 8, "north");
    FakeHost_Reset();
    M_Teardown();
}

TEST(the_window_row_changes_the_mode_when_the_options_close)
{
    M_Setup("window");
    M_SetUpApp();
    M_OpenOptions();
    for (int32_t i = 0; i < 5; i++) {
        M_Press(m_Down);
    }
    M_Press(m_Right);
    CHECK_EQ_INT(g_FakeHost.request_count, 0);
    M_Press(m_Down);
    M_Press(m_Down);
    M_Press(m_Down);
    M_Press(m_Shoot);
    CHECK_EQ_INT(g_FakeHost.request_count, 1);
    M_CheckRequest(0, 'f', 0, "");
    CHECK(!M_TitleRemoved());
    CHECK_EQ_INT(M_Tick(), CHAIN_RUN_CONTINUE);
    CHECK_EQ_INT(SceneTest_Top(), SCENE_TITLE);
    FakeHost_Reset();
    M_Teardown();
}

TEST(an_unchanged_window_row_asks_for_nothing)
{
    M_Setup("window_same");
    M_SetUpApp();
    M_OpenOptions();
    for (int32_t i = 0; i < 5; i++) {
        M_Press(m_Down);
    }
    M_Press(m_Right);
    M_Press(m_Right);
    M_Press(m_Down);
    M_Press(m_Down);
    M_Press(m_Down);
    M_Press(m_Shoot);
    CHECK_EQ_INT(g_FakeHost.request_count, 0);
    CHECK(!M_TitleRemoved());
    FakeHost_Reset();
    M_Teardown();
}

TEST(restoring_defaults_keeps_the_live_window_color_and_game_state)
{
    for (int32_t fullscreen = 0; fullscreen <= 1; fullscreen++) {
        M_Setup(fullscreen ? "defaults_fullscreen" : "defaults_windowed");
        M_SetUpApp();
        g_FakeHost.fullscreen = fullscreen != 0;
        SETTINGS settings = *g_Settings;
        settings.lives = 4;
        settings.bombs = 1;
        settings.music = SETTINGS_MUSIC_OFF;
        settings.sound = false;
        settings.color = SETTINGS_COLOR_16;
        Settings_Set(&settings);
        M_OpenOptions();
        Session_AddScore(12345);
        Progress_MarkCleared(1, 2, false);
        const SESSION session = *g_Session;
        const PROGRESS progress = *g_Progress;
        for (int32_t i = 0; i < 6; i++) {
            M_Press(m_Down);
        }
        M_Press(m_Shoot);
        CHECK_EQ_INT(g_Settings->lives, 2);
        CHECK_EQ_INT(g_Settings->bombs, 3);
        CHECK_EQ_INT(g_Settings->music, SETTINGS_MUSIC_WAVE);
        CHECK(g_Settings->sound);
        CHECK_EQ_INT(g_Settings->color, SETTINGS_COLOR_16);
        CHECK_EQ_INT(g_FakeHost.request_count, 0);
        CHECK(!M_TitleRemoved());
        M_Press(m_Down);
        M_Press(m_Down);
        m_Input = m_Shoot;
        CHECK_EQ_INT(M_Tick(), CHAIN_RUN_CONTINUE);
        memset(&m_Input, 0, sizeof(m_Input));
        for (int32_t i = 0; i < 40; i++) {
            CHECK_EQ_INT(M_Tick(), CHAIN_RUN_CONTINUE);
        }
        CHECK_EQ_INT(g_FakeHost.request_count, 0);
        CHECK(!M_TitleRemoved());
        CHECK_EQ_INT(SceneTest_Top(), SCENE_TITLE);
        CHECK(memcmp(g_Session, &session, sizeof(session)) == 0);
        CHECK(memcmp(g_Progress, &progress, sizeof(progress)) == 0);
        FakeHost_Reset();
        M_Teardown();
    }
}

TEST(changing_color_depth_keeps_the_title_and_game_state_alive)
{
    M_Setup("color_live");
    M_SetUpApp();
    M_OpenOptions();
    Session_AddScore(12345);
    Progress_MarkCleared(1, 2, false);
    const SESSION session = *g_Session;
    const PROGRESS progress = *g_Progress;
    M_Press(m_Down);
    M_Press(m_Down);
    M_Press(m_Right);
    CHECK_EQ_INT(g_Settings->color, SETTINGS_COLOR_16);
    for (int32_t i = 0; i < 6; i++) {
        M_Press(m_Down);
    }
    m_Input = m_Shoot;
    CHECK_EQ_INT(M_Tick(), CHAIN_RUN_CONTINUE);
    memset(&m_Input, 0, sizeof(m_Input));
    for (int32_t i = 0; i < 40; i++) {
        CHECK_EQ_INT(M_Tick(), CHAIN_RUN_CONTINUE);
    }
    CHECK(!M_TitleRemoved());
    CHECK_EQ_INT(SceneTest_Top(), SCENE_TITLE);
    CHECK_EQ_INT(g_FakeHost.request_count, 0);
    CHECK_EQ_INT(g_Settings->color, SETTINGS_COLOR_16);
    CHECK(memcmp(g_Session, &session, sizeof(session)) == 0);
    CHECK(memcmp(g_Progress, &progress, sizeof(progress)) == 0);
    FakeHost_Reset();
    M_Teardown();
}

TEST(the_replay_menu_after_a_replay_takes_the_scanned_list)
{
    M_Setup("scan");
    char *const replays = TestDir_Join(m_Directory, "replay");
    CHECK(Result_Log(File_MakeDir(replays), LOG_LEVEL_ERROR));
    Mem_Free(replays);
    M_WriteReplay("replay/th6_01.rpy", 2);
    Saves_Load();
    M_WriteReplay("replay/th6_02.rpy", 1);
    M_BeginReplays();
    Saves_ScanReplays();
    M_Tick();
    M_Run(40);
    M_Press(m_Down);
    M_Press(m_Shoot);
    M_Run(40);
    M_Press(m_Shoot);
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_GAMEPLAY);
    const size_t length = strlen(fake_Gameplay.start.replay_path);
    CHECK(
        strcmp(
            fake_Gameplay.start.replay_path + length - 17, "replay/th6_02.rpy")
        == 0);
    CHECK_EQ_INT(g_Session->run.stage, 0);
    M_Teardown();
}

TEST(the_title_menu_asks_for_a_scan_when_the_replay_menu_opens)
{
    M_Setup("scan_title");
    char *const replays = TestDir_Join(m_Directory, "replay");
    CHECK(Result_Log(File_MakeDir(replays), LOG_LEVEL_ERROR));
    Mem_Free(replays);
    Saves_Load();
    M_WriteReplay("replay/th6_ud0001.rpy", 1);
    M_OpenTitleMenu();
    M_Press(m_Down);
    M_Press(m_Down);
    const int32_t scan = Saves_GetReplayScan();
    m_Input = m_Shoot;
    M_Tick();
    memset(&m_Input, 0, sizeof(m_Input));
    Saves_ScanReplays();
    CHECK(Saves_GetReplayScan() != scan);
    M_Run(62);
    M_Press(m_Shoot);
    M_Run(40);
    M_Press(m_Shoot);
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_GAMEPLAY);
    const size_t length = strlen(fake_Gameplay.start.replay_path);
    CHECK(
        strcmp(
            fake_Gameplay.start.replay_path + length - 21,
            "replay/th6_ud0001.rpy")
        == 0);
    M_Teardown();
}

TEST(the_title_logo_keeps_its_texture_colors)
{
    M_Setup("title_logo_colors");
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder, 32, 32);
    builder.blank_texture = true;
    AnmBuilder_AddSprite(&builder, 0, 0.0f, 0.0f, 16.0f, 16.0f);
    const int32_t script = AnmBuilder_BeginScript(&builder, 0);
    const uint32_t interrupt = 1;
    const uint32_t sprite = 0;
    AnmBuilder_Instr(&builder, script, 0, 1, &sprite, 1);
    AnmBuilder_Instr(&builder, script, 0, 21, nullptr, 0);
    AnmBuilder_Instr(&builder, script, 0, 22, &interrupt, 1);
    AnmBuilder_Instr(&builder, script, 0, 1, &sprite, 1);
    AnmBuilder_Instr(&builder, script, 0, 15, nullptr, 0);
    uint8_t bytes[ANM_BUILDER_MAX_SIZE];
    const size_t size = AnmBuilder_Build(&builder, bytes);
    Th06Data_WriteFile(m_Directory, "data/title01.anm", bytes, size);
    M_Begin(SCENE_TITLE);
    M_Run(2);
    int32_t logos = 0;
    for (int32_t i = 0; i < GfxRecorder_QuadCount(); i++) {
        const uint64_t id = GfxRecorder_QuadId(i);
        if (id == 0 || (uint32_t)id != 0) {
            continue;
        }
        const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(i);
        CHECK(quad->state.color_op == GFX_COLOR_MODULATE);
        for (int32_t v = 0; v < 4; v++) {
            CHECK_EQ_INT(quad->vertices[v].color.red, 255);
            CHECK_EQ_INT(quad->vertices[v].color.green, 255);
            CHECK_EQ_INT(quad->vertices[v].color.blue, 255);
        }
        logos++;
    }
    CHECK_EQ_INT(logos, 1);
    M_Teardown();
}

// Gives script i sprite i, and its selected sprite i + 0x7a the right half
// of the texture.
static void M_WriteOptionAnm(void)
{
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder, 32, 32);
    builder.blank_texture = true;
    for (int32_t i = 0; i < 32; i++) {
        AnmBuilder_AddSprite(&builder, i, 0.0f, 0.0f, 16.0f, 16.0f);
        AnmBuilder_AddSprite(&builder, i + 0x7a, 16.0f, 0.0f, 16.0f, 16.0f);
        const int32_t script = AnmBuilder_BeginScript(&builder, i);
        const uint32_t sprite = (uint32_t)i;
        AnmBuilder_Instr(&builder, script, 0, 1, &sprite, 1);
        AnmBuilder_Instr(&builder, script, 0, 21, nullptr, 0);
        for (uint32_t label = 1; label <= 3; label++) {
            AnmBuilder_Instr(&builder, script, 0, 22, &label, 1);
            AnmBuilder_Instr(&builder, script, 0, 1, &sprite, 1);
            AnmBuilder_Instr(&builder, script, 0, 21, nullptr, 0);
        }
        AnmBuilder_Instr(&builder, script, 1000, 0, nullptr, 0);
    }
    uint8_t bytes[ANM_BUILDER_MAX_SIZE];
    const size_t size = AnmBuilder_Build(&builder, bytes);
    Th06Data_WriteFile(m_Directory, "data/title01.anm", bytes, size);
}

// Reports whether the last tick drew VM vm with its selected sprite. The
// options set the sprites before reading input, so a change shows a tick
// later.
static bool M_DrawnSelected(const uint32_t vm)
{
    for (int32_t i = 0; i < GfxRecorder_QuadCount(); i++) {
        const uint64_t id = GfxRecorder_QuadId(i);
        if (id != 0 && (uint32_t)id == vm) {
            return GfxRecorder_Quad(i)->vertices[0].uv.x == 0.5f;
        }
    }
    return false;
}

TEST(options_use_the_precolored_selected_sprites)
{
    M_Setup("option_colors");
    M_WriteOptionAnm();
    M_OpenOptions();
    int32_t selected = 0;
    for (int32_t i = 0; i < GfxRecorder_QuadCount(); i++) {
        const uint64_t id = GfxRecorder_QuadId(i);
        if (id == 0 || ((uint32_t)id != 8 && (uint32_t)id != 16)) {
            continue;
        }
        const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(i);
        CHECK(quad->vertices[0].uv.x == 0.5f);
        CHECK_EQ_INT(quad->vertices[0].color.red, 255);
        CHECK_EQ_INT(quad->vertices[0].color.green, 255);
        CHECK_EQ_INT(quad->vertices[0].color.blue, 255);
        selected++;
    }
    CHECK_EQ_INT(selected, 2);
    M_Teardown();
}

TEST(the_selected_difficulty_keeps_its_texture_colors)
{
    M_Setup("difficulty_colors");
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder, 32, 32);
    builder.blank_texture = true;
    AnmBuilder_AddSprite(&builder, 0, 0.0f, 0.0f, 16.0f, 16.0f);
    const int32_t script = AnmBuilder_BeginScript(&builder, 2);
    const uint32_t sprite = 0;
    const uint32_t interrupt = 6;
    AnmBuilder_Instr(&builder, script, 0, 1, &sprite, 1);
    AnmBuilder_Instr(&builder, script, 0, 21, nullptr, 0);
    AnmBuilder_Instr(&builder, script, 0, 22, &interrupt, 1);
    AnmBuilder_Instr(&builder, script, 0, 1, &sprite, 1);
    AnmBuilder_Instr(&builder, script, 0, 15, nullptr, 0);
    uint8_t bytes[ANM_BUILDER_MAX_SIZE];
    const size_t size = AnmBuilder_Build(&builder, bytes);
    Th06Data_WriteFile(m_Directory, "data/select01.anm", bytes, size);
    M_OpenTitleMenu();
    M_Press(m_Shoot);
    M_Run(62);
    int32_t found = 0;
    for (int32_t i = 0; i < GfxRecorder_QuadCount(); i++) {
        const uint64_t id = GfxRecorder_QuadId(i);
        if (id == 0 || (uint32_t)id != 0x52) {
            continue;
        }
        const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(i);
        CHECK_EQ_INT(quad->vertices[0].color.red, 255);
        CHECK_EQ_INT(quad->vertices[0].color.green, 255);
        CHECK_EQ_INT(quad->vertices[0].color.blue, 255);
        found++;
    }
    CHECK_EQ_INT(found, 1);
    M_Teardown();
}

TEST(replay_selections_use_the_second_glyph_set)
{
    M_Setup("replay_selection_font");
    char *const replays = TestDir_Join(m_Directory, "replay");
    CHECK(Result_Log(File_MakeDir(replays), LOG_LEVEL_ERROR));
    Mem_Free(replays);
    M_WriteReplay("replay/th6_01.rpy", 2);
    Saves_Load();
    M_BeginReplays();
    Saves_ScanReplays();
    M_Run(40);
    M_Press(m_Shoot);
    M_Run(40);
    Ascii_Reset();
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    int32_t selected = 0;
    int32_t others = 0;
    for (int32_t i = 0; i < g_AsciiText->string_count; i++) {
        const ASCII_STRING *const string = &g_AsciiText->strings[i];
        if (string->highlight) {
            CHECK_EQ_INT(string->color, COLOR_WHITE);
            selected++;
        } else if (string->color == COLOR_ARGB(0xff, 0x80, 0x80, 0x80)) {
            others++;
        }
    }
    CHECK_EQ_INT(selected, 2);
    CHECK(others > 0);
    CHECK(!g_AsciiText->highlight);
    M_Teardown();
}

TEST(the_graphic_row_cycles_and_keeps_its_highlight)
{
    M_Setup("graphic_row");
    M_WriteOptionAnm();
    M_OpenOptions();
    CHECK(M_DrawnSelected(23));
    CHECK(!M_DrawnSelected(24));
    M_Press(m_Down);
    M_Press(m_Down);
    M_Press(m_Right);
    M_Run(1);
    CHECK(!M_DrawnSelected(23));
    CHECK(M_DrawnSelected(24));
    CHECK_EQ_INT(g_Settings->color, SETTINGS_COLOR_16);
    M_Press(m_Right);
    M_Run(1);
    CHECK(M_DrawnSelected(23));
    CHECK_EQ_INT(g_Settings->color, SETTINGS_COLOR_32);
    M_Press((BUTTONS_SAMPLE) { .left = true });
    M_Run(1);
    CHECK(M_DrawnSelected(24));
    for (int32_t i = 0; i < 4; i++) {
        M_Press(m_Down);
    }
    M_Press(m_Shoot);
    M_Run(1);
    CHECK(M_DrawnSelected(24));
    CHECK_EQ_INT(g_Settings->color, SETTINGS_COLOR_16);
    M_Teardown();
}
