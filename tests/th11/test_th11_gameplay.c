#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th11/fakes/fake.h"
#include "tests/th11/th11_data.h"
#include "tests/th11/th11_loading.h"
#include "th11/anm.h"
#include "th11/ascii.h"
#include "th11/bomb.h"
#include "th11/buttons.h"
#include "th11/chain.h"
#include "th11/enemy/pool.h"
#include "th11/gui/state.h"
#include "th11/player/character.h"
#include "th11/player/shot_type.h"
#include "th11/render.h"
#include "th11/replay.h"
#include "th11/scene.h"
#include "th11/scene_strategy.h"
#include "th11/scenes/gameplay.h"
#include "th11/scenes/pause.h"
#include "th11/session.h"
#include "th11/sound.h"
#include "th11/spell_card.h"

#include "core/base/color.h"
#include "core/base/hook.h"
#include "core/base/memory.h"
#include "core/io/writer.h"
#include "stg/replay_files.h"

#include <string.h>

#define M_REGISTER_LOG                                                         \
    "player player.game stage.load stage gui bullets items lasers popups "     \
    "enemies bomb spell pause hint "
#define M_FIRST_CALC_LOG "player.start enemies.main gui.start "
#define M_REMOVE_LOG                                                           \
    "~hint ~pause ~spell ~bomb ~enemies ~popups ~lasers ~items ~bullets ~gui " \
    "~stage ~player "

// Names the calc on which a demo ends by itself.
#define M_DEMO_END_CALC 3600

static const TH11_DATA_FILE m_Version = { "th11_0100a.ver", "0100a" };
static bool m_InGameplay;
static char *m_Directory;
// Points to the scene's calc count, which the pause menu reads.
static const int32_t *m_Frames;
// Lend the fake player's movement what a recording needs of it.
static SHOT_TYPE m_Shot;
static ANM_VM m_Primary;

static RESULT M_BeginScene(const SCENE scene, const SCENE from)
{
    if (scene != SCENE_GAMEPLAY) {
        return OK;
    }
    const RESULT result = SceneStrategy_Begin(&g_SceneGameplay, from);
    m_InGameplay = IS_OK(result);
    return result;
}

static void M_EndScene(const SCENE next)
{
    if (m_InGameplay) {
        SceneStrategy_End(next);
        m_InGameplay = false;
    }
}

static const SCENE_EDGES m_Edges[SCENE_COUNT] = {
    [SCENE_TITLE] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_START, .switch_to = SCENE_GAMEPLAY }),
    [SCENE_GAMEPLAY] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_RETRY, .switch_to = SCENE_GAMEPLAY },
        { .on = SCENE_EVENT_NEXT_STAGE, .switch_to = SCENE_GAMEPLAY },
        { .on = SCENE_EVENT_OPEN_ENDING, .switch_to = SCENE_ENDING },
        { .on = SCENE_EVENT_DONE, .switch_to = SCENE_TITLE }),
};

static const SCENE_FLOW m_Flow = {
    .edges = m_Edges,
    .scene_count = SCENE_COUNT,
    .first = SCENE_TITLE,
    .begin_scene = M_BeginScene,
    .end_scene = M_EndScene,
};

static void M_Shutdown(void)
{
    Replay_Discard();
    ReplayFiles_Clear();
    fake_PlayerState.movement.shot_type = nullptr;
    fake_PlayerState.movement.primary = nullptr;
    Chain_Shutdown();
    Anm_Shutdown();
    if (m_Directory != nullptr) {
        Th11Data_Unmount();
        GfxRecorder_Stop();
        Mem_Free(m_Directory);
        m_Directory = nullptr;
    }
}

static void M_Setup(void)
{
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    Sound_Reset();
    Session_Reset();
    Gameplay_Reset();
    Fake_Clear();
    m_InGameplay = false;
    Scene_Init(&m_Flow, &g_HeapAllocator);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
}

// Loads ascii.anm, so that the scene can show the loading sprite.
static void M_LoadAscii(const char *const name)
{
    m_Directory = TestDir_Prepare(name);
    Th11Data_WriteArchive(m_Directory, &m_Version, 1);
    Th11Loading_WriteFiles(m_Directory);
    GfxRecorder_Start();
    CHECK(Result_Ignore(Th11Data_Mount(m_Directory)));
    CHECK(Result_Ignore(Ascii_Register()));
}

static void M_Start(const SCENE_EVENT_START_ARGS *const args)
{
    Scene_NotifyWith(SCENE_EVENT_START, args, sizeof(*args));
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    CHECK(m_InGameplay);
    m_Frames = g_FakeLog.pause_game->frames;
}

static void M_Run(const int32_t calcs)
{
    for (int32_t i = 0; i < calcs; i++) {
        g_SceneGameplay.update();
    }
}

static void M_Teardown(void)
{
    Scene_Notify(SCENE_EVENT_DONE);
    Scene_Apply();
    M_Shutdown();
}

static const SCENE_EVENT_START_ARGS m_Stage1 = {
    .kind = SCENE_EVENT_START_GAME,
    .stage = STAGE_1,
    .character = CHARACTER_MARISA,
    .partner = 1,
    .difficulty = 2,
};

TEST(start_registers_the_owners_in_order)
{
    M_Setup();
    M_Start(&m_Stage1);
    CHECK_EQ_STR(g_FakeLog.text, M_REGISTER_LOG);
    CHECK_EQ_INT(g_FakeLog.stage, STAGE_1);
    CHECK_EQ_INT(g_Session->run.character, CHARACTER_MARISA);
    CHECK_EQ_INT(g_Session->run.partner, 1);
    CHECK_EQ_INT(g_Session->run.difficulty, 2);
    CHECK(!g_Session->run.in_replay);
    Fake_Clear();
    M_Run(2);
    CHECK_EQ_STR(g_FakeLog.text, M_FIRST_CALC_LOG);
    CHECK(fake_GuiNewRun);
    CHECK_EQ_INT(*m_Frames, 2);
    CHECK_EQ_INT(g_Session->timeline.stage_frames, 2);
    M_Teardown();
}

TEST(quit_removes_the_owners_in_reverse_order)
{
    M_Setup();
    M_Start(&m_Stage1);
    M_Run(40);
    Fake_Clear();
    Scene_Notify(SCENE_EVENT_DONE);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    CHECK(!m_InGameplay);
    CHECK_EQ_STR(g_FakeLog.text, M_REMOVE_LOG);
    M_Shutdown();
}

TEST(the_stage_lends_the_special_its_input_until_it_ends)
{
    M_Setup();
    M_Start(&m_Stage1);
    const BOMB_INPUT *const input = g_Bomb->input;
    CHECK(input != nullptr);
    CHECK(input->movement == Player_GetMovement());
    CHECK(input->shots == Player_GetShots());
    CHECK(input->spell_age == &g_SpellCard->timer.current);
    CHECK(input->set_player_mode == Player_SetMode);
    CHECK(input->lose_capture == SpellCard_LoseCapture);
    CHECK(input->clear_enemies_in_band == EnemyPool_ClearBand);
    Scene_Notify(SCENE_EVENT_DONE);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    CHECK(g_Bomb->input == nullptr);
    M_Shutdown();
}

TEST(title_from_pause_leaves_the_stage)
{
    M_Setup();
    M_Start(&m_Stage1);
    M_Run(40);
    const PAUSE_GAME *const pause = g_FakeLog.pause_game;
    CHECK(pause != nullptr);
    CHECK((*pause->state_flags & PAUSE_STATE_ALLOWED) != 0);
    CHECK_EQ_INT(*pause->frames, 40);
    pause->exit(PAUSE_RESULT_TITLE);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    CHECK(!m_InGameplay);
    CHECK(!Scene_IsOpen(SCENE_GAMEPLAY));
    M_Shutdown();
}

TEST(pausing_stops_the_stage_timer_but_not_the_score)
{
    M_Setup();
    M_Start(&m_Stage1);
    M_Run(31);
    const PAUSE_GAME *const pause = g_FakeLog.pause_game;
    fake_GuiScoreUpdates = 0;
    pause->set_paused(true);
    M_Run(5);
    CHECK_EQ_INT(*m_Frames, 31);
    CHECK_EQ_INT(g_Session->timeline.stage_frames, 31);
    CHECK_EQ_INT(fake_GuiScoreUpdates, 5);
    pause->set_paused(false);
    M_Run(1);
    CHECK_EQ_INT(*m_Frames, 32);
    M_Teardown();
}

TEST(a_pause_during_the_stage_clear_stops_the_game_once_it_ends)
{
    M_Setup();
    M_Start(&m_Stage1);
    M_Run(31);
    const PAUSE_GAME *const pause = g_FakeLog.pause_game;
    fake_GuiStageClearHeld = true;
    pause->set_paused(true);
    CHECK_EQ_INT(g_SceneGameplay.update(), CHAIN_CONTINUE);
    CHECK_EQ_INT(*m_Frames, 31);
    fake_GuiStageClearHeld = false;
    CHECK_EQ_INT(g_SceneGameplay.update(), CHAIN_STOP);
    CHECK_EQ_INT(*m_Frames, 31);
    pause->set_paused(false);
    M_Run(1);
    CHECK_EQ_INT(*m_Frames, 32);
    M_Teardown();
}

TEST(retry_starts_again_from_the_saved_start)
{
    M_Setup();
    SCENE_EVENT_START_ARGS practice = m_Stage1;
    practice.stage = STAGE_3;
    practice.practice = true;
    M_Start(&practice);
    M_Run(100);
    Session_SetStage(STAGE_4);
    const PAUSE_GAME *const pause = g_FakeLog.pause_game;
    Fake_Clear();
    pause->exit(PAUSE_RESULT_RETRY);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    CHECK(m_InGameplay);
    CHECK_EQ_STR(g_FakeLog.text, M_REMOVE_LOG M_REGISTER_LOG);
    CHECK_EQ_INT(g_FakeLog.stage, STAGE_3);
    CHECK(g_Session->run.practice);
    CHECK_EQ_INT(*m_Frames, 0);
    const uint32_t stage_flags = *g_FakeLog.pause_game->stage_flags;
    CHECK((stage_flags & PAUSE_STAGE_PRACTICE) != 0);
    M_Teardown();
}

TEST(retry_clears_the_pause_tint)
{
    M_Setup();
    M_Start(&m_Stage1);
    M_Run(100);
    const PAUSE_GAME *const pause = g_FakeLog.pause_game;
    Render_SetOverlayColor(COLOR_ARGB(0xff, 0x40, 0x40, 0x40));
    pause->exit(PAUSE_RESULT_RETRY);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    CHECK_EQ_INT(Render_GetOverlayColor(), COLOR_WHITE);
    M_Teardown();
}

TEST(a_new_game_lets_out_the_options_with_its_starting_power)
{
    M_Setup();
    SCENE_EVENT_START_ARGS practice = m_Stage1;
    practice.stage = STAGE_3;
    practice.practice = true;
    M_Start(&practice);
    CHECK(g_Session->player.power > 0);
    CHECK_EQ_INT(fake_Player.game_power, g_Session->player.power);
    M_Teardown();
}

TEST(continue_starts_again_on_the_stage_it_ended_on)
{
    M_Setup();
    M_Start(&m_Stage1);
    M_Run(100);
    Session_SetStage(STAGE_3);
    const PAUSE_GAME *const pause = g_FakeLog.pause_game;
    Fake_Clear();
    pause->exit(PAUSE_RESULT_CONTINUE);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    CHECK(m_InGameplay);
    CHECK_EQ_STR(g_FakeLog.text, M_REMOVE_LOG M_REGISTER_LOG);
    CHECK_EQ_INT(g_FakeLog.stage, STAGE_3);
    CHECK_EQ_INT(g_Session->player.continues, 1);
    CHECK_EQ_INT(*m_Frames, 0);
    M_Teardown();
}

TEST(next_stage_keeps_the_player_and_the_pools)
{
    M_Setup();
    M_Start(&m_Stage1);
    M_Run(100);
    Fake_Clear();
    Hook_Call(GUI_EVENT_NEXT_STAGE, nullptr);
    Session_AdvanceStage();
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    CHECK(m_InGameplay);
    CHECK_EQ_STR(
        g_FakeLog.text,
        "gui.end ~spell ~bomb ~enemies items.clear stage.step stage.load "
        "stage gui.load "
        "enemies bomb spell ");
    CHECK_EQ_INT(g_FakeLog.stage, STAGE_2);
    CHECK(g_Session->run.stage_cleared);
    M_Teardown();
}

TEST(the_last_clear_opens_the_ending_once_it_has_faded)
{
    M_Setup();
    M_Start(&m_Stage1);
    M_Run(100);
    Hook_Call(GUI_EVENT_CLEAR_FINISHED, nullptr);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    CHECK(!m_InGameplay);
    CHECK_EQ_INT(g_SceneStack->scenes[g_SceneStack->depth - 1], SCENE_ENDING);
    M_Teardown();
}

TEST(dialogue_events_clear_the_field_and_pull_in_the_options)
{
    M_Setup();
    M_Start(&m_Stage1);
    CHECK_EQ_INT(g_FakeLog.enemy_anm_slot, FAKE_ANM_SLOT + 2);
    Fake_Clear();
    Hook_Call(GUI_EVENT_MSG_START, nullptr);
    CHECK_EQ_STR(g_FakeLog.text, "bullets.clear lasers.cancel enemies.kill ");
    Fake_Clear();
    Hook_Call(GUI_EVENT_STAGE_CLEAR_PLAYER, nullptr);
    CHECK_EQ_STR(g_FakeLog.text, "player.clear ");
    M_Teardown();
    Fake_Clear();
    Hook_Call(GUI_EVENT_MSG_START, nullptr);
    CHECK_EQ_STR(g_FakeLog.text, "");
}

TEST(the_first_calc_of_the_stage_ends_the_loading_sprite)
{
    M_Setup();
    M_LoadAscii("gameplay_loading");
    Ascii_StartLoadingSprite(16, (VEC3) { 480.0f, 392.0f, 0.0f });
    CHECK(g_AsciiText->loading_sprite != 0);
    M_Start(&m_Stage1);
    CHECK(g_AsciiText->loading_sprite != 0);
    M_Run(1);
    CHECK_EQ_INT(g_AsciiText->loading_sprite, 0);
    M_Teardown();
}

static void M_LogTick(ANM_VM *const vm)
{
    Fake_Log("anm.primary");
}

// Shows the loading sprite, a primary VM that logs each of its steps.
static void M_LogPrimarySteps(void)
{
    Ascii_StartLoadingSprite(16, (VEC3) { 480.0f, 392.0f, 0.0f });
    ANM_VM *const vm = Anm_Find(g_AsciiText->loading_sprite);
    CHECK(vm != nullptr);
    vm->on_tick = M_LogTick;
}

TEST(a_new_game_steps_the_primary_animations_before_its_load)
{
    M_Setup();
    M_LoadAscii("gameplay_new_game_primary_step");
    M_LogPrimarySteps();
    M_Start(&m_Stage1);
    CHECK_EQ_STR(g_FakeLog.text, "anm.primary " M_REGISTER_LOG);
    M_Teardown();
}

TEST(a_new_game_sends_its_load_interrupt_to_the_primary_composite)
{
    M_Setup();
    M_LoadAscii("gameplay_load_interrupt");
    CHECK(Result_Ignore(Anm_Load(0, "text.anm")));
    Render_Reset();
    CHECK(Result_Ignore(Render_Register()));
    Render_PrepareTargets();
    M_Start(&m_Stage1);
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    const GFX_TEXTURE *const target = Anm_GetTexture(ANM_SLOT_TEXTURE(0, 2));
    // The primary composite draws the first quad from its target.
    int32_t red = -1;
    for (int32_t i = 0; i < GfxRecorder_QuadCount() && red < 0; i++) {
        const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(i);
        if (quad->texture == target) {
            red = quad->vertices[0].color.red;
        }
    }
    CHECK_EQ_INT(red, 7);
    Render_Shutdown();
    M_Teardown();
}

TEST(a_cleared_stage_steps_the_primary_animations_after_its_load)
{
    M_Setup();
    M_LoadAscii("gameplay_cleared_primary_step");
    M_Start(&m_Stage1);
    const int32_t calcs_before_clear = 100;
    M_Run(calcs_before_clear);
    M_LogPrimarySteps();
    Fake_Clear();
    Hook_Call(GUI_EVENT_NEXT_STAGE, nullptr);
    Session_AdvanceStage();
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    CHECK_EQ_STR(
        g_FakeLog.text,
        "gui.end ~spell ~bomb ~enemies items.clear stage.step stage.load "
        "stage gui.load enemies bomb spell anm.primary ");
    M_Teardown();
}

TEST(the_stage_spawns_its_main_sub_on_its_first_calc)
{
    M_Setup();
    M_Start(&m_Stage1);
    CHECK(g_FakeLog.sub_name == nullptr);
    M_Run(1);
    CHECK_EQ_STR(g_FakeLog.sub_name, "main");
    CHECK_EQ_INT(g_FakeLog.spawned_sub, FAKE_SUB);
    M_Teardown();
}

TEST(the_gauge_follows_the_player_from_the_90th_calc_outside_dialogue)
{
    M_Setup();
    M_Start(&m_Stage1);
    fake_PlayerState.movement.pos.y = 100.0f;
    M_Run(90);
    CHECK_EQ_INT(g_Session->gauge.value, 0);
    M_Run(1);
    CHECK_EQ_INT(g_Session->gauge.value, 5000);
    fake_GuiMsgRunning = true;
    M_Run(1);
    CHECK_EQ_INT(g_Session->gauge.value, 5000);
    fake_GuiMsgRunning = false;
    M_Run(2);
    CHECK_EQ_INT(g_Session->gauge.value, 10009);
    M_Teardown();
}

TEST(a_next_stage_begins_on_its_30th_calc_as_the_stage_before_fades)
{
    M_Setup();
    M_LoadAscii("gameplay_next_stage");
    M_Start(&m_Stage1);
    M_Run(100);
    Scene_Notify(SCENE_EVENT_NEXT_STAGE);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    CHECK(g_AsciiText->loading_sprite != 0);
    Fake_Clear();
    M_Run(1);
    CHECK_EQ_STR(g_FakeLog.text, "stage.fade ");
    Fake_Clear();
    M_Run(29);
    CHECK_EQ_STR(g_FakeLog.text, "");
    CHECK(g_AsciiText->loading_sprite != 0);
    M_Run(1);
    CHECK_EQ_STR(g_FakeLog.text, M_FIRST_CALC_LOG);
    CHECK(!fake_GuiNewRun);
    CHECK_EQ_INT(g_AsciiText->loading_sprite, 0);
    CHECK_EQ_INT(*m_Frames, 1);
    CHECK_EQ_INT(g_Session->timeline.stage_frames, 1);
    M_Teardown();
}

TEST(a_next_stage_resets_the_bullets_only_as_it_begins)
{
    M_Setup();
    M_LoadAscii("gameplay_bullet_effects");
    M_Start(&m_Stage1);
    M_Run(100);
    const int32_t resets = fake_BulletPoolResets;
    Scene_Notify(SCENE_EVENT_NEXT_STAGE);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    M_Run(30);
    CHECK_EQ_INT(fake_BulletPoolResets, resets);
    M_Run(1);
    CHECK_EQ_INT(fake_BulletPoolResets, resets + 1);
    M_Teardown();
}

TEST(a_next_stage_runs_the_calc_the_original_spends_loading_it)
{
    M_Setup();
    M_LoadAscii("gameplay_loading_calc");
    M_Start(&m_Stage1);
    M_Run(100);
    // Script 17 waits, so its time counts each step.
    const VEC3 pos = {};
    const ANM_ID primary =
        Anm_SpawnAt(ANM_SPAWN_PRIMARY_BACK, ASCII_SLOT, 17, 22, pos);
    const ANM_ID secondary =
        Anm_SpawnAt(ANM_SPAWN_SECONDARY_BACK, ASCII_SLOT, 17, 22, pos);
    const int32_t primary_time = Anm_Find(primary)->time.current;
    const int32_t secondary_time = Anm_Find(secondary)->time.current;
    fake_GuiLoadingUpdates = 0;
    const int32_t player_updates = fake_PlayerUpdates;
    const int32_t replay_frame = g_Replay->frame;
    Scene_Notify(SCENE_EVENT_NEXT_STAGE);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    CHECK_EQ_INT(fake_GuiLoadingUpdates, 1);
    CHECK_EQ_INT(fake_PlayerUpdates, player_updates + 1);
    CHECK_EQ_INT(g_Replay->frame, replay_frame + 1);
    CHECK_EQ_INT(Anm_Find(primary)->time.current, primary_time + 1);
    CHECK_EQ_INT(Anm_Find(secondary)->time.current, secondary_time + 1);
    M_Teardown();
}

TEST(a_first_stage_runs_the_calc_the_original_spends_loading_it)
{
    M_Setup();
    M_LoadAscii("gameplay_first_loading_calc");
    // Script 17 waits, so its time counts each step.
    const VEC3 pos = {};
    const ANM_ID primary =
        Anm_SpawnAt(ANM_SPAWN_PRIMARY_BACK, ASCII_SLOT, 17, 22, pos);
    const ANM_ID secondary =
        Anm_SpawnAt(ANM_SPAWN_SECONDARY_BACK, ASCII_SLOT, 17, 22, pos);
    const int32_t primary_time = Anm_Find(primary)->time.current;
    const int32_t secondary_time = Anm_Find(secondary)->time.current;
    fake_GuiStageClearTicks = 0;
    const int32_t player_updates = fake_PlayerUpdates;
    M_Start(&m_Stage1);
    CHECK_EQ_INT(fake_GuiStageClearTicks, 1);
    CHECK_EQ_INT(fake_PlayerUpdates, player_updates);
    CHECK_EQ_INT(Anm_Find(primary)->time.current, primary_time + 1);
    CHECK_EQ_INT(Anm_Find(secondary)->time.current, secondary_time + 1);
    M_Teardown();
}

TEST(a_next_stage_waits_while_the_stage_clear_shows)
{
    M_Setup();
    M_LoadAscii("gameplay_clear_hold");
    M_Start(&m_Stage1);
    M_Run(100);
    fake_GuiStageClearHeld = true;
    Scene_Notify(SCENE_EVENT_NEXT_STAGE);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    Fake_Clear();
    M_Run(5);
    CHECK_EQ_STR(g_FakeLog.text, "");
    CHECK_EQ_INT(*m_Frames, 0);
    fake_GuiStageClearHeld = false;
    M_Run(1);
    CHECK_EQ_STR(g_FakeLog.text, "stage.fade ");
    CHECK_EQ_INT(*m_Frames, 1);
    M_Teardown();
}

TEST(a_missing_replay_removes_what_the_start_registered)
{
    M_Setup();
    SCENE_EVENT_START_ARGS replay = m_Stage1;
    replay.kind = SCENE_EVENT_START_REPLAY;
    strcpy(replay.replay_path, "replay/th11_01.rpy");
    Scene_NotifyWith(SCENE_EVENT_START, &replay, sizeof(replay));
    Scene_Apply();
    CHECK(!m_InGameplay);
    CHECK(g_Session->run.in_replay);
    CHECK_EQ_STR(g_FakeLog.text, "player player.game " M_REMOVE_LOG);
    M_Shutdown();
}

// Records a few calcs of the run that args starts as path, back on the
// title.
static void M_KeepReplay(
    const SCENE_EVENT_START_ARGS *const args, const char *const path)
{
    fake_PlayerState.movement.shot_type = &m_Shot;
    fake_PlayerState.movement.primary = &m_Primary;
    M_Start(args);
    M_Run(10);
    Replay_PrepareSave(1700000000, 0);
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    const REPLAY_SAVE_INFO info = { .name = "demo" };
    CHECK(Result_Ignore(Replay_Save(&writer, &info)));
    size_t size;
    uint8_t *const bytes = Writer_TakeBuffer(&writer, &size);
    CHECK(Result_Ignore(Writer_Close(&writer)));
    ReplayFiles_Add(path, bytes, size);
    Scene_Notify(SCENE_EVENT_DONE);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
}

static void M_StartDemo(void)
{
    M_KeepReplay(&m_Stage1, "demo.rpy");
    SCENE_EVENT_START_ARGS demo = m_Stage1;
    demo.kind = SCENE_EVENT_START_DEMO;
    strcpy(demo.replay_path, "demo.rpy");
    M_Start(&demo);
    CHECK(g_Session->run.in_demo);
}

static void M_Press(const BUTTONS_SAMPLE sample)
{
    Buttons_Latch(&sample);
    Buttons_Update();
}

TEST(a_button_ends_the_demo)
{
    M_Setup();
    M_StartDemo();
    M_Run(10);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_NOTHING);
    M_Press((BUTTONS_SAMPLE) { .shoot = true });
    M_Run(1);
    M_Press((BUTTONS_SAMPLE) {});
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    CHECK(!m_InGameplay);
    M_Shutdown();
}

TEST(the_demo_ends_after_its_last_calc)
{
    M_Setup();
    M_StartDemo();
    M_Run(M_DEMO_END_CALC);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_NOTHING);
    M_Run(1);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    CHECK(!m_InGameplay);
    M_Shutdown();
}

TEST(a_practice_replay_tells_the_interface_it_plays_a_practice)
{
    M_Setup();
    SCENE_EVENT_START_ARGS practice = m_Stage1;
    practice.practice = true;
    M_KeepReplay(&practice, "practice.rpy");
    CHECK(!fake_GuiReplayPractice);
    SCENE_EVENT_START_ARGS replay = m_Stage1;
    replay.kind = SCENE_EVENT_START_REPLAY;
    strcpy(replay.replay_path, "practice.rpy");
    M_Start(&replay);
    CHECK(fake_GuiReplayPractice);
    CHECK(!g_Session->run.practice);
    M_Teardown();
}

TEST(a_story_replay_tells_the_interface_it_plays_no_practice)
{
    M_Setup();
    M_KeepReplay(&m_Stage1, "story.rpy");
    fake_GuiReplayPractice = true;
    SCENE_EVENT_START_ARGS replay = m_Stage1;
    replay.kind = SCENE_EVENT_START_REPLAY;
    strcpy(replay.replay_path, "story.rpy");
    M_Start(&replay);
    CHECK(!fake_GuiReplayPractice);
    M_Teardown();
}
