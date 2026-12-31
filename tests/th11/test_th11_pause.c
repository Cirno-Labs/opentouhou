#include "tests/gfx_recorder.h"
#include "tests/host_fake.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th11/th11_anm_builder.h"
#include "tests/th11/th11_data.h"
#include "tests/th11/th11_loading.h"
#include "th11/anm.h"
#include "th11/ascii.h"
#include "th11/buttons.h"
#include "th11/chain.h"
#include "th11/frame_timing.h"
#include "th11/game_time.h"
#include "th11/gui.h"
#include "th11/menu.h"
#include "th11/player/movement.h"
#include "th11/progress.h"
#include "th11/render.h"
#include "th11/replay.h"
#include "th11/scenes/pause.h"
#include "th11/session.h"
#include "th11/settings.h"
#include "th11/sound.h"

#include "core/base/color.h"
#include "core/base/hook.h"
#include "core/base/memory.h"
#include "core/host/null.h"
#include "core/io/file.h"
#include "core/vfs.h"
#include "stg/replay_files.h"

#include <math.h>
#include <string.h>

static char *m_Directory;
static IMAGE m_Screen;
static ANM_BUILDER m_Builder;
static uint32_t m_RuntimeFlags;
static uint32_t m_StageFlags;
static uint32_t m_StateFlags;
static uint32_t m_GameFlags;
static PAUSE_MODE m_Mode;
static int32_t m_Frames;
static int32_t m_Audio;
static int32_t m_PauseCalls;
static int32_t m_AudioCalls;
static int32_t m_Exits;
static PAUSE_RESULT m_Result;
static int64_t m_Date;
static int32_t m_DateReads;
static bool m_InTick;
static bool m_PausedAtSeven;
static bool m_PausedAtTen;
static int32_t m_LateCalcs;
static CHAIN_ELEM m_Seven;
static CHAIN_ELEM m_Ten;
static CHAIN_ELEM m_Late;
static uint8_t m_Config[REPLAY_CONFIG_SIZE];
static PLAYER_MOVEMENT m_Movement;
static ANM_VM m_Primary;
static const SHOT_TYPE m_Shot = {
    .power_levels = 4,
    .power_unit = 100,
    .speed = 4,
    .speed_focused = 2,
};

static void M_SetPaused(const bool paused)
{
    m_PauseCalls++;
    if (paused) {
        m_GameFlags |= 0x10;
    } else {
        m_GameFlags &= ~0x10u;
    }
}

static void M_SetAudio(const int32_t audio)
{
    m_AudioCalls++;
    m_Audio = audio;
}

static void M_Exit(const PAUSE_RESULT result)
{
    m_Exits++;
    m_Result = result;
}

static void M_Continue(void)
{
    CHECK(Result_Ignore(Pause_Open(PAUSE_ENTRY_REPLAY_END)));
}

static void M_ClearFlags(const uint32_t flags)
{
    m_GameFlags &= ~flags;
}

static const PAUSE_GAME m_Game = {
    .runtime_flags = &m_RuntimeFlags,
    .stage_flags = &m_StageFlags,
    .state_flags = &m_StateFlags,
    .mode = &m_Mode,
    .frames = &m_Frames,
    .audio_state = &m_Audio,
    .set_paused = M_SetPaused,
    .set_audio_state = M_SetAudio,
    .exit = M_Exit,
};

static const REPLAY_GAME m_ReplayGame = {
    .flags = &m_GameFlags,
    .config = m_Config,
    .input_flags = &m_RuntimeFlags,
    .continue_menu = M_Continue,
};

static const FRAME_TIMING_GAME m_TimingGame = {
    .flags = &m_GameFlags,
    .clear_flags = M_ClearFlags,
};

static CHAIN_STATUS M_SampleAtSeven(void *const arg)
{
    m_PausedAtSeven = (m_GameFlags & 0x10) != 0;
    return CHAIN_CONTINUE;
}

// Stands in for the world gate at priority 10: stops the chain while game
// flag 0x10 is set.
static CHAIN_STATUS M_RunWorldGate(void *const arg)
{
    m_PausedAtTen = (m_GameFlags & 0x10) != 0;
    return m_PausedAtTen ? CHAIN_STOP : CHAIN_CONTINUE;
}

static CHAIN_STATUS M_CountAfterWorld(void *const arg)
{
    m_LateCalcs++;
    return CHAIN_CONTINUE;
}

static RESULT M_GameplayBegin(const SCENE from)
{
    return OK;
}

static const SCENE_STRATEGY m_Gameplay = { .begin = M_GameplayBegin };

static RESULT M_BeginScene(const SCENE scene, const SCENE from)
{
    if (scene == SCENE_PAUSE) {
        return SceneStrategy_Begin(&g_ScenePause, from);
    }
    if (scene == SCENE_GAME_OVER) {
        return SceneStrategy_Begin(&g_SceneGameOver, from);
    }
    return SceneStrategy_Begin(&m_Gameplay, from);
}

static const SCENE_EDGES m_Edges[SCENE_COUNT] = {
    [SCENE_GAMEPLAY] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_OPEN_PAUSE, .push = SCENE_PAUSE },
        { .on = SCENE_EVENT_OPEN_GAME_OVER, .push = SCENE_GAME_OVER }),
    [SCENE_PAUSE] =
        SCENE_EDGES_OF({ .on = SCENE_EVENT_RESUME_GAME, .pop = true }),
    [SCENE_GAME_OVER] =
        SCENE_EDGES_OF({ .on = SCENE_EVENT_RESUME_GAME, .pop = true }),
};

static const SCENE_FLOW m_Flow = {
    .edges = m_Edges,
    .scene_count = SCENE_COUNT,
    .first = SCENE_GAMEPLAY,
    .begin_scene = M_BeginScene,
    .end_scene = SceneStrategy_End,
};

static int64_t M_GetDate(void)
{
    CHECK(!m_InTick);
    m_DateReads++;
    return m_Date;
}

static void M_LatchPhysical(const uint32_t word)
{
    const BUTTONS_SAMPLE sample = Buttons_DecodeWord(word);
    Buttons_Latch(&sample);
    Buttons_Update();
}

static void M_Tick(const uint32_t word)
{
    Saves_ScanReplays();
    Sound_Reset();
    M_LatchPhysical(word);
    m_InTick = true;
    Gfx_BeginTick((GFX_COLOR) {});
    CHECK_EQ_INT(Chain_RunCalc(), CHAIN_RUN_CONTINUE);
    Chain_RunDraw();
    CHECK(Result_Ignore(Anm_FlushScreenCopies()));
    Gfx_EndTick();
    m_InTick = false;
}

static void M_Wait(const int32_t frames)
{
    for (int32_t i = 0; i < frames; i++) {
        M_Tick(0);
    }
}

static void M_Press(const uint32_t word)
{
    M_Tick(0);
    M_Tick(word);
}

static ANM_VM *M_Find(const int32_t slot, const int32_t script)
{
    for (int32_t layer = 0; layer <= ANM_LAYER_SECONDARY_FRONT; layer++) {
        for (ANM_VM *vm = Anm_GetLayer(layer); vm != nullptr;
             vm = vm->next_in_layer) {
            if (vm->script_file == slot && vm->script_index == script
                && !vm->removing) {
                return vm;
            }
        }
    }
    return nullptr;
}

static const ASCII_STRING *M_FindText(const char *const text)
{
    for (int32_t i = 0; i < g_AsciiText->string_count; i++) {
        if (strcmp(g_AsciiText->strings[i].text, text) == 0) {
            return &g_AsciiText->strings[i];
        }
    }
    return nullptr;
}

static int16_t M_GetEvent(const int32_t script)
{
    const ANM_VM *const vm = M_Find(GUI_SLOT, script);
    CHECK(vm != nullptr);
    return vm == nullptr ? 0 : vm->pending_interrupt;
}

static void M_WriteScript(
    ANM_BUILDER_ANM *const anm, const int32_t id, const uint32_t sprite,
    const int32_t child)
{
    const int32_t script = AnmBuilder_BeginScript(anm, id);
    AnmBuilder_Instr(anm, script, 3, 0, 0, &sprite, 1);
    if (child >= 0) {
        const uint32_t value = (uint32_t)child;
        AnmBuilder_Instr(anm, script, 90, 0, 0, &value, 1);
    }
    AnmBuilder_Instr(anm, script, 63, 0, 0, nullptr, 0);
    const uint32_t interrupt = 1;
    AnmBuilder_Instr(anm, script, 64, 0, 0, &interrupt, 1);
    AnmBuilder_Instr(anm, script, 1, 20, 0, nullptr, 0);
    AnmBuilder_End(anm, script);
}

static void M_WriteResources(void)
{
    Th11Loading_WriteFiles(m_Directory);
    AnmBuilder_Init(&m_Builder);
    ANM_BUILDER_ANM *const front = AnmBuilder_Add(&m_Builder, 16, 16, "@");
    AnmBuilder_AddSprite(front, 0, 0, 0, 8, 8);
    for (int32_t i = 0; i <= 104; i++) {
        M_WriteScript(front, i, 0, -1);
    }
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "front.anm");
    AnmBuilder_Init(&m_Builder);
    ANM_BUILDER_ANM *const text = AnmBuilder_Add(&m_Builder, 512, 512, "@");
    AnmBuilder_AddSprite(text, 0, 12.75f, 21.5f, 384, 448);
    for (int32_t i = 0; i <= 80; i++) {
        M_WriteScript(text, i, 0, i == 75 ? 79 : -1);
    }
    AnmBuilder_Add(&m_Builder, 640, 480, "@");
    ANM_BUILDER_ANM *const primary = AnmBuilder_Add(&m_Builder, 640, 480, "@R");
    AnmBuilder_AddSprite(primary, 1, 0, 0, 640, 480);
    M_WriteScript(primary, 81, 1, -1);
    ANM_BUILDER_ANM *const secondary =
        AnmBuilder_Add(&m_Builder, 640, 480, "@R");
    AnmBuilder_AddSprite(secondary, 2, 0, 0, 640, 480);
    M_WriteScript(secondary, 82, 2, -1);
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "text.anm");
}

static void M_Init(void)
{
    FakeHost_Reset();
    FakeHost_Edit()->get_date = M_GetDate;
    m_RuntimeFlags = 0;
    m_StageFlags = 0;
    m_StateFlags = PAUSE_STATE_ALLOWED;
    m_GameFlags = 0;
    m_Mode = PAUSE_MODE_LIVE;
    m_Frames = 30;
    m_Audio = 6;
    m_PauseCalls = 0;
    m_AudioCalls = 0;
    m_Exits = 0;
    m_Result = 0;
    m_Date = INT64_C(1700000000);
    m_DateReads = 0;
    m_InTick = false;
    m_LateCalcs = 0;
    m_PausedAtSeven = false;
    m_PausedAtTen = false;
    memset(m_Config, 0, sizeof(m_Config));
    memset(&m_Movement, 0, sizeof(m_Movement));
    memset(&m_Primary, 0, sizeof(m_Primary));
    Hook_Clear();
    Chain_Init();
    GameTime_Resume();
    Session_Reset();
    FrameTiming_Reset();
    CHECK(Result_Ignore(FrameTiming_SetGame(&m_TimingGame)));
    Settings_Reset();
    Saves_Load();
    Progress_Reset();
    Progress_Load();
    Sound_Reset();
    M_LatchPhysical(0);
    M_LatchPhysical(0);
    Anm_Init(&g_HeapAllocator);
    Render_Reset();
    CHECK(Result_Ignore(Render_Register()));
    CHECK(Result_Ignore(Anm_Load(0, "text.anm")));
    CHECK(Result_Ignore(Anm_Load(GUI_SLOT, "front.anm")));
    CHECK(Result_Ignore(Ascii_Register()));
    Ascii_Activate();
    Ascii_HideFrameRate(true);
    CHECK(Result_Ignore(SceneStrategy_InitAll(nullptr, 0)));
    Scene_Init(&m_Flow, &g_HeapAllocator);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    Chain_InitElem(&m_Seven, M_SampleAtSeven, nullptr);
    Chain_InitElem(&m_Ten, M_RunWorldGate, nullptr);
    Chain_InitElem(&m_Late, M_CountAfterWorld, nullptr);
    CHECK(Result_Ignore(Chain_AddCalc(&m_Seven, 7)));
    CHECK(Result_Ignore(Chain_AddCalc(&m_Ten, 10)));
    CHECK(Result_Ignore(Chain_AddCalc(&m_Late, 12)));
    CHECK(Result_Ignore(Pause_Register(&m_Game)));
    Pause_UpdateDates();
}

static void M_Setup(void)
{
    m_Directory = TestDir_Prepare("pause");
    M_WriteResources();
    const TH11_DATA_FILE version = { "th11_0100a.ver", "0100a" };
    Th11Data_WriteArchive(m_Directory, &version, 1);
    GfxRecorder_Start();
    m_Screen = Image_Create(640, 480, &g_HeapAllocator);
    GfxRecorder_SetScreen(&m_Screen);
    CHECK(Result_Ignore(Th11Data_Mount(m_Directory)));
    M_Init();
}

static void M_Teardown(void)
{
    Pause_Remove();
    Pause_Remove();
    Replay_Discard();
    Player_DestroyMovement(&m_Movement);
    Chain_Shutdown();
    Render_Shutdown();
    Anm_Shutdown();
    Saves_Free();
    ReplayFiles_Clear();
    SceneStrategy_End(SCENE_NONE);
    Th11Data_Unmount();
    GfxRecorder_Stop();
    Image_Free(&m_Screen);
    Mem_Free(m_Directory);
    m_Directory = nullptr;
    FakeHost_Edit()->get_date = g_NullHost.get_date;
    Hook_Clear();
}

static void M_Open(const PAUSE_ENTRY entry)
{
    CHECK(Result_Ignore(Pause_Open(entry)));
    M_Wait(12);
}

static void M_Record(void)
{
    CHECK(Result_Ignore(Anm_Load(PLAYER_ANM_SLOT, "front.anm")));
    Anm_StartScript(&m_Primary, PLAYER_ANM_SLOT, 0);
    CHECK(
        Result_Ignore(Player_CreateMovement(&m_Movement, &m_Shot, &m_Primary)));
    CHECK(Result_Ignore(
        Replay_Register(REPLAY_RECORD, nullptr, &m_ReplayGame, true)));
    CHECK(Result_Ignore(Replay_StartStage(&m_Movement, true)));
    Replay_SetPaused(false);
    M_Wait(2);
}

static void M_SetLastName(const char *const text)
{
    LAST_NAME name;
    memcpy(name.name, text, sizeof(name.name));
    Progress_SetLastName(&name);
}

static void M_FinishRecord(void)
{
    CHECK(M_FindText("            Score Ranking!!") != nullptr);
    M_SetLastName("        ");
    // A saved name that is not empty starts the cursor on END.
    M_Press(BUTTONS_MASK_ok);
}

static REPLAY_FILE *M_LoadSaved(const int32_t slot)
{
    const SAVED_REPLAY *const saved = Saves_GetSlot(slot);
    CHECK(saved != nullptr && saved->valid);
    if (saved == nullptr || !saved->valid) {
        return nullptr;
    }
    CHECK(Result_Ignore(Saves_Write()));
    READER reader;
    CHECK(Result_Ignore(
        Vfs_Open(Host_GetUserFiles(), saved->path, VFS_IN_MEMORY, &reader)));
    REPLAY_FILE *file = nullptr;
    CHECK(Result_Ignore(Replay_Load(&reader, &file)));
    Reader_Close(&reader);
    return file;
}

TEST(binding_validation_keeps_owner_and_cleanup_never_calls_game)
{
    M_Setup();
    PAUSE_GAME invalid = m_Game;
    invalid.frames = nullptr;
    CHECK(!Result_Ignore(Pause_Register(&invalid)));
    CHECK(!Result_Ignore(Pause_Register(nullptr)));
    CHECK(!Result_Ignore(Pause_Open((PAUSE_ENTRY)99)));
    CHECK(Result_Ignore(Pause_Open(PAUSE_ENTRY_NORMAL)));
    CHECK_EQ_INT(m_PauseCalls, 1);
    CHECK_EQ_INT(m_AudioCalls, 1);
    CHECK(!Result_Ignore(Pause_Open(PAUSE_ENTRY_NORMAL)));
    Pause_Remove();
    CHECK_EQ_INT(m_PauseCalls, 1);
    CHECK_EQ_INT(m_AudioCalls, 1);
    CHECK(!Scene_IsOpen(SCENE_PAUSE));
    CHECK(!Result_Ignore(Pause_Open(PAUSE_ENTRY_NORMAL)));
    const int32_t reads = m_DateReads;
    Pause_UpdateDates();
    CHECK_EQ_INT(m_DateReads, reads);
    CHECK(Result_Ignore(Pause_Register(&m_Game)));
    CHECK(Result_Ignore(Pause_Open(PAUSE_ENTRY_REPLAY_END)));
    CHECK_EQ_INT(g_SceneStack->depth, 2);
    Chain_Shutdown();
    CHECK(!Scene_IsOpen(SCENE_PAUSE));
    CHECK_EQ_INT(m_PauseCalls, 2);
    CHECK_EQ_INT(m_AudioCalls, 2);
    M_Teardown();
}

TEST(idle_gates_use_state_pointer_stage_flags_and_game_frames)
{
    M_Setup();
    m_Frames = 29;
    M_Press(BUTTONS_MASK_menu);
    CHECK(!Scene_IsOpen(SCENE_PAUSE));
    m_Frames = 30;
    m_StageFlags = PAUSE_STAGE_DEMO;
    M_Press(BUTTONS_MASK_menu);
    CHECK(!Scene_IsOpen(SCENE_PAUSE));
    m_StageFlags = 0;
    m_StateFlags = 0;
    M_Press(BUTTONS_MASK_menu);
    CHECK(!Scene_IsOpen(SCENE_PAUSE));
    PAUSE_GAME game = m_Game;
    game.state_flags = nullptr;
    CHECK(Result_Ignore(Pause_Register(&game)));
    m_StateFlags = PAUSE_STATE_ALLOWED;
    M_Press(BUTTONS_MASK_menu);
    CHECK(!Scene_IsOpen(SCENE_PAUSE));
    CHECK(Result_Ignore(Pause_Register(&m_Game)));
    M_Press(BUTTONS_MASK_menu);
    CHECK(Scene_IsOpen(SCENE_PAUSE));
    CHECK_EQ_INT(g_SceneStack->depth, 2);
    CHECK(!m_PausedAtSeven);
    CHECK(m_PausedAtTen);
    const int32_t late = m_LateCalcs;
    M_Wait(12);
    CHECK_EQ_INT(m_LateCalcs, late);
    M_Teardown();
}

TEST(runtime_auto_pause_enters_at_priority_nine_without_physical_key)
{
    M_Setup();
    m_RuntimeFlags = PAUSE_RUNTIME_AUTO_PAUSE;
    M_Tick(0);
    CHECK(Scene_IsOpen(SCENE_PAUSE));
    CHECK(!m_PausedAtSeven && m_PausedAtTen);
    CHECK_EQ_INT(m_LateCalcs, 0);
    CHECK_EQ_INT(m_PauseCalls, 1);
    M_Teardown();
}

TEST(
    normal_open_waits_eleven_calcs_and_resume_restores_audio_and_fractional_speed)
{
    M_Setup();
    GameTime_SlowDown(0.375f);
    CHECK(Result_Ignore(Pause_Open(PAUSE_ENTRY_NORMAL)));
    CHECK(GameTime_GetSpeed() == 1);
    CHECK_EQ_INT(m_Audio, 0);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_PAUSE);
    CHECK_EQ_INT(g_SoundEvents->commands[0].kind, SOUND_MUSIC_PAUSE);
    M_Wait(11);
    CHECK_EQ_INT(M_GetEvent(89), 0);
    M_Tick(0);
    CHECK_EQ_INT(M_GetEvent(89), 7);
    M_Press(BUTTONS_MASK_ok);
    M_Wait(11);
    CHECK(Scene_IsOpen(SCENE_PAUSE));
    M_Tick(0);
    CHECK(!Scene_IsOpen(SCENE_PAUSE));
    CHECK(GameTime_GetSpeed() == 0.375f);
    CHECK_EQ_INT(m_Audio, 6);
    CHECK_EQ_INT(m_GameFlags & 0x10, 0);
    CHECK(m_PausedAtSeven && !m_PausedAtTen);
    CHECK_EQ_INT(g_SoundEvents->commands[0].kind, SOUND_MUSIC_RESUME);
    CHECK_EQ_INT(m_Exits, 0);
    CHECK(M_Find(0, 75) != nullptr);
    M_Wait(24);
    CHECK(M_Find(0, 75) == nullptr);
    M_Teardown();
}

TEST(stage_six_music_boundary_uses_game_frames_on_pause_and_resume)
{
    M_Setup();
    Session_SetStage(STAGE_6);
    m_Frames = 299;
    CHECK(Result_Ignore(Pause_Open(PAUSE_ENTRY_NORMAL)));
    CHECK_EQ_INT(g_SoundEvents->command_count, 0);
    M_Wait(12);
    M_Press(BUTTONS_MASK_menu);
    m_Frames = 300;
    M_Wait(12);
    CHECK_EQ_INT(g_SoundEvents->commands[0].kind, SOUND_MUSIC_RESUME);
    CHECK(!Scene_IsOpen(SCENE_PAUSE));
    CHECK(Result_Ignore(Pause_Open(PAUSE_ENTRY_NORMAL)));
    CHECK_EQ_INT(g_SoundEvents->commands[1].kind, SOUND_MUSIC_PAUSE);
    M_Teardown();
}

TEST(replay_end_excludes_resume_save_and_escape_but_keeps_raw_retry)
{
    M_Setup();
    m_Mode = PAUSE_MODE_REPLAY;
    CHECK(Result_Ignore(Pause_Open(PAUSE_ENTRY_REPLAY_END)));
    CHECK_EQ_INT(g_SoundEvents->queue[0], -1);
    M_Wait(12);
    CHECK_EQ_INT(M_GetEvent(91), 8);
    M_Press(BUTTONS_MASK_menu);
    M_Wait(12);
    CHECK(Scene_IsOpen(SCENE_PAUSE));
    M_Press(BUTTONS_MASK_down);
    CHECK_EQ_INT(M_GetEvent(91), 10);
    M_Press(BUTTONS_MASK_down);
    CHECK_EQ_INT(M_GetEvent(91), 8);
    M_Press(BUTTONS_MASK_up);
    CHECK_EQ_INT(M_GetEvent(91), 10);
    m_RuntimeFlags = PAUSE_RUNTIME_DEMO_RETURN;
    M_Press(BUTTONS_MASK_ok);
    M_Wait(12);
    CHECK_EQ_INT(m_Exits, 1);
    CHECK_EQ_INT(m_Result, PAUSE_RESULT_REPLAY_RETRY);
    M_Teardown();
}

TEST(replay_normal_starts_resume_and_skips_save)
{
    M_Setup();
    m_Mode = PAUSE_MODE_REPLAY;
    M_Open(PAUSE_ENTRY_NORMAL);
    CHECK_EQ_INT(M_GetEvent(90), 7);
    M_Press(BUTTONS_MASK_down);
    CHECK_EQ_INT(M_GetEvent(90), 8);
    M_Press(BUTTONS_MASK_down);
    CHECK_EQ_INT(M_GetEvent(90), 10);
    M_Teardown();
}

TEST(simultaneous_ok_retry_quit_escape_keeps_statement_order)
{
    M_Setup();
    M_Open(PAUSE_ENTRY_NORMAL);
    M_Press(
        BUTTONS_MASK_ok | BUTTONS_MASK_retry | BUTTONS_MASK_quit
        | BUTTONS_MASK_menu);
    M_Wait(12);
    CHECK(!Scene_IsOpen(SCENE_PAUSE));
    CHECK_EQ_INT(m_Exits, 0);
    M_Teardown();
}

TEST(hotkey_quit_overrides_retry_and_guarded_title_honors_demo)
{
    M_Setup();
    M_Open(PAUSE_ENTRY_NORMAL);
    m_RuntimeFlags = PAUSE_RUNTIME_DEMO_RETURN;
    M_Press(BUTTONS_MASK_retry | BUTTONS_MASK_quit);
    M_Wait(12);
    CHECK_EQ_INT(m_Result, PAUSE_RESULT_DEMO_RETURN);
    CHECK_EQ_INT(m_Exits, 1);
    M_Teardown();
}

TEST(retry_hotkey_is_raw_even_in_demo)
{
    M_Setup();
    M_Open(PAUSE_ENTRY_NORMAL);
    m_RuntimeFlags = PAUSE_RUNTIME_DEMO_RETURN;
    M_Press(BUTTONS_MASK_retry);
    M_Wait(12);
    CHECK_EQ_INT(m_Result, PAUSE_RESULT_RETRY);
    M_Teardown();
}

TEST(exit_confirmation_starts_no_waits_thirty_and_can_return_to_menu)
{
    M_Setup();
    M_Open(PAUSE_ENTRY_NORMAL);
    M_Press(BUTTONS_MASK_down);
    M_Press(BUTTONS_MASK_ok);
    M_Wait(19);
    M_Tick(BUTTONS_MASK_ok);
    M_Wait(10);
    CHECK_EQ_INT(M_GetEvent(89), 16);
    M_Press(BUTTONS_MASK_ok);
    M_Wait(20);
    CHECK_EQ_INT(M_GetEvent(89), 8);
    CHECK_EQ_INT(m_Exits, 0);
    M_Press(BUTTONS_MASK_ok);
    M_Wait(30);
    M_Press(BUTTONS_MASK_up);
    CHECK_EQ_INT(M_GetEvent(89), 15);
    M_Press(BUTTONS_MASK_ok);
    M_Wait(20);
    M_Wait(12);
    CHECK_EQ_INT(m_Result, PAUSE_RESULT_TITLE);
    M_Teardown();
}

TEST(confirm_escape_resumes_even_when_retry_was_selected)
{
    M_Setup();
    M_Open(PAUSE_ENTRY_NORMAL);
    M_Press(BUTTONS_MASK_up);
    M_Press(BUTTONS_MASK_ok);
    M_Wait(30);
    M_Press(BUTTONS_MASK_menu);
    M_Wait(12);
    CHECK(!Scene_IsOpen(SCENE_PAUSE));
    CHECK_EQ_INT(m_Exits, 0);
    M_Teardown();
}

TEST(mode_one_game_over_and_clear_shortcut_emit_immediately_without_resources)
{
    M_Setup();
    Anm_Free(GUI_SLOT);
    m_Mode = PAUSE_MODE_REPLAY;
    CHECK(Result_Ignore(Pause_Open(PAUSE_ENTRY_GAME_OVER)));
    CHECK_EQ_INT(m_Result, PAUSE_RESULT_TITLE);
    m_RuntimeFlags = PAUSE_RUNTIME_DEMO_RETURN;
    CHECK(Result_Ignore(Pause_Open(PAUSE_ENTRY_STAGE_CLEAR)));
    CHECK_EQ_INT(m_Result, PAUSE_RESULT_DEMO_RETURN);
    CHECK_EQ_INT(m_Exits, 2);
    CHECK_EQ_INT(m_PauseCalls, 0);
    CHECK_EQ_INT(g_SceneStack->depth, 1);
    M_Teardown();
}

TEST(gui_hooks_use_replay_end_and_stage_clear_entries_and_unsubscribe)
{
    M_Setup();
    Hook_Call(GUI_EVENT_CONTINUE, nullptr);
    M_Wait(12);
    CHECK(Scene_IsOpen(SCENE_PAUSE));
    CHECK_EQ_INT(M_GetEvent(91), 8);
    Pause_Remove();
    CHECK(Result_Ignore(Pause_Register(&m_Game)));
    m_GameFlags = 0;
    Hook_Call(GUI_EVENT_CLEAR_MENU, nullptr);
    CHECK(Scene_IsOpen(SCENE_GAME_OVER));
    CHECK_EQ_INT(m_Audio, 1);
    CHECK(g_Progress->settings.bgm_heard[17]);
    CHECK_EQ_STR(g_SoundEvents->commands[0].path, "bgm/th10_17.wav");
    Pause_Remove();
    Hook_Call(GUI_EVENT_CLEAR_MENU, nullptr);
    CHECK(!Scene_IsOpen(SCENE_GAME_OVER));
    M_Teardown();
}

TEST(continue_ranking_commits_hud_tie_insertion_name_and_cached_date)
{
    M_Setup();
    const HIGH_SCORE *const old = Progress_GetRecord(0, 0)->high_scores[1];
    const int32_t score = old[0].score;
    const uint8_t reserved = old[0].reserved;
    SESSION session = *g_Session;
    session.score.value = score;
    session.score.high = score - 1;
    session.score.high_continues = 5;
    session.score.raised = false;
    session.player.continues = 3;
    session.run.stage = STAGE_3;
    Session_Restore(&session);
    M_SetLastName("Native  ");
    Pause_UpdateDates();
    const int64_t sampled = m_Date;
    m_Date += 86400;
    M_Open(PAUSE_ENTRY_GAME_OVER);
    CHECK_EQ_INT(g_Gui->displayed_score, score);
    CHECK_EQ_INT(g_Session->score.high, score);
    CHECK_EQ_INT(g_Session->score.high_continues, 5);
    CHECK(!g_Session->score.raised);
    const HIGH_SCORE *const row = Progress_GetRecord(0, 0)->high_scores[1];
    CHECK_EQ_INT(row[0].score, score);
    CHECK_EQ_INT(row[0].date, sampled);
    CHECK_EQ_INT(row[0].stage, STAGE_3);
    CHECK_EQ_INT(row[0].continues, 3);
    CHECK_EQ_INT(row[0].reserved, reserved);
    CHECK(isnan(row[0].slowdown));
    M_Wait(10);
    const ASCII_STRING *const name = M_FindText("Native  ");
    CHECK(name != nullptr);
    if (name != nullptr) {
        CHECK_EQ_INT(name->pos.x, 75);
        CHECK_EQ_INT(name->pos.y, 96);
        CHECK(name->shadow);
    }
    M_Press(BUTTONS_MASK_ok);
    CHECK_EQ_STR((const char *)row[0].name, "Native  ");
    CHECK_EQ_STR((const char *)g_Progress->settings.last_name, "Native  ");
    CHECK_EQ_INT(m_DateReads, 2);
    M_Tick(0);
    CHECK_EQ_INT(M_GetEvent(98), 0);
    M_Press(BUTTONS_MASK_ok);
    M_Wait(11);
    CHECK_EQ_INT(m_Exits, 0);
    M_Tick(0);
    CHECK_EQ_INT(m_Result, PAUSE_RESULT_CONTINUE);
    CHECK_EQ_INT(m_Exits, 1);
    CHECK_EQ_INT(g_Session->player.continues, 3);
    M_Teardown();
}

TEST(practice_clear_records_best_and_uses_three_row_game_over_menu)
{
    M_Setup();
    m_StageFlags = 0x10;
    Session_SetStage(STAGE_4);
    Session_AddScore(123456);
    GameTime_SlowDown(0.25f);
    M_Open(PAUSE_ENTRY_GAME_OVER);
    M_Tick(0);
    CHECK(M_Find(GUI_SLOT, 104) != nullptr);
    CHECK_EQ_INT(Progress_GetRecord(0, 0)->practice[1][3].score, 123456);
    CHECK_EQ_INT(g_Gui->displayed_score, 123456);
    M_Press(BUTTONS_MASK_up);
    CHECK_EQ_INT(M_GetEvent(104), 9);
    M_Press(BUTTONS_MASK_cancel);
    CHECK_EQ_INT(M_GetEvent(104), 7);
    M_Press(BUTTONS_MASK_up);
    M_Press(BUTTONS_MASK_ok);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_OK);
    CHECK_EQ_INT(g_SoundEvents->pan_counts[0], 2);
    M_Wait(12);
    CHECK_EQ_INT(m_Result, PAUSE_RESULT_RETRY);
    CHECK(GameTime_GetSpeed() == 0.25f);
    CHECK_EQ_INT(m_Audio, 1);
    CHECK_EQ_INT(m_GameFlags & 0x10, 0x10);
    M_Teardown();
}

TEST(unqualified_game_over_retains_continue_menu_and_cancel_target)
{
    M_Setup();
    SESSION session = *g_Session;
    session.score.value = -1;
    Session_Restore(&session);
    M_Open(PAUSE_ENTRY_STAGE_CLEAR);
    M_Tick(0);
    CHECK(M_Find(GUI_SLOT, 98) != nullptr);
    M_Press(BUTTONS_MASK_cancel);
    CHECK_EQ_INT(M_GetEvent(98), 8);
    M_Press(BUTTONS_MASK_ok);
    M_Wait(12);
    CHECK_EQ_INT(m_Result, PAUSE_RESULT_TITLE);
    M_Teardown();
}

TEST(game_over_record_finish_uses_three_choices_and_title_guard)
{
    M_Setup();
    Session_AddScore(999999999);
    M_SetLastName("Over    ");
    M_Open(PAUSE_ENTRY_STAGE_CLEAR);
    M_Wait(10);
    M_FinishRecord();
    M_Tick(0);
    CHECK(M_Find(GUI_SLOT, 103) != nullptr);
    m_RuntimeFlags = PAUSE_RUNTIME_DEMO_RETURN;
    M_Press(BUTTONS_MASK_ok);
    M_Wait(12);
    CHECK_EQ_INT(m_Result, PAUSE_RESULT_DEMO_RETURN);
    M_Teardown();
}

static void M_OpenPauseSlots(void)
{
    M_Open(PAUSE_ENTRY_NORMAL);
    M_Press(BUTTONS_MASK_down);
    M_Press(BUTTONS_MASK_down);
    M_Press(BUTTONS_MASK_ok);
    M_Wait(30);
    M_Press(BUTTONS_MASK_up);
    M_Press(BUTTONS_MASK_ok);
    M_Wait(20);
    M_Wait(10);
    CHECK(M_FindText("No.01 -------- --/--/-- ------- - St-") != nullptr);
}

static int32_t M_CountSentinels(const REPLAY_FILE *const file)
{
    int32_t count = 0;
    if (file != nullptr) {
        const REPLAY_STAGE *const stage = &file->stages[STAGE_1];
        for (int32_t i = 0; i < stage->input_count; i++) {
            const uint8_t *const input = &stage->inputs[i * REPLAY_INPUT_SIZE];
            if (input[0] == 255 && input[1] == 255 && input[2] == 255
                && input[3] == 255 && input[4] == 255 && input[5] == 255) {
                count++;
            }
        }
    }
    return count;
}

TEST(pause_save_uses_real_recording_cached_date_single_sentinel_and_overwrite)
{
    M_Setup();
    M_Record();
    M_SetLastName("Replay  ");
    const int32_t before = g_Replay->frame;
    M_OpenPauseSlots();
    CHECK_EQ_INT(g_Replay->frame, before);
    const ASCII_STRING *const slot =
        M_FindText("No.01 -------- --/--/-- ------- - St-");
    CHECK(slot != nullptr);
    if (slot != nullptr) {
        CHECK_EQ_INT(slot->pos.x, 48);
        CHECK_EQ_INT(slot->pos.y, 64);
        CHECK_EQ_INT(slot->color, 0xffffff00);
    }
    const int64_t sampled = m_Date;
    m_Date += 86400;
    M_Press(BUTTONS_MASK_ok);
    CHECK_EQ_INT(g_Replay->date, sampled);
    CHECK_EQ_INT(g_Replay->last_stage, STAGE_1);
    const ASCII_STRING *const name = M_FindText("Replay  ");
    CHECK(name != nullptr);
    if (name != nullptr) {
        CHECK_EQ_INT(name->pos.x, 102);
        CHECK_EQ_INT(name->pos.y, 80);
        CHECK(name->shadow);
    }
    CHECK(M_FindText("_") != nullptr);
    M_Press(BUTTONS_MASK_ok);
    CHECK(!g_Replay->saved);
    M_Wait(10);
    M_Press(BUTTONS_MASK_ok | BUTTONS_MASK_cancel);
    CHECK(g_Replay->saved);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_EXTEND);
    CHECK_EQ_INT(g_SoundEvents->queue[1], -1);
    REPLAY_FILE *first = M_LoadSaved(0);
    CHECK(first != nullptr);
    int32_t first_count = 0;
    if (first != nullptr) {
        CHECK_EQ_STR(first->name, "Replay  ");
        CHECK_EQ_INT(first->date, sampled);
        CHECK_EQ_INT(first->last_stage, STAGE_1);
        CHECK_EQ_INT(M_CountSentinels(first), 1);
        first_count = first->stages[STAGE_1].input_count;
    }
    Replay_Free(first);
    M_Wait(10);
    M_SetLastName("Changed ");
    M_Press(BUTTONS_MASK_ok);
    M_Wait(10);
    M_Press(BUTTONS_MASK_ok);
    REPLAY_FILE *second = M_LoadSaved(0);
    if (second != nullptr) {
        CHECK_EQ_STR(second->name, "Changed ");
        CHECK_EQ_INT(M_CountSentinels(second), 1);
        CHECK_EQ_INT(second->stages[STAGE_1].input_count, first_count);
    }
    Replay_Free(second);
    CHECK_EQ_STR(Saves_GetSlot(0)->display_name, "Changed ");
    Saves_RequestReplayScan();
    CHECK(!Saves_AreReplaysReady());
    Saves_ScanReplays();
    CHECK(Saves_AreReplaysReady());
    CHECK_EQ_STR(Saves_GetSlot(0)->display_name, "Changed ");
    CHECK_EQ_INT(m_DateReads, 1);
    M_Teardown();
}

TEST(pause_slot_cancel_closes_to_title_and_name_cancel_waits_ten_frames)
{
    M_Setup();
    M_Record();
    M_SetLastName("        ");
    M_OpenPauseSlots();
    M_Press(BUTTONS_MASK_ok);
    M_Press(BUTTONS_MASK_cancel);
    CHECK_EQ_INT(g_SoundEvents->queue[0], -1);
    M_Wait(10);
    M_Press(BUTTONS_MASK_cancel);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_CANCEL);
    M_Wait(10);
    M_Press(BUTTONS_MASK_cancel);
    M_Wait(12);
    CHECK_EQ_INT(m_Result, PAUSE_RESULT_TITLE);
    CHECK(!g_Replay->saved);
    M_Teardown();
}

TEST(
    pause_editor_back_returns_before_simultaneous_cancel_and_ends_on_eighth_cell)
{
    M_Setup();
    M_Record();
    M_SetLastName("ABCDEFG ");
    M_OpenPauseSlots();
    M_Press(BUTTONS_MASK_ok);
    M_Wait(10);
    // END90 -> BACK89; OK erases one byte and returns before cancel can erase
    // twice.
    M_Press(BUTTONS_MASK_left);
    M_Press(BUTTONS_MASK_ok | BUTTONS_MASK_cancel);
    CHECK(M_FindText("ABCDEF  ") != nullptr);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_CANCEL);
    CHECK_EQ_INT(g_SoundEvents->queue[1], -1);
    M_Press(BUTTONS_MASK_right);
    // END90 -> M12 by Down13; Right wraps the row back to A0.
    M_Press(BUTTONS_MASK_down);
    M_Press(BUTTONS_MASK_right);
    M_Press(BUTTONS_MASK_ok);
    M_Press(BUTTONS_MASK_ok);
    CHECK(M_FindText("ABCDEFAA") != nullptr);
    M_Press(BUTTONS_MASK_ok);
    CHECK(g_Replay->saved);
    M_Teardown();
}

static void M_OpenResultSlots(const bool game_over)
{
    M_SetLastName("Result  ");
    Session_AddScore(999999999);
    M_Open(game_over ? PAUSE_ENTRY_STAGE_CLEAR : PAUSE_ENTRY_GAME_OVER);
    M_Wait(10);
    M_Press(BUTTONS_MASK_ok);
    M_Press(BUTTONS_MASK_down);
    if (!game_over) {
        M_Press(BUTTONS_MASK_down);
    }
    M_Press(BUTTONS_MASK_ok);
    M_Wait(10);
}

TEST(continue_save_has_no_sentinel_and_slot_cancel_restores_four_rows)
{
    M_Setup();
    M_Record();
    M_OpenResultSlots(false);
    M_Press(BUTTONS_MASK_ok);
    M_Wait(10);
    M_Press(BUTTONS_MASK_ok);
    REPLAY_FILE *const file = M_LoadSaved(0);
    if (file != nullptr) {
        CHECK_EQ_INT(M_CountSentinels(file), 0);
    }
    Replay_Free(file);
    M_Wait(10);
    M_Press(BUTTONS_MASK_cancel);
    CHECK_EQ_INT(M_GetEvent(98), 9);
    M_Press(BUTTONS_MASK_down);
    CHECK_EQ_INT(M_GetEvent(98), 10);
    M_Press(BUTTONS_MASK_ok);
    M_Wait(12);
    CHECK_EQ_INT(m_Result, PAUSE_RESULT_RETRY);
    M_Teardown();
}

TEST(game_over_save_has_no_sentinel_and_slot_cancel_restores_three_rows)
{
    M_Setup();
    M_Record();
    M_OpenResultSlots(true);
    M_Press(BUTTONS_MASK_ok);
    M_Wait(10);
    M_Press(BUTTONS_MASK_ok);
    REPLAY_FILE *const file = M_LoadSaved(0);
    if (file != nullptr) {
        CHECK_EQ_INT(M_CountSentinels(file), 0);
    }
    Replay_Free(file);
    M_Wait(10);
    M_Press(BUTTONS_MASK_cancel);
    CHECK_EQ_INT(M_GetEvent(103), 8);
    M_Press(BUTTONS_MASK_down);
    CHECK_EQ_INT(M_GetEvent(103), 9);
    M_Press(BUTTONS_MASK_ok);
    M_Wait(12);
    CHECK_EQ_INT(m_Result, PAUSE_RESULT_RETRY);
    M_Teardown();
}

TEST(raw_cp932_name_is_preserved_in_ranking_and_last_name)
{
    M_Setup();
    const LAST_NAME name = { { 0x82, 0xa0, 'X', ' ', ' ', ' ', ' ', ' ', 0 } };
    Progress_SetLastName(&name);
    Session_AddScore(999999999);
    M_Open(PAUSE_ENTRY_GAME_OVER);
    M_Wait(10);
    CHECK(M_FindText((const char *)name.name) != nullptr);
    M_Press(BUTTONS_MASK_ok);
    CHECK(
        memcmp(
            Progress_GetRecord(0, 0)->high_scores[1][0].name, name.name,
            sizeof(name.name))
        == 0);
    CHECK(
        memcmp(g_Progress->settings.last_name, name.name, sizeof(name.name))
        == 0);
    M_Teardown();
}

TEST(pause_capture_uses_sprite_texture_xywh_and_draw_sets_next_frame_tint)
{
    M_Setup();
    for (int32_t y = 0; y < 480; y++) {
        for (int32_t x = 0; x < 640; x++) {
            uint8_t *const pixel =
                m_Screen.pixels + ((size_t)y * 640 + (size_t)x) * 4;
            pixel[0] = (uint8_t)x;
            pixel[1] = (uint8_t)y;
            pixel[2] = 37;
            pixel[3] = 255;
        }
    }
    GfxRecorder_SetScreen(&m_Screen);
    CHECK(Result_Ignore(Pause_Open(PAUSE_ENTRY_NORMAL)));
    CHECK(Anm_HasScreenCopy());
    M_Tick(0);
    CHECK(!Anm_HasScreenCopy());
    const ANM_VM *const backdrop = M_Find(0, 75);
    CHECK(backdrop != nullptr);
    if (backdrop != nullptr) {
        const ANM_SPRITE *const sprite = backdrop->sprite_data;
        const uint8_t *const pixels =
            GfxRecorder_TexturePixels(Anm_GetTexture(sprite->texture));
        CHECK(pixels != nullptr);
        if (pixels != nullptr) {
            const size_t first = ((size_t)21 * 512 + 12) * 4;
            const size_t last = ((size_t)468 * 512 + 395) * 4;
            CHECK_EQ_INT(pixels[first], 32);
            CHECK_EQ_INT(pixels[first + 1], 16);
            CHECK_EQ_INT(pixels[last], (uint8_t)415);
            CHECK_EQ_INT(pixels[last + 1], (uint8_t)463);
        }
    }
    ANM_VM *const tint = M_Find(0, 79);
    CHECK(tint != nullptr);
    if (tint != nullptr) {
        tint->color = COLOR_ARGB(0x12, 0x34, 0x56, 0x78);
    }
    M_Tick(0);
    M_Tick(0);
    bool found = false;
    for (int32_t i = 0; i < GfxRecorder_QuadCount(); i++) {
        const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(i);
        if (quad->target == nullptr && quad->vertices[0].color.red == 0x34
            && quad->vertices[0].color.green == 0x56
            && quad->vertices[0].color.blue == 0x78
            && quad->vertices[0].color.alpha == 0xff) {
            found = true;
        }
    }
    CHECK(found);
    M_Teardown();
}

TEST(draw_restores_ascii_font_shadow_and_grid_positions_during_input_wait)
{
    M_Setup();
    M_Record();
    M_SetLastName("Draw    ");
    M_OpenPauseSlots();
    Ascii_SetFont(ASCII_FONT_SMALL);
    M_Press(BUTTONS_MASK_ok);
    CHECK_EQ_INT(g_AsciiText->font, ASCII_FONT_SMALL);
    CHECK(!g_AsciiText->shadow);
    const ASCII_STRING *const a = M_FindText("A");
    CHECK(a != nullptr);
    if (a != nullptr) {
        CHECK_EQ_INT(a->pos.x, 112);
        CHECK_EQ_INT(a->pos.y, 320);
        CHECK(a->shadow);
        CHECK_EQ_INT(a->font, ASCII_FONT_NORMAL);
    }
    M_Wait(10);
    const ASCII_STRING *const name = M_FindText("Draw    ");
    CHECK(name != nullptr);
    if (name != nullptr) {
        CHECK_EQ_INT(name->pos.x, 102);
        CHECK_EQ_INT(name->pos.y, 224);
    }
    M_Teardown();
}

TEST(shared_name_primitives_wrap_overwrite_erase_and_preserve_font_shadow)
{
    MENU_NAME name;
    MENU_CURSOR keyboard = {};
    MenuName_Set(&name, &keyboard, (const uint8_t *)"ABCDEFG ");
    CHECK_EQ_INT(name.cursor, 7);
    CHECK_EQ_INT(keyboard.selection, MENU_NAME_END);
    MenuCursor_Select(&keyboard, 0);
    MenuName_Type(&name, &keyboard);
    CHECK_EQ_STR((const char *)name.name, "ABCDEFGA");
    CHECK_EQ_INT(keyboard.selection, MENU_NAME_END);
    MenuCursor_Select(&keyboard, 1);
    MenuName_Type(&name, &keyboard);
    CHECK_EQ_STR((const char *)name.name, "ABCDEFGB");
    MenuName_Erase(&name);
    CHECK_EQ_INT(name.cursor, 7);
    CHECK_EQ_STR((const char *)name.name, "ABCDEFG ");
    M_LatchPhysical(0);
    M_LatchPhysical(0);
    MenuCursor_Select(&keyboard, 0);
    M_LatchPhysical(BUTTONS_MASK_left);
    CHECK(MenuName_Move(&keyboard));
    CHECK_EQ_INT(keyboard.selection, 12);
    M_LatchPhysical(BUTTONS_MASK_right);
    CHECK(MenuName_Move(&keyboard));
    CHECK_EQ_INT(keyboard.selection, 0);
}

TEST(retail_text_front_ascii_assets_capture_tint_and_draw_ranking)
{
    CHECK(Result_Ignore(Th11Data_MountRetail()));
    GfxRecorder_Start();
    m_Screen = Image_Create(640, 480, &g_HeapAllocator);
    for (int32_t y = 0; y < 480; y++) {
        for (int32_t x = 0; x < 640; x++) {
            uint8_t *const pixel =
                m_Screen.pixels + ((size_t)y * 640 + (size_t)x) * 4;
            pixel[0] = (uint8_t)x;
            pixel[1] = (uint8_t)y;
            pixel[2] = 37;
            pixel[3] = 255;
        }
    }
    GfxRecorder_SetScreen(&m_Screen);
    m_Directory = nullptr;
    M_Init();
    Session_AddScore(999999999);
    M_SetLastName("Asset   ");
    CHECK(Result_Ignore(Pause_Open(PAUSE_ENTRY_GAME_OVER)));
    CHECK(Anm_HasScreenCopy());
    M_Tick(0);
    CHECK(GfxRecorder_ReadCount() > 0);
    const ANM_VM *const backdrop = M_Find(0, 75);
    CHECK(backdrop != nullptr);
    ANM_VM *const tint = M_Find(0, 79);
    CHECK(tint != nullptr);
    const uint32_t color =
        tint != nullptr ? tint->color | 0xff000000u : 0xffffffff;
    if (backdrop != nullptr && backdrop->sprite_data != nullptr) {
        const ANM_SPRITE *const sprite = backdrop->sprite_data;
        const IMAGE *const image =
            GfxRecorder_TextureImage(Anm_GetTexture(sprite->texture));
        CHECK(image != nullptr);
        if (image != nullptr) {
            const size_t index =
                ((size_t)(int32_t)sprite->y0 * (size_t)image->width
                 + (size_t)(int32_t)sprite->x0)
                * 4;
            CHECK_EQ_INT(
                Anm_GetTextureDepth(sprite->texture), IMAGE_DEPTH_R5G6B5);
            // Sample the source texel center, then expand the RGB565 channels.
            const uint8_t x =
                (uint8_t)(32 + 384 / (2 * (int32_t)sprite->width));
            const uint8_t y =
                (uint8_t)(16 + 448 / (2 * (int32_t)sprite->height));
            const uint8_t red = x >> 3;
            const uint8_t green = y >> 2;
            CHECK_EQ_INT(image->pixels[index], (red << 3) | (red >> 2));
            CHECK_EQ_INT(image->pixels[index + 1], (green << 2) | (green >> 4));
        }
    }
    M_Tick(0);
    bool found_tint = false;
    for (int32_t i = 0; i < GfxRecorder_QuadCount(); i++) {
        const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(i);
        const GFX_COLOR actual = quad->vertices[0].color;
        const uint32_t packed = (uint32_t)actual.alpha << 24
            | (uint32_t)actual.red << 16 | (uint32_t)actual.green << 8
            | actual.blue;
        if (quad->target == nullptr
            && quad->texture == Anm_GetTexture(ANM_SLOT_TEXTURE(0, 2))
            && packed == color) {
            found_tint = true;
        }
    }
    CHECK(found_tint);
    M_Wait(21);
    CHECK(M_FindText("            Score Ranking!!") != nullptr);
    CHECK(M_FindText("Asset   ") != nullptr);
    CHECK(M_FindText("A") != nullptr);
    CHECK(GfxRecorder_QuadCount() > 91);
    M_Press(BUTTONS_MASK_ok);
    M_Wait(2);
    CHECK(M_Find(GUI_SLOT, 98) != nullptr);
    M_Teardown();
}

TEST(normal_confirmed_retry_keeps_raw_result_and_does_not_change_session)
{
    M_Setup();
    SESSION session = *g_Session;
    session.player.continues = 4;
    session.run.initial_stage = STAGE_1;
    session.run.stage = STAGE_5;
    Session_Restore(&session);
    M_Open(PAUSE_ENTRY_NORMAL);
    M_Press(BUTTONS_MASK_up);
    M_Press(BUTTONS_MASK_ok);
    M_Wait(30);
    M_Press(BUTTONS_MASK_up);
    M_Press(BUTTONS_MASK_ok);
    M_Wait(20);
    M_Wait(12);
    CHECK_EQ_INT(m_Result, PAUSE_RESULT_RETRY);
    CHECK_EQ_INT(g_Session->player.continues, 4);
    CHECK_EQ_INT(g_Session->run.stage, STAGE_5);
    M_Teardown();
}

static CHAIN_STATUS M_OpenBeforePause(void *const arg)
{
    CHECK(Result_Ignore(Pause_Open(PAUSE_ENTRY_REPLAY_END)));
    return CHAIN_REMOVE;
}

TEST(external_entry_before_priority_nine_runs_its_opening_clock_in_that_calc)
{
    M_Setup();
    CHAIN_ELEM opener;
    Chain_InitElem(&opener, M_OpenBeforePause, nullptr);
    CHECK(Result_Ignore(Chain_AddCalc(&opener, 7)));
    M_Tick(0);
    CHECK(Scene_IsOpen(SCENE_PAUSE));
    CHECK(m_PausedAtTen);
    M_Wait(10);
    CHECK_EQ_INT(M_GetEvent(91), 0);
    M_Tick(0);
    CHECK_EQ_INT(M_GetEvent(91), 8);
    M_Teardown();
}

TEST(editor_empty_back_is_silent_and_returns_before_simultaneous_cancel)
{
    M_Setup();
    M_Record();
    M_SetLastName("        ");
    M_OpenPauseSlots();
    M_Press(BUTTONS_MASK_ok);
    M_Wait(10);
    // A0 -> final row78 -> END90 -> BACK89.
    M_Press(BUTTONS_MASK_up);
    M_Press(BUTTONS_MASK_left);
    M_Press(BUTTONS_MASK_left);
    CHECK(M_FindText("        ") != nullptr);
    M_Press(BUTTONS_MASK_ok | BUTTONS_MASK_cancel);
    CHECK_EQ_INT(g_SoundEvents->queue[0], -1);
    CHECK(M_FindText("        ") != nullptr);
    CHECK(!g_Replay->saved);
    M_Teardown();
}

TEST(replay_scan_is_requested_on_open_and_not_on_register)
{
    M_Setup();
    Saves_RequestReplayScan();
    Saves_ScanReplays();
    CHECK(Saves_AreReplaysReady());
    CHECK(Result_Ignore(Pause_Register(&m_Game)));
    CHECK(Saves_AreReplaysReady());
    CHECK(Result_Ignore(Pause_Open(PAUSE_ENTRY_NORMAL)));
    CHECK(!Saves_AreReplaysReady());
    Saves_ScanReplays();
    CHECK(Saves_AreReplaysReady());
    PAUSE_GAME invalid = m_Game;
    invalid.exit = nullptr;
    CHECK(!Result_Ignore(Pause_Register(&invalid)));
    CHECK(Scene_IsOpen(SCENE_PAUSE));
    CHECK_EQ_INT(m_PauseCalls, 1);
    CHECK(Result_Ignore(Pause_Register(&m_Game)));
    CHECK(!Scene_IsOpen(SCENE_PAUSE));
    CHECK_EQ_INT(m_PauseCalls, 1);
    M_Teardown();
}
