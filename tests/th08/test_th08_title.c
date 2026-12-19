#include "tests/chain_probe.h"
#include "tests/gfx_recorder.h"
#include "tests/host_fake.h"
#include "tests/scene_test.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th08/th08_anm_builder.h"
#include "tests/th08/th08_data.h"
#include "tests/th08/th08_notes.h"
#include "th08/anm.h"
#include "th08/ascii.h"
#include "th08/buttons.h"
#include "th08/game_time.h"
#include "th08/menu.h"
#include "th08/progress.h"
#include "th08/replay.h"
#include "th08/saves.h"
#include "th08/scene.h"
#include "th08/scenes/spell_select.h"
#include "th08/scenes/title.h"
#include "th08/session.h"
#include "th08/settings.h"
#include "th08/sound.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/image.h"
#include "core/io/file.h"
#include "core/io/writer.h"
#include "stg/chain.h"
#include "stg/replay_files.h"

#include <math.h>
#include <string.h>

#define M_SPRITE_OP 3
#define M_STOP_OP 20
// Brings the title from its first calc to its menu: nine calcs render the
// help, ten more pass before the menu takes a choice.
#define M_OPEN_FRAMES 20
// Gives each ANM of the test files the sprites of the key config's digits.
#define M_ANM_SPRITES 20
#define M_IDLE_FRAMES 1500
#define M_INFO_FRAMES 6000

static const TH08_DATA_FILE m_Version = { "th08_0100d.ver", "0100d" };
static const BUTTONS_SAMPLE m_NoInput;
static const BUTTONS_SAMPLE m_Shoot = { .shoot = true };
static const BUTTONS_SAMPLE m_Bomb = { .bomb = true };
static const BUTTONS_SAMPLE m_Up = { .up = true };
static const BUTTONS_SAMPLE m_Down = { .down = true };
static const BUTTONS_SAMPLE m_Left = { .left = true };
static const BUTTONS_SAMPLE m_Right = { .right = true };
static char *m_Directory;

static void M_MakeDir(const char *const name)
{
    char *const dir = TestDir_Join(m_Directory, name);
    CHECK(Result_Log(File_MakeDir(dir), LOG_LEVEL_ERROR));
    Mem_Free(dir);
}

static void M_WriteImage(const char *const name)
{
    IMAGE image = Image_Create(4, 4, &g_HeapAllocator);
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    Image_EncodePng(&image, &writer);
    size_t size;
    uint8_t *const bytes = Writer_TakeBuffer(&writer, &size);
    Result_Ignore(Writer_Close(&writer));
    Th08Data_WriteFile(m_Directory, name, bytes, size);
    Allocator_Free(&g_HeapAllocator, bytes, size);
    Image_Free(&image);
}

// Writes name with count scripts, split into a chain of ANMs as the
// builder holds ANM_BUILDER_MAX_SCRIPTS each. Each ANM has M_ANM_SPRITES
// sprites and
// its scripts show the first.
static void M_WriteAnm(const char *const name, const int32_t count)
{
    static ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    for (int32_t first = 0; first < count; first += ANM_BUILDER_MAX_SCRIPTS) {
        ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 32, 16, "@");
        const int32_t k = first / ANM_BUILDER_MAX_SCRIPTS;
        for (int32_t i = 0; i < M_ANM_SPRITES; i++) {
            const float x = (float)(i % 2) * 16.0f;
            AnmBuilder_AddSprite(
                anm, M_ANM_SPRITES * k + i, x, 0.0f, 16.0f, 16.0f);
        }
        const uint32_t sprite = (uint32_t)(M_ANM_SPRITES * k);
        for (int32_t i = first;
             i < count && i < first + ANM_BUILDER_MAX_SCRIPTS; i++) {
            const int32_t s = AnmBuilder_BeginScript(anm, i);
            AnmBuilder_Instr(anm, s, M_SPRITE_OP, 0, 0, &sprite, 1);
            AnmBuilder_Instr(anm, s, M_STOP_OP, 0, 0, nullptr, 0);
            AnmBuilder_End(anm, s);
        }
    }
    AnmBuilder_WriteFile(&builder, m_Directory, name);
}

// Returns a replay of shot, difficulty and slowdown with one frame in each
// of stages, in *size bytes.
static uint8_t *M_Replay(
    const uint8_t shot, const uint8_t difficulty, const int32_t *const stages,
    const size_t count, const float slowdown, size_t *const size)
{
    REPLAY_FILE *const file = Mem_AllocZ(sizeof(REPLAY_FILE));
    file->saved = 1;
    file->shot = shot;
    file->difficulty = difficulty;
    memcpy(file->date, "12/11", 6);
    strcpy(file->name, "TEST");
    file->spell_card = -1;
    file->slowdown = slowdown;
    file->version_byte = 100;
    file->sub_version = 0x100;
    file->format_version = 30;
    memcpy(file->exe_version, "0100d", 6);
    for (size_t i = 0; i < count; i++) {
        REPLAY_STAGE *const stage = Mem_AllocZ(sizeof(REPLAY_STAGE));
        stage->score = 100 * (stages[i] + 1);
        stage->frame_count = 1;
        stage->frames = Mem_AllocZ(sizeof(stage->frames[0]));
        file->stages[stages[i]] = stage;
        file->fps_counts[stages[i]] = 1;
        file->fps[stages[i]] = Mem_AllocZ(1);
    }
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    CHECK(Result_Log(Replay_Write(&writer, file), LOG_LEVEL_ERROR));
    uint8_t *const bytes = Writer_TakeBuffer(&writer, size);
    Result_Ignore(Writer_Close(&writer));
    Replay_Free(file);
    return bytes;
}

static void M_WriteReplay(
    const char *const name, const uint8_t shot, const int32_t *const stages,
    const size_t count)
{
    size_t size;
    uint8_t *const bytes =
        M_Replay(shot, DIFFICULTY_HARD, stages, count, 0.0f, &size);
    Th08Data_WriteFile(m_Directory, name, bytes, size);
    Allocator_Free(&g_HeapAllocator, bytes, size);
}

static void M_KeepDemo(
    const int32_t index, const uint8_t shot, const int32_t stage)
{
    size_t size;
    uint8_t *const bytes =
        M_Replay(shot, DIFFICULTY_NORMAL, &stage, 1, 0.0f, &size);
    ReplayFiles_Add(Title_GetDemoPath(index), bytes, size);
}

static void M_Setup(const char *const case_name)
{
    m_Directory = TestDir_Prepare(case_name);
    Th08Data_WriteArchive(m_Directory, &m_Version, 1);
    Th08Data_WriteMusic(m_Directory, nullptr, 0);
    M_MakeDir("title");
    M_MakeDir("replay");
    M_WriteImage("title/title00.png");
    M_WriteImage("title/select00.png");
    M_WriteImage("title/info00.jpg");
    M_WriteImage("title/info02.jpg");
    M_WriteAnm("title01.anm", MENU_SPRITE_COUNT);
    M_WriteAnm("resulttext.anm", 0x10);
    // The spell card practice renders its details into sprites 0x15 on.
    M_WriteAnm("text.anm", ANM_BUILDER_MAX_SCRIPTS + 1);
    CHECK(Result_Log(Th08Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GfxRecorder_Start();
    GameTime_Resume();
    Session_Reset();
    Progress_Reset();
    FakeHost_Reset();
    for (int32_t device = 0; device < INPUT_DEVICE_COUNT; device++) {
        FakeHost_SetDeviceInput(
            (INPUT_DEVICE)device, &m_NoInput, sizeof(m_NoInput));
    }
    Settings_Reset();
    Buttons_Clear();
    Buttons_ClearPlay();
    Sound_Reset();
    Saves_Load();
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    CHECK(Result_Log(Anm_Load(0, "text.anm", 0x700), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Scene_Register(), LOG_LEVEL_ERROR));
}

static void M_Teardown(void)
{
    Chain_Shutdown();
    Ascii_Reset();
    Anm_Shutdown();
    Saves_Free();
    ReplayFiles_Clear();
    GfxRecorder_Stop();
    Th08Data_Unmount();
    Mem_Free(m_Directory);
}

static CHAIN_RUN M_Tick(const BUTTONS_SAMPLE input)
{
    Sound_Reset();
    Buttons_Latch(&input);
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    Ascii_Reset();
    const CHAIN_RUN run = Chain_RunCalc();
    Saves_ScanReplays();
    return run;
}

static void M_Run(const int32_t ticks)
{
    for (int32_t i = 0; i < ticks; i++) {
        M_Tick(m_NoInput);
    }
}

// Runs ticks calcs without input and without drawing, for the long idle
// waits, where drawing the whole menu each tick made the test slow.
static void M_Wait(const int32_t ticks)
{
    for (int32_t i = 0; i < ticks; i++) {
        Sound_Reset();
        Buttons_Latch(&m_NoInput);
        Ascii_Reset();
        Chain_RunCalc();
        Saves_ScanReplays();
    }
}

static void M_Press(const BUTTONS_SAMPLE input)
{
    M_Tick(input);
    M_Tick(m_NoInput);
}

static void M_PressTimes(const BUTTONS_SAMPLE input, const int32_t times)
{
    for (int32_t i = 0; i < times; i++) {
        M_Press(input);
    }
}

static void M_OpenTitle(void)
{
    M_Run(M_OPEN_FRAMES);
    CHECK(Title_IsIdle());
}

// Returns the title menu's entry that shows as chosen.
static int32_t M_Chosen(void)
{
    int32_t chosen = -1;
    for (int32_t i = 0; i < 9; i++) {
        const ANM_VM *const vm = &g_Menu->sprites[i + 1];
        if (vm->sprite == vm->base_sprite) {
            CHECK_EQ_INT(chosen, -1);
            chosen = i;
        }
    }
    return chosen;
}

TEST(the_title_renders_a_help_text_a_calc_then_takes_input)
{
    M_Setup("help_a_calc");
    M_Run(9);
    CHECK(!Title_IsIdle());
    M_Run(1);
    CHECK(Title_IsIdle());
    CHECK_EQ_INT(M_Chosen(), 0);
    M_Teardown();
}

TEST(the_cursor_skips_the_locked_extra_and_spell_card_entries)
{
    M_Setup("locked_entries");
    M_OpenTitle();
    CHECK_EQ_INT(g_Menu->sprites[2].color, COLOR_ARGB(0xff, 0x40, 0x40, 0x40));
    CHECK_EQ_INT(g_Menu->sprites[3].color, COLOR_ARGB(0xff, 0x40, 0x40, 0x40));
    M_Press(m_Down);
    CHECK_EQ_INT(M_Chosen(), 3);
    M_Press(m_Up);
    CHECK_EQ_INT(M_Chosen(), 0);
    M_Press(m_Up);
    CHECK_EQ_INT(M_Chosen(), 8);
    M_Teardown();
}

TEST(cancel_moves_to_quit_and_quit_leaves_sixty_calcs_after)
{
    M_Setup("quit");
    M_OpenTitle();
    M_Press(m_Bomb);
    CHECK_EQ_INT(M_Chosen(), 8);
    M_Tick(m_Shoot);
    M_Run(59);
    CHECK(Scene_IsOpen(SCENE_TITLE));
    M_Run(2);
    CHECK(!Scene_IsOpen(SCENE_TITLE));
    M_Teardown();
}

TEST(the_demo_starts_after_1500_idle_calcs_from_its_first_stage)
{
    M_Setup("demo");
    for (int32_t i = 0; i < TITLE_DEMO_COUNT; i++) {
        M_KeepDemo(i, (uint8_t)(SHOT_TYPE_REIMU + i), STAGE_2 + i);
    }
    M_OpenTitle();
    // The menu took its first calc ten calcs before M_OpenTitle returned,
    // and the switch to the demo applies in the calc after the request.
    M_Wait(M_IDLE_FRAMES - (M_OPEN_FRAMES - 10));
    CHECK(Scene_IsOpen(SCENE_TITLE));
    M_Run(1);
    CHECK(!Scene_IsOpen(SCENE_TITLE));
    CHECK_EQ_INT(g_Session->run.character, SHOT_TYPE_REIMU);
    CHECK_EQ_INT(g_Session->run.shot_type, 0);
    CHECK_EQ_INT(g_Session->run.difficulty, DIFFICULTY_NORMAL);
    CHECK_EQ_INT(g_Session->run.stage, STAGE_2);
    M_Teardown();
}

TEST(input_holds_the_demo_off_and_a_missing_demo_waits_again)
{
    M_Setup("demo_missing");
    M_OpenTitle();
    M_Wait(M_IDLE_FRAMES - 10);
    M_Press(m_Left);
    M_Wait(M_IDLE_FRAMES);
    CHECK(Title_IsIdle());
    M_Teardown();
}

static void M_OpenReplays(void)
{
    M_OpenTitle();
    M_PressTimes(m_Down, 2);
    CHECK_EQ_INT(M_Chosen(), 4);
    M_Press(m_Shoot);
    M_Run(20);
}

TEST(the_replay_menu_starts_the_picked_stage_with_the_playback_choice)
{
    M_Setup("replay_menu");
    const int32_t stages[] = { STAGE_3, STAGE_4B };
    M_WriteReplay("replay/th8_01.rpy", SHOT_TYPE_GHOST_TEAM, stages, 2);
    M_OpenReplays();
    M_Press(m_Shoot);
    M_Press(m_Down);
    M_Press(m_Shoot);
    M_Press(m_Down);
    M_Tick(m_Shoot);
    CHECK(Scene_IsOpen(SCENE_TITLE));
    M_Tick(m_NoInput);
    CHECK(!Scene_IsOpen(SCENE_TITLE));
    CHECK_EQ_INT(g_Session->run.character, SHOT_TYPE_GHOST_TEAM);
    CHECK_EQ_INT(g_Session->run.difficulty, DIFFICULTY_HARD);
    CHECK_EQ_INT(g_Session->run.stage, STAGE_4B);
    CHECK(!g_Session->run.in_spell_card_practice);
    M_Teardown();
}

TEST(replay_stage_slowdown_keeps_the_original_indeterminate_text)
{
    for (int32_t indeterminate = 0; indeterminate <= 1; indeterminate++) {
        M_Setup(indeterminate ? "slowdown_nan" : "slowdown_finite");
        const float slowdown = indeterminate ? copysignf(NAN, -1.0f) : 0.0f;
        const int32_t stage = STAGE_3;
        size_t size;
        uint8_t *const bytes = M_Replay(
            SHOT_TYPE_GHOST_TEAM, DIFFICULTY_HARD, &stage, 1, slowdown, &size);
        Th08Data_WriteFile(m_Directory, "replay/th8_01.rpy", bytes, size);
        Allocator_Free(&g_HeapAllocator, bytes, size);
        M_OpenReplays();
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

TEST(the_replay_menu_cancels_back_to_its_entry)
{
    M_Setup("replay_cancel");
    M_OpenReplays();
    M_Press(m_Bomb);
    M_Run(30);
    M_Run(M_OPEN_FRAMES);
    CHECK(Title_IsIdle());
    CHECK_EQ_INT(M_Chosen(), 4);
    M_Teardown();
}

// Leaves the title for the score screen, which is not ported and quits,
// and begins the title again in the next calc.
static void M_Revisit(void)
{
    SceneTest_SwitchTo(&g_SceneFlow, SCENE_SCORE_BROWSE);
    M_Tick(m_NoInput);
    CHECK(!Scene_IsOpen(SCENE_TITLE));
    SceneTest_StartAt(&g_SceneFlow, SCENE_TITLE);
    M_Tick(m_NoInput);
}

// Opens the Extra stage for the Barrier Team in the title, so that the
// next title shows its info screen.
static void M_OpenExtra(void)
{
    M_OpenTitle();
    Progress_MarkCleared(
        SHOT_TYPE_BARRIER_TEAM, DIFFICULTY_NORMAL, STAGE_6B, false);
    CHECK(Progress_AnyShotHasExtraOpen());
    M_Revisit();
}

TEST(an_info_screen_shows_once_and_shoot_cuts_it_short_at_180)
{
    M_Setup("info");
    M_OpenExtra();
    CHECK(Title_IsSplashing());
    M_Run(179);
    M_Tick(m_Shoot);
    M_Run(18);
    CHECK(Title_IsSplashing());
    M_Run(1);
    CHECK(!Title_IsSplashing());
    M_Run(M_OPEN_FRAMES);
    M_Revisit();
    CHECK(Scene_IsOpen(SCENE_TITLE));
    CHECK(!Title_IsSplashing());
    M_Teardown();
}

TEST(an_info_screen_shows_for_6000_calcs)
{
    M_Setup("info_whole");
    M_OpenExtra();
    M_Run(M_INFO_FRAMES - 2);
    CHECK(Title_IsSplashing());
    M_Run(1);
    CHECK(!Title_IsSplashing());
    M_Teardown();
}

// Draws a frame and returns the alpha of its last quad: the fade in, which
// draws over everything.
static int32_t M_TopAlpha(void)
{
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    const int32_t count = GfxRecorder_QuadCount();
    if (count == 0) {
        return -1;
    }
    return GfxRecorder_Quad(count - 1)->vertices[0].color.alpha;
}

TEST(the_fade_in_after_an_info_screen_steps_in_the_same_calc)
{
    M_Setup("info_fade");
    // The fade draws its first step after its second calc.
    M_Run(2);
    const int32_t first_step = M_TopAlpha();
    CHECK(first_step > 0 && first_step < 0xff);
    M_OpenExtra();
    M_Run(M_INFO_FRAMES);
    CHECK(!Title_IsSplashing());
    CHECK_EQ_INT(M_TopAlpha(), first_step);
    M_Teardown();
}

// Opens the options from the title, ready for input.
static void M_OpenOptions(void)
{
    M_OpenTitle();
    M_PressTimes(m_Up, 2);
    M_Press(m_Shoot);
    M_Run(30);
    M_Run(4);
}

TEST(the_options_change_the_settings_and_the_window_mode)
{
    M_Setup("options");
    M_OpenOptions();
    M_Press(m_Right);
    CHECK_EQ_INT(g_Settings->lives, 3);
    M_Press(m_Down);
    M_Press(m_Left);
    CHECK_EQ_INT(g_Settings->color, SETTINGS_COLOR_16);
    M_Press(m_Down);
    M_Tick(m_Left);
    CHECK_EQ_INT(g_SoundEvents->music, SOUND_MUSIC_PLAY);
    CHECK_EQ_INT(g_Settings->music, SETTINGS_MUSIC_OFF);
    M_Tick(m_NoInput);
    M_PressTimes(m_Down, 3);
    M_Press(m_Right);
    CHECK_EQ_INT(g_FakeHost.request_count, 0);
    M_Press(m_Down);
    M_Press(m_Left);
    CHECK(g_Settings->slowdown);
    M_Press(m_Bomb);
    M_Press(m_Bomb);
    CHECK_EQ_INT(g_FakeHost.request_count, 1);
    CHECK_EQ_INT(g_FakeHost.requests[0].kind, 'f');
    CHECK_EQ_INT(g_FakeHost.requests[0].action, 1);
    M_OpenTitle();
    CHECK_EQ_INT(M_Chosen(), 7);
    M_Press(m_Shoot);
    M_Run(30);
    M_Run(4);
    M_PressTimes(m_Down, 7);
    M_Press(m_Shoot);
    CHECK_EQ_INT(g_Settings->lives, 2);
    CHECK_EQ_INT(g_Settings->music, SETTINGS_MUSIC_WAVE);
    CHECK(!g_Settings->slowdown);
    CHECK_EQ_INT(g_Settings->color, SETTINGS_COLOR_16);
    M_Teardown();
}

TEST(the_lives_choices_open_past_five_by_plays)
{
    M_Setup("options_lives");
    M_OpenOptions();
    M_Press(m_Left);
    CHECK_EQ_INT(g_Settings->lives, 1);
    M_PressTimes(m_Left, 2);
    CHECK_EQ_INT(g_Settings->lives, 4);
    CHECK(!g_Menu->sprites[0x19].visible);
    CHECK(!g_Menu->sprites[0x1a].visible);
    for (int32_t i = 0; i < 30; i++) {
        Progress_CountPlay();
    }
    M_Press(m_Right);
    CHECK_EQ_INT(g_Settings->lives, 5);
    M_Press(m_Right);
    CHECK_EQ_INT(g_Settings->lives, 0);
    for (int32_t i = 0; i < 30; i++) {
        Progress_CountPlay();
    }
    M_Press(m_Left);
    CHECK_EQ_INT(g_Settings->lives, 6);
    M_Teardown();
}

TEST(a_volume_press_steps_by_four_then_one_and_a_hold_by_one)
{
    M_Setup("options_volume");
    M_OpenOptions();
    M_PressTimes(m_Down, 3);
    M_Press(m_Left);
    CHECK_EQ_INT(g_Settings->bgm_volume, 95);
    for (int32_t i = 0; i < 30; i++) {
        M_Tick(m_Left);
    }
    CHECK_EQ_INT(g_Settings->bgm_volume, 90);
    M_Tick(m_Left);
    CHECK_EQ_INT(g_Settings->bgm_volume, 89);
    M_Tick(m_NoInput);
    M_PressTimes(m_Right, 3);
    CHECK_EQ_INT(g_Settings->bgm_volume, 100);
    CHECK_EQ_INT(g_Menu->sprites[0x20].color >> 24, 0xff);
    M_Press(m_Down);
    M_Press(m_Right);
    CHECK_EQ_INT(g_Settings->se_volume, 85);
    CHECK_EQ_INT(g_Menu->sprites[0x24].color >> 24, 0);
    int32_t previews = 0;
    for (int32_t i = 0; i < 100; i++) {
        M_Tick(m_NoInput);
        previews += g_SoundEvents->queue[0] == SOUND_EFFECT_TIMEOUT;
    }
    CHECK_EQ_INT(previews, 2);
    M_Teardown();
}

TEST(the_options_close_after_an_idle_minute)
{
    M_Setup("options_idle");
    M_OpenOptions();
    M_Wait(3600 - 6);
    CHECK_EQ_INT(g_SoundEvents->queue[0], -1);
    M_Run(1);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_CANCEL);
    M_Teardown();
}

static INPUT_BINDING M_Binding(const char *const name)
{
    INPUT_BINDING binding;
    CHECK(Input_BindingFromName(name, &binding));
    return binding;
}

static void M_Bind(const BUTTONS_ACTION action, const char *const name)
{
    g_FakeHost.bindings[0][action][g_FakeHost.binding_counts[0][action]++] =
        M_Binding(name);
}

static void M_OpenKeyConfig(void)
{
    M_Bind(BUTTONS_ACTION_shoot, "south");
    M_Bind(BUTTONS_ACTION_focus, "west");
    M_Bind(BUTTONS_ACTION_bomb, "east");
    M_OpenOptions();
    M_PressTimes(m_Down, 8);
    M_Press(m_Shoot);
}

TEST(the_key_config_swaps_a_pressed_button_with_its_row)
{
    M_Setup("keys");
    M_OpenKeyConfig();
    g_FakeHost.pad_pending = true;
    g_FakeHost.pad_press = M_Binding("west");
    M_Tick(m_NoInput);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_OK);
    // The rows show the mapping before a press applies, as the original's.
    M_Tick(m_NoInput);
    const ANM_VM *const tens = &g_Menu->sprites[0x39];
    const ANM_VM *const ones = &g_Menu->sprites[0x3a];
    CHECK_EQ_INT(tens->sprite, tens->base_sprite);
    CHECK_EQ_INT(ones->sprite, ones->base_sprite + 4);
    M_PressTimes(m_Up, 1);
    M_Press(m_Shoot);
    CHECK_EQ_INT(g_FakeHost.request_count, 4);
    CHECK_EQ_INT(g_FakeHost.requests[0].kind, 'u');
    CHECK_EQ_INT(g_FakeHost.requests[0].action, BUTTONS_ACTION_shoot);
    CHECK_EQ_INT(g_FakeHost.requests[1].kind, 'b');
    CHECK_EQ_INT(g_FakeHost.requests[1].action, BUTTONS_ACTION_shoot);
    CHECK(
        g_FakeHost.requests[1].binding.codes[0] == M_Binding("west").codes[0]);
    CHECK_EQ_INT(g_FakeHost.requests[3].kind, 'b');
    CHECK_EQ_INT(g_FakeHost.requests[3].action, BUTTONS_ACTION_focus);
    CHECK(
        g_FakeHost.requests[3].binding.codes[0] == M_Binding("south").codes[0]);
    M_Teardown();
}

TEST(a_joystick_button_swaps_with_the_row_of_its_number)
{
    // joy_button_2 shows as 2, the number of the default west.
    M_Setup("keys_joystick");
    M_OpenKeyConfig();
    g_FakeHost.pad_pending = true;
    g_FakeHost.pad_press = M_Binding("joy_button_2");
    M_Tick(m_NoInput);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_OK);
    M_PressTimes(m_Up, 1);
    M_Press(m_Shoot);
    CHECK_EQ_INT(g_FakeHost.request_count, 4);
    CHECK_EQ_INT(g_FakeHost.requests[1].action, BUTTONS_ACTION_shoot);
    CHECK(
        g_FakeHost.requests[1].binding.codes[0]
        == M_Binding("joy_button_2").codes[0]);
    CHECK_EQ_INT(g_FakeHost.requests[3].action, BUTTONS_ACTION_focus);
    CHECK(
        g_FakeHost.requests[3].binding.codes[0] == M_Binding("south").codes[0]);
    M_Teardown();
}

TEST(the_key_config_toggles_shoot_focus_and_restores_defaults)
{
    M_Setup("keys_focus");
    M_OpenKeyConfig();
    M_PressTimes(m_Down, 9);
    M_Press(m_Right);
    CHECK(!g_Settings->shoot_focuses);
    M_Press((BUTTONS_SAMPLE) { .left = true, .right = true });
    CHECK(!g_Settings->shoot_focuses);
    M_Press(m_Left);
    CHECK(g_Settings->shoot_focuses);
    M_Press(m_Left);
    M_Press(m_Down);
    M_Press(m_Shoot);
    CHECK(g_Settings->shoot_focuses);
    M_Press(m_Down);
    M_Press(m_Shoot);
    CHECK_EQ_INT(g_FakeHost.requests[0].kind, 'r');
    M_Teardown();
}

// Confirms the title menu entry at the cursor, then the difficulty and
// character selects.
static void M_ConfirmSelects(void)
{
    M_Press(m_Shoot);
    M_Run(10);
    M_Press(m_Shoot);
    M_Run(10);
    M_Tick(m_Shoot);
}

// Returns whether the select started a game: it stopped the music and, as
// gameplay is not ported yet, the title closed in the calc after.
static bool M_PlayRequested(void)
{
    const bool stopped = g_SoundEvents->music == SOUND_MUSIC_STOP;
    M_Tick(m_NoInput);
    return stopped && !Scene_IsOpen(SCENE_TITLE);
}

TEST(start_sets_up_a_game_from_the_selects)
{
    M_Setup("start");
    M_OpenTitle();
    M_ConfirmSelects();
    CHECK_EQ_INT(g_Session->run.difficulty, DIFFICULTY_NORMAL);
    CHECK_EQ_INT(g_Session->run.character, SHOT_TYPE_BARRIER_TEAM);
    CHECK_EQ_INT(g_Session->run.shot_type, 0);
    CHECK_EQ_INT(g_Session->run.stage, STAGE_1);
    CHECK(!g_Session->run.in_replay);
    CHECK(!g_Session->run.in_practice);
    CHECK(M_PlayRequested());
    M_Teardown();
}

TEST(the_selects_choose_difficulty_and_team)
{
    M_Setup("choose");
    M_OpenTitle();
    M_Press(m_Shoot);
    M_Run(10);
    M_PressTimes(m_Down, 2);
    M_Press(m_Shoot);
    M_Run(10);
    M_Press(m_Left);
    M_Tick(m_Shoot);
    CHECK(M_PlayRequested());
    CHECK_EQ_INT(g_Session->run.difficulty, DIFFICULTY_LUNATIC);
    CHECK_EQ_INT(g_Session->run.character, SHOT_TYPE_GHOST_TEAM);
    CHECK_EQ_INT(g_Settings->difficulty, DIFFICULTY_LUNATIC);
    M_Teardown();
}

TEST(a_cancel_goes_back_one_select_and_keeps_the_choice)
{
    M_Setup("cancel");
    M_OpenTitle();
    M_Press(m_Shoot);
    M_Run(10);
    M_Press(m_Down);
    M_Press(m_Shoot);
    M_Run(10);
    M_Press(m_Right);
    M_Press(m_Bomb);
    CHECK_EQ_INT(g_Session->run.character, SHOT_TYPE_MAGIC_TEAM);
    M_Run(10);
    M_Press(m_Bomb);
    M_Run(40);
    CHECK_EQ_INT(g_Settings->difficulty, DIFFICULTY_HARD);
    CHECK(Title_IsIdle());
    CHECK_EQ_INT(M_Chosen(), 0);
    M_ConfirmSelects();
    CHECK(M_PlayRequested());
    CHECK_EQ_INT(g_Session->run.difficulty, DIFFICULTY_HARD);
    CHECK_EQ_INT(g_Session->run.character, SHOT_TYPE_MAGIC_TEAM);
    M_Teardown();
}

TEST(the_characters_alone_open_once_every_team_opens_the_extra_stage)
{
    M_Setup("solo");
    M_OpenTitle();
    for (int32_t team = 0; team < 4; team++) {
        Progress_MarkCleared(team, DIFFICULTY_EASY, STAGE_6B, false);
    }
    M_Press(m_Shoot);
    M_Run(10);
    M_Press(m_Shoot);
    M_Run(10);
    M_Press(m_Left);
    M_Tick(m_Shoot);
    CHECK(M_PlayRequested());
    CHECK_EQ_INT(g_Session->run.character, SHOT_TYPE_YUYUKO);
    M_Teardown();
}

TEST(extra_starts_the_extra_stage_with_a_team_that_opened_it)
{
    M_Setup("extra");
    M_OpenTitle();
    Progress_MarkCleared(
        SHOT_TYPE_SCARLET_TEAM, DIFFICULTY_NORMAL, STAGE_6B, false);
    M_Press(m_Down);
    CHECK_EQ_INT(M_Chosen(), 1);
    M_ConfirmSelects();
    CHECK(M_PlayRequested());
    CHECK_EQ_INT(g_Session->run.difficulty, DIFFICULTY_EXTRA);
    CHECK_EQ_INT(g_Session->run.stage, STAGE_EXTRA);
    CHECK_EQ_INT(g_Session->run.character, SHOT_TYPE_SCARLET_TEAM);
    CHECK_EQ_INT(g_Settings->difficulty, DIFFICULTY_EXTRA);
    M_Teardown();
}

// Opens the practice stage select of the Barrier Team on Normal.
static void M_OpenPracticeStages(void)
{
    M_Press(m_Down);
    CHECK_EQ_INT(M_Chosen(), 3);
    M_Press(m_Shoot);
    M_Run(10);
    M_Press(m_Shoot);
    M_Run(10);
    M_Press(m_Shoot);
    M_Run(10);
}

// Draws a frame and checks the practice scores of stages 1 to 3 open,
// with the cursor on stage 3.
static void M_CheckPracticeScores(void)
{
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    CHECK_EQ_INT(g_AsciiText->string_count, 9);
    CHECK_EQ_STR(g_AsciiText->strings[0].text, "Stage    HI-Score");
    const ASCII_STRING *const rows = &g_AsciiText->strings[1];
    CHECK_EQ_STR(rows[2].text, "Stage3          00 (  0)");
    CHECK(rows[2].highlight);
    CHECK(!rows[1].highlight);
    CHECK_EQ_INT(rows[1].color, COLOR_ARGB(0xff, 0xa0, 0xa0, 0xa0));
    CHECK_EQ_INT(rows[3].color, COLOR_ARGB(0xff, 0x40, 0x40, 0x40));
    Ascii_Reset();
}

TEST(practice_offers_the_cleared_stages)
{
    M_Setup("practice");
    M_OpenTitle();
    const SESSION session = *g_Session;
    Session_SetCharacter(SHOT_TYPE_BARRIER_TEAM);
    Session_SetDifficulty(DIFFICULTY_NORMAL);
    for (int32_t stage = STAGE_1; stage <= STAGE_3; stage++) {
        Session_SetStage(stage);
        Progress_MarkStageCleared();
    }
    Session_Restore(&session);
    M_OpenPracticeStages();
    M_Press(m_Up);
    M_CheckPracticeScores();
    M_Tick(m_Shoot);
    CHECK(M_PlayRequested());
    CHECK(g_Session->run.in_practice);
    CHECK_EQ_INT(g_Session->run.difficulty, DIFFICULTY_NORMAL);
    CHECK_EQ_INT(g_Session->run.stage, STAGE_3);
    M_Teardown();
}

TEST(a_practice_cancels_back_to_its_title_entry)
{
    M_Setup("practice_cancel");
    M_OpenTitle();
    M_OpenPracticeStages();
    M_Press(m_Bomb);
    M_Run(10);
    M_Press(m_Bomb);
    M_Run(10);
    M_Press(m_Bomb);
    M_Run(40);
    CHECK(!g_Session->run.in_practice);
    CHECK(Title_IsIdle());
    CHECK_EQ_INT(M_Chosen(), 3);
    M_Teardown();
}

// Opens the spell card practice entry, which a team's clear of Final A
// opens, and waits until its stage lists take input.
static void M_OpenSpellPractice(void)
{
    Progress_MarkCleared(
        SHOT_TYPE_BARRIER_TEAM, DIFFICULTY_NORMAL, STAGE_6A, true);
    for (int32_t i = 0; i < 2 && M_Chosen() != 2; i++) {
        M_Press(m_Down);
    }
    CHECK_EQ_INT(M_Chosen(), 2);
    M_Press(m_Shoot);
    CHECK_EQ_INT(SceneTest_Top(), SCENE_SPELL_SELECT);
    M_Run(10);
}

// Begins the title again after a start, skips the info screens of what
// opened in the meantime, and lets the title walk back to the practice.
static void M_ReturnToTitle(void)
{
    SceneTest_StartAt(&g_SceneFlow, SCENE_TITLE);
    M_Tick(m_NoInput);
    for (int32_t i = 0; i < 3 && Title_IsSplashing(); i++) {
        M_Run(179);
        M_Tick(m_Shoot);
        M_Run(20);
    }
    M_Run(4);
}

// Draws a frame and returns the strings that it queued.
static const ASCII_STRING *M_DrawStrings(const int32_t count)
{
    Ascii_Reset();
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    CHECK_EQ_INT(g_AsciiText->string_count, count);
    return g_AsciiText->strings;
}

// Counts an attempt at card by shot, captured in practice when captured.
static void M_Attempt(
    const int32_t shot, const int32_t card, const bool captured)
{
    const SESSION session = *g_Session;
    Session_SetCharacter((uint8_t)shot);
    Session_SetSpellCardPractice(true);
    Progress_AddSpellCardAttempt(card, "Name", "User");
    if (captured) {
        Progress_AddSpellCardCapture(card, 100, "", "");
    }
    Session_Restore(&session);
}

TEST(spell_practice_opens_with_a_final_a_clear)
{
    M_Setup("spell_open");
    M_OpenTitle();
    M_OpenSpellPractice();
    CHECK(g_Session->run.in_practice);
    CHECK(g_Session->run.in_spell_card_practice);
    M_Press(m_Bomb);
    M_Run(30);
    CHECK_EQ_INT(SceneTest_Top(), SCENE_TITLE);
    M_Run(M_OPEN_FRAMES);
    CHECK(Title_IsIdle());
    CHECK_EQ_INT(M_Chosen(), 2);
    CHECK(!g_Session->run.in_practice);
    M_Teardown();
}

#define M_MAX_DRAWS 32

// Holds the draw elements of the chain at a moment.
typedef struct {
    const CHAIN_ELEM *elems[M_MAX_DRAWS];
    int32_t count;
} M_DRAWS;

static M_DRAWS M_GetDraws(void)
{
    M_DRAWS draws = {};
    for (const CHAIN_ELEM *elem = ChainProbe_GetDraw()->next; elem != nullptr;
         elem = elem->next) {
        CHECK(draws.count < M_MAX_DRAWS);
        draws.elems[draws.count++] = elem;
    }
    return draws;
}

// Checks that the one draw element added since before, a scene pushed
// over the title, draws after the title's: after the one other element
// that runs a scene.
static void M_CheckDrawsAfterTitle(const M_DRAWS *const before)
{
    const M_DRAWS after = M_GetDraws();
    CHECK_EQ_INT(after.count, before->count + 1);
    int32_t added = -1;
    for (int32_t i = 0; i < after.count && added < 0; i++) {
        added = i;
        for (int32_t j = 0; j < before->count; j++) {
            if (after.elems[i] == before->elems[j]) {
                added = -1;
            }
        }
    }
    CHECK(added >= 0);
    int32_t scenes_before = 0;
    for (int32_t i = 0; i < after.count; i++) {
        if (i != added
            && after.elems[i]->callback == after.elems[added]->callback) {
            CHECK(i < added);
            scenes_before++;
        }
    }
    CHECK_EQ_INT(scenes_before, 1);
}

TEST(the_selects_draw_after_the_title)
{
    M_Setup("select_draw");
    M_OpenTitle();
    M_DRAWS before = M_GetDraws();
    M_Press(m_Shoot);
    M_Run(10);
    CHECK_EQ_INT(SceneTest_Top(), SCENE_SELECT);
    M_CheckDrawsAfterTitle(&before);
    M_Press(m_Bomb);
    M_Run(40);
    CHECK(Title_IsIdle());
    before = M_GetDraws();
    M_OpenSpellPractice();
    M_CheckDrawsAfterTitle(&before);
    M_Teardown();
}

TEST(the_stage_lists_count_the_captures_of_the_shot_and_of_all)
{
    M_Setup("spell_lists");
    M_OpenTitle();
    Progress_MarkCleared(
        SHOT_TYPE_SCARLET_TEAM, DIFFICULTY_EASY, STAGE_6A, true);
    M_Attempt(SHOT_TYPE_BARRIER_TEAM, 0, true);
    M_Attempt(SHOT_TYPE_SCARLET_TEAM, 13, false);
    M_OpenSpellPractice();
    const ASCII_STRING *strings = M_DrawStrings(22);
    CHECK_EQ_STR(strings[0].text, " Stage1   ");
    CHECK(strings[0].highlight);
    CHECK_EQ_STR(strings[1].text, "  1(  1)/  1/ 13");
    CHECK_EQ_STR(strings[3].text, "  0(  0)/  1/ 19");
    CHECK_EQ_STR(strings[19].text, "  0(  0)/  0/ 17");
    CHECK_EQ_STR(strings[20].text, " Total");
    CHECK_EQ_STR(strings[21].text, "  1(  1)/  2/222");
    M_Press(m_Right);
    CHECK_EQ_INT(g_Session->run.character, SHOT_TYPE_SCARLET_TEAM);
    strings = M_DrawStrings(22);
    CHECK_EQ_STR(strings[1].text, "  0(  1)/  1/ 13");
    M_Teardown();
}

// Opens the card list of list from the stage lists.
static void M_OpenCards(const int32_t list)
{
    M_PressTimes(m_Down, list);
    M_Press(m_Shoot);
    M_Run(10);
}

TEST(the_card_list_pages_and_shows_the_counts_of_the_shot)
{
    M_Setup("spell_cards");
    M_OpenTitle();
    M_Attempt(SHOT_TYPE_BARRIER_TEAM, 147, true);
    M_Attempt(SHOT_TYPE_BARRIER_TEAM, 147, false);
    M_Attempt(SHOT_TYPE_MAGIC_TEAM, 148, true);
    M_OpenSpellPractice();
    M_OpenCards(STAGE_6B);
    const ASCII_STRING *strings = M_DrawStrings(30);
    CHECK_EQ_STR(strings[0].text, "@No.148");
    CHECK_EQ_STR(strings[1].text, "  1/  2(  0/  0)");
    CHECK_EQ_INT(strings[0].color, COLOR_WHITE);
    CHECK_EQ_STR(strings[2].text, "*No.149");
    CHECK_EQ_INT(strings[2].color, COLOR_ARGB(0xff, 0x60, 0x60, 0x60));
    M_Press(m_Right);
    strings = M_DrawStrings(30);
    CHECK_EQ_STR(strings[0].text, " No.163");
    M_Press(m_Right);
    strings = M_DrawStrings(28);
    CHECK_EQ_STR(strings[0].text, " No.178");
    CHECK_EQ_INT(strings[0].color, COLOR_WHITE);
    M_Press(m_Right);
    M_Press(m_Left);
    strings = M_DrawStrings(28);
    CHECK_EQ_INT(strings[26].color, COLOR_WHITE);
    M_Teardown();
}

TEST(a_card_starts_once_attempted_and_carries_the_card)
{
    M_Setup("spell_start");
    M_OpenTitle();
    M_Attempt(SHOT_TYPE_BARRIER_TEAM, 148, false);
    M_OpenSpellPractice();
    M_OpenCards(STAGE_6B);
    M_Tick(m_Shoot);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_INVALID);
    M_Tick(m_NoInput);
    CHECK_EQ_INT(SceneTest_Top(), SCENE_SPELL_SELECT);
    M_Press(m_Down);
    M_Tick(m_Shoot);
    CHECK(M_PlayRequested());
    CHECK(g_Session->run.in_spell_card_practice);
    CHECK(g_Session->run.in_practice);
    CHECK_EQ_INT(g_Session->run.practice_spell_card, 148);
    CHECK_EQ_INT(g_Session->run.stage, STAGE_6B);
    CHECK_EQ_INT(g_Session->run.difficulty, DIFFICULTY_NORMAL);
    M_Teardown();
}

TEST(the_title_returns_from_a_practice_to_its_card)
{
    M_Setup("spell_return");
    M_OpenTitle();
    M_Attempt(SHOT_TYPE_BARRIER_TEAM, 166, false);
    M_OpenSpellPractice();
    M_OpenCards(STAGE_6B);
    M_PressTimes(m_Down, 19);
    M_Tick(m_Shoot);
    CHECK(M_PlayRequested());
    M_ReturnToTitle();
    CHECK_EQ_INT(SceneTest_Top(), SCENE_SPELL_SELECT);
    CHECK_EQ_INT(g_Session->run.stage, STAGE_6B);
    const ASCII_STRING *const strings = M_DrawStrings(30);
    CHECK_EQ_STR(strings[0].text, " No.163");
    CHECK_EQ_STR(strings[8].text, " No.167");
    CHECK_EQ_INT(strings[8].color, COLOR_WHITE);
    M_Teardown();
}

// Opens the card list of Stage 6B with names as the "spell_names" of the
// engine config: card 147, which no game attempted, under the cursor, then
// cards 148 and 149.
static void M_OpenTranslatedCards(
    const char *const case_name, const char *const names)
{
    M_Setup(case_name);
    char *const more = Str_Format("spell_names: %s", names);
    Th08Notes_Start(more);
    Mem_Free(more);
    M_OpenTitle();
    M_Attempt(SHOT_TYPE_BARRIER_TEAM, 148, false);
    M_Attempt(SHOT_TYPE_BARRIER_TEAM, 149, false);
    M_OpenSpellPractice();
    M_OpenCards(STAGE_6B);
}

static void M_TeardownTranslated(void)
{
    M_Teardown();
    Th08Notes_Stop();
}

// Each name of the page hides the note: card 149 hides the note of card
// 148.
TEST(each_name_of_the_card_list_hides_the_note)
{
    M_OpenTranslatedCards("spell_page_note", "{'148': 'Moon\\u0014A note'}");
    CHECK(!Th08Notes_Shows());
    M_TeardownTranslated();
}

// The name of the details also hides the note.
TEST(the_details_show_the_translated_name_and_hide_the_note)
{
    M_OpenTranslatedCards("spell_details_note", "{'149': 'Star\\u0014A note'}");
    CHECK(Th08Notes_Shows());
    M_Press(m_Down);
    M_Run(20);
    CHECK(!Th08Notes_Shows());
    M_Press(m_Down);
    M_Run(20);
    CHECK(Th08Notes_Shows());
    M_TeardownTranslated();
}

// Opens the card list of Stage 6B with the members comments of the engine
// config, card 149 captured in practice with the notes note and note2, and
// shows the details of card 149. Returns whether a translator note then
// shows: each test puts one in the text it expects.
static bool M_CommentShowsNote(
    const char *const case_name, const char *const comments,
    const char *const note, const char *const note2)
{
    M_Setup(case_name);
    Th08Notes_Start(comments);
    M_OpenTitle();
    M_Attempt(SHOT_TYPE_BARRIER_TEAM, 148, false);
    const SESSION session = *g_Session;
    Session_SetCharacter(SHOT_TYPE_BARRIER_TEAM);
    Session_SetSpellCardPractice(true);
    Progress_AddSpellCardAttempt(149, "Name", "User");
    Progress_AddSpellCardCapture(149, 100, note, note2);
    Session_Restore(&session);
    M_OpenSpellPractice();
    M_OpenCards(STAGE_6B);
    M_PressTimes(m_Down, 2);
    M_Run(20);
    const bool shows = Th08Notes_Shows();
    M_TeardownTranslated();
    return shows;
}

// The owner and both comment lines (spell_owner and spell_comment_line#1
// and #2) show their notes.
TEST(the_details_show_the_translated_owner_and_comment)
{
    CHECK(M_CommentShowsNote(
        "spell_owner",
        "spell_owners: {'149': 'Rumia\\u0014A note'},"
        "spell_comments: {'149': ['A', 'B']}",
        "Note", "Note"));
    CHECK(M_CommentShowsNote(
        "spell_comment_1",
        "spell_owners: {'149': 'Rumia'},"
        "spell_comments: {'149': ['A\\u0014A note', 'B']}",
        "Note", "Note"));
    CHECK(M_CommentShowsNote(
        "spell_comment_2",
        "spell_owners: {'149': 'Rumia'},"
        "spell_comments: {'149': ['A', 'B\\u0014A note']}",
        "Note", "Note"));
}

// An empty comment line replaces the original's line.
TEST(an_empty_comment_line_replaces_the_original)
{
    CHECK(!M_CommentShowsNote(
        "spell_comment_one_line",
        "spell_owners: {'149': 'Rumia'}, spell_comments: {'149': ['A', '']}",
        "Note", "Note\024A note"));
}

TEST(a_card_without_a_comment_keeps_the_original)
{
    CHECK(M_CommentShowsNote(
        "spell_comment_none",
        "spell_owners: {'148': 'Rumia'}, spell_comments: {'148': ['A', 'B']}",
        "Note\024A note", "Note"));
}

// The hooks sit past the original's choice of marks, so a card that no
// game attempted keeps them.
TEST(an_unseen_card_keeps_its_marks)
{
    M_Setup("spell_comment_unseen");
    Th08Notes_Start(
        "spell_owners: {'147': 'Rumia\\u0014A note'},"
        "spell_comments: {'147': ['A\\u0014B', 'C\\u0014D']}");
    M_OpenTitle();
    M_OpenSpellPractice();
    M_OpenCards(STAGE_6B);
    M_Run(20);
    CHECK(!Th08Notes_Shows());
    M_TeardownTranslated();
}

// A card attempted in practice but never captured there shows the
// original's marks in place of its comment.
TEST(an_uncaptured_card_keeps_its_marks)
{
    M_Setup("spell_comment_uncaptured");
    Th08Notes_Start(
        "spell_comments: {'149': ['A\\u0014A note', 'B\\u0014A note']}");
    M_OpenTitle();
    M_Attempt(SHOT_TYPE_BARRIER_TEAM, 148, false);
    const SESSION session = *g_Session;
    Session_SetCharacter(SHOT_TYPE_BARRIER_TEAM);
    Session_SetSpellCardPractice(true);
    Progress_AddSpellCardAttempt(149, "Name", "User");
    Session_Restore(&session);
    M_OpenSpellPractice();
    M_OpenCards(STAGE_6B);
    M_PressTimes(m_Down, 2);
    M_Run(20);
    CHECK(!Th08Notes_Shows());
    M_TeardownTranslated();
}

TEST(a_last_word_opens_by_its_rule_and_plays_its_stage_on_normal)
{
    M_Setup("spell_last");
    M_OpenTitle();
    Progress_MarkCleared(SHOT_TYPE_BARRIER_TEAM, 0, STAGE_6B, false);
    Progress_MarkCleared(SHOT_TYPE_MAGIC_TEAM, 0, STAGE_6B, false);
    M_OpenSpellPractice();
    M_Press(m_Up);
    M_Press(m_Shoot);
    M_Run(10);
    M_Tick(m_Shoot);
    CHECK(M_PlayRequested());
    CHECK(Progress_IsLastWordOpen(SPELL_CARD_FIRST_LAST_WORD));
    CHECK_EQ_INT(
        g_Session->run.practice_spell_card, SPELL_CARD_FIRST_LAST_WORD);
    CHECK_EQ_INT(g_Session->run.stage, STAGE_1);
    CHECK_EQ_INT(g_Session->run.difficulty, DIFFICULTY_NORMAL);
    M_ReturnToTitle();
    CHECK_EQ_INT(g_Session->run.stage, 9);
    M_Teardown();
}

// The title remains registered beneath Options throughout a live change.
static const CHAIN_ELEM *M_TitleCalc(void)
{
    for (const CHAIN_ELEM *elem = ChainProbe_GetCalc()->next; elem != nullptr;
         elem = elem->next) {
        if (elem->priority == 4) {
            return elem;
        }
    }
    return nullptr;
}

static void M_LivePress(const BUTTONS_SAMPLE input)
{
    CHECK_EQ_INT(M_Tick(input), CHAIN_RUN_CONTINUE);
    CHECK_EQ_INT(M_Tick(m_NoInput), CHAIN_RUN_CONTINUE);
}

TEST(window_options_keep_the_title_and_game_state_alive)
{
    for (int32_t fullscreen = 0; fullscreen <= 1; fullscreen++) {
        M_Setup(fullscreen ? "window_live_fullscreen" : "window_live_windowed");
        g_FakeHost.fullscreen = fullscreen != 0;
        M_OpenOptions();
        Session_AddScore(12345);
        Progress_MarkBgmHeard(3);
        const SESSION session = *g_Session;
        const PROGRESS progress = *g_Progress;
        const CHAIN_ELEM *const title = M_TitleCalc();
        CHECK(title != nullptr);
        for (int32_t row = 0; row < 5; row++) {
            M_LivePress(m_Down);
        }
        M_LivePress(m_Right);
        CHECK_EQ_INT(g_FakeHost.request_count, 0);
        CHECK(M_TitleCalc() == title);
        const SETTINGS chosen_settings = *g_Settings;
        // Cancel first selects Quit, then closes Options through its own edge.
        M_LivePress(m_Bomb);
        M_LivePress(m_Bomb);
        for (int32_t i = 0; i < 40; i++) {
            CHECK_EQ_INT(M_Tick(m_NoInput), CHAIN_RUN_CONTINUE);
        }
        CHECK_EQ_INT(SceneTest_Top(), SCENE_TITLE);
        CHECK(M_TitleCalc() == title);
        CHECK_EQ_INT(g_FakeHost.request_count, 1);
        CHECK_EQ_INT(g_FakeHost.requests[0].kind, 'f');
        CHECK_EQ_INT(g_FakeHost.requests[0].action, fullscreen == 0);
        CHECK(
            memcmp(g_Settings, &chosen_settings, sizeof(chosen_settings)) == 0);
        CHECK(memcmp(g_Session, &session, sizeof(session)) == 0);
        CHECK(memcmp(g_Progress, &progress, sizeof(progress)) == 0);
        M_Teardown();
    }
}

TEST(color_options_keep_the_title_and_game_state_alive)
{
    for (int32_t fullscreen = 0; fullscreen <= 1; fullscreen++) {
        M_Setup(fullscreen ? "color_live_fullscreen" : "color_live_windowed");
        g_FakeHost.fullscreen = fullscreen != 0;
        M_OpenOptions();
        Session_AddScore(12345);
        Progress_MarkBgmHeard(3);
        const SESSION session = *g_Session;
        const PROGRESS progress = *g_Progress;
        const CHAIN_ELEM *const title = M_TitleCalc();
        CHECK(title != nullptr);
        M_LivePress(m_Down);
        M_LivePress(m_Right);
        CHECK_EQ_INT(g_Settings->color, SETTINGS_COLOR_16);
        CHECK_EQ_INT(g_FakeHost.request_count, 0);
        CHECK(M_TitleCalc() == title);
        const SETTINGS chosen_settings = *g_Settings;
        // Cancel first selects Quit, then closes Options through its own edge.
        M_LivePress(m_Bomb);
        M_LivePress(m_Bomb);
        for (int32_t i = 0; i < 40; i++) {
            CHECK_EQ_INT(M_Tick(m_NoInput), CHAIN_RUN_CONTINUE);
        }
        CHECK_EQ_INT(SceneTest_Top(), SCENE_TITLE);
        CHECK(M_TitleCalc() == title);
        CHECK_EQ_INT(g_FakeHost.request_count, 0);
        CHECK_EQ_INT(g_Settings->color, SETTINGS_COLOR_16);
        CHECK(
            memcmp(g_Settings, &chosen_settings, sizeof(chosen_settings)) == 0);
        CHECK(memcmp(g_Session, &session, sizeof(session)) == 0);
        CHECK(memcmp(g_Progress, &progress, sizeof(progress)) == 0);
        M_Teardown();
    }
}

TEST(defaults_options_keep_the_title_and_game_state_alive)
{
    for (int32_t fullscreen = 0; fullscreen <= 1; fullscreen++) {
        M_Setup(
            fullscreen ? "defaults_live_fullscreen" : "defaults_live_windowed");
        g_FakeHost.fullscreen = fullscreen != 0;
        SETTINGS settings = *g_Settings;
        settings.color = SETTINGS_COLOR_16;
        settings.lives = 1;
        settings.music = SETTINGS_MUSIC_OFF;
        settings.sound = false;
        Settings_Set(&settings);
        M_OpenOptions();
        Session_AddScore(12345);
        Progress_MarkBgmHeard(3);
        const SESSION session = *g_Session;
        const PROGRESS progress = *g_Progress;
        const CHAIN_ELEM *const title = M_TitleCalc();
        CHECK(title != nullptr);
        for (int32_t row = 0; row < 5; row++) {
            M_LivePress(m_Down);
        }
        M_LivePress(m_Right);
        for (int32_t row = 5; row < 7; row++) {
            M_LivePress(m_Down);
        }
        M_LivePress(m_Shoot);
        CHECK_EQ_INT(g_Settings->lives, 2);
        CHECK_EQ_INT(g_Settings->music, SETTINGS_MUSIC_WAVE);
        CHECK(g_Settings->sound);
        CHECK_EQ_INT(g_FakeHost.request_count, 0);
        CHECK(M_TitleCalc() == title);
        const SETTINGS chosen_settings = *g_Settings;
        // Cancel first selects Quit, then closes Options through its own edge.
        M_LivePress(m_Bomb);
        M_LivePress(m_Bomb);
        for (int32_t i = 0; i < 40; i++) {
            CHECK_EQ_INT(M_Tick(m_NoInput), CHAIN_RUN_CONTINUE);
        }
        CHECK_EQ_INT(SceneTest_Top(), SCENE_TITLE);
        CHECK(M_TitleCalc() == title);
        CHECK_EQ_INT(g_FakeHost.request_count, 1);
        CHECK_EQ_INT(g_FakeHost.requests[0].kind, 'f');
        CHECK_EQ_INT(g_FakeHost.requests[0].action, fullscreen == 0);
        CHECK_EQ_INT(g_Settings->color, SETTINGS_COLOR_16);
        CHECK(
            memcmp(g_Settings, &chosen_settings, sizeof(chosen_settings)) == 0);
        CHECK(memcmp(g_Session, &session, sizeof(session)) == 0);
        CHECK(memcmp(g_Progress, &progress, sizeof(progress)) == 0);
        M_Teardown();
    }
}
