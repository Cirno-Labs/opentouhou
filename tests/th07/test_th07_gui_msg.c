#include "tests/msg_builder.h"
#include "tests/test.h"
#include "tests/th07/fakes/fake.h"
#include "tests/th07/th07_gui_setup.h"
#include "th07/anm.h"
#include "th07/bullet.h"
#include "th07/game_manager.h"
#include "th07/game_time.h"
#include "th07/gui.h"
#include "th07/item.h"
#include "th07/player.h"
#include "th07/progress.h"
#include "th07/scene.h"
#include "th07/session.h"
#include "th07/sound.h"
#include "th07/stage.h"

#include "core/base/color.h"

#define M_SHOOT 0x1
#define M_SKIP 0x100
#define M_CAPTION_SLOT 0x30

TEST(a_rejected_file_fails_the_add)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    MsgBuilder_Op(
        &msg, MsgBuilder_BeginScript(&msg), 0, MSG_OP_RELEASE_TIMELINE);
    CHECK(!Result_Ignore(GuiSetup_SetUpStage("rejected", 1, &msg)));
    CHECK(Anm_GetScript(0x700) == nullptr);
    CHECK(Anm_GetScript(0x4a0) == nullptr);
    GuiSetup_TearDown();
}

TEST(registering_loads_the_files_of_the_stage)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    MsgBuilder_Op(&msg, MsgBuilder_BeginScript(&msg), 0, MSG_OP_END);
    GuiSetup_SetUp("register", 1, &msg);
    CHECK(Anm_GetScript(0x700) != nullptr);
    CHECK(Anm_GetScript(0x725) != nullptr);
    CHECK(Anm_GetScript(0x4a2) != nullptr);
    CHECK(Anm_GetScript(0x805) != nullptr);
    CHECK(!Gui_IsMsgRunning());
    CHECK_EQ_INT(g_Gui->loading.icon.sprite, -1);
    CHECK_EQ_INT(g_Gui->loading.snapshot.sprite, -1);
    GuiSetup_TearDown();
}

TEST(starting_a_missing_script_does_nothing)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    MsgBuilder_Op(&msg, MsgBuilder_BeginScript(&msg), 0, MSG_OP_END);
    GuiSetup_SetUp("missing", 1, &msg);
    Gui_StartMsg(1);
    CHECK(!Gui_IsMsgRunning());
    CHECK_EQ_INT(fake_Bullet.clear_to_items_count, 0);
    CHECK_EQ_INT(fake_Item.collect_all_count, 0);
    GuiSetup_TearDown();
}

TEST(starting_a_script_clears_the_play_area)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    MsgBuilder_Op(&msg, MsgBuilder_BeginScript(&msg), 0, MSG_OP_HALT);
    // Releases the timeline 5 times, then waits; each frame takes one
    // release back and counts one wait frame.
    const int32_t s = MsgBuilder_BeginScript(&msg);
    for (int32_t i = 0; i < 5; i++) {
        MsgBuilder_Op(&msg, s, 0, MSG_OP_RELEASE_TIMELINE);
    }
    MsgBuilder_OpInt(&msg, s, 0, MSG_OP_WAIT, 10);
    MsgBuilder_Op(&msg, s, 0, MSG_OP_HALT);
    GuiSetup_SetUp("start", 1, &msg);
    GuiSetup_StartMsg(1);
    GuiSetup_Run(3);
    CHECK_EQ_INT(g_Gui->msg.timeline_release, 3);
    CHECK_EQ_INT(g_Gui->msg.wait_frames, 3);
    // The running script collected the items on each of its frames.
    const int32_t collected = fake_Item.collect_all_count;
    Gui_StartMsg(0);
    CHECK(Gui_IsMsgRunning());
    CHECK(Gui_MsgHoldsTimeline());
    CHECK(Gui_IsMsgSkippable());
    CHECK_EQ_INT(g_Gui->msg.wait_frames, 0);
    CHECK_EQ_INT(g_Gui->msg.lines[0].script_index, -1);
    CHECK_EQ_INT(g_Gui->msg.lines[1].script_index, -1);
    CHECK_EQ_INT(fake_Bullet.clear_to_items_count, 1);
    CHECK_EQ_INT(fake_Enemy.clear_count, 1);
    CHECK_EQ_INT(fake_Enemy.clear_max_bonus, 0);
    CHECK_EQ_INT(fake_Enemy.clear_start, 0);
    CHECK_EQ_INT(fake_Item.collect_all_count - collected, 1);
    CHECK(g_Bullets->clear_item == ITEM_STAR);
    GuiSetup_TearDown();
}

TEST(the_last_stages_set_the_spell_background)
{
    static const struct {
        int32_t stage;
        int32_t offset;
        int32_t count;
    } cases[] = { { 6, 2, 0 }, { 7, 1, 2 }, { 8, 2, 0 } };
    for (size_t i = 0; i < 3; i++) {
        MSG_BUILDER msg;
        MsgBuilder_Init(&msg);
        for (int32_t j = 0; j < 11; j++) {
            MsgBuilder_Op(&msg, MsgBuilder_BeginScript(&msg), 0, MSG_OP_HALT);
        }
        GuiSetup_SetUp("last_stages", cases[i].stage, &msg);
        Gui_StartMsg(1);
        CHECK_EQ_INT(g_Stage->spell_background.offset, 0);
        CHECK(g_Bullets->clear_item == ITEM_STAR);
        Gui_StartMsg(10);
        CHECK_EQ_INT(g_Stage->spell_background.offset, cases[i].offset);
        CHECK_EQ_INT(g_Stage->spell_background.count, cases[i].count);
        CHECK(g_Bullets->clear_item == ITEM_BOSS_STAR);
        GuiSetup_TearDown();
    }
    // Stage 5 sets neither.
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    MsgBuilder_Op(&msg, MsgBuilder_BeginScript(&msg), 0, MSG_OP_HALT);
    GuiSetup_SetUp("stage_5", 5, &msg);
    Gui_StartMsg(0);
    CHECK_EQ_INT(g_Stage->spell_background.offset, 0);
    CHECK(g_Bullets->clear_item == ITEM_STAR);
    GuiSetup_TearDown();
}

TEST(an_instruction_runs_on_its_frame)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    const int32_t s = MsgBuilder_BeginScript(&msg);
    MsgBuilder_Op(&msg, s, 3, MSG_OP_RELEASE_TIMELINE);
    MsgBuilder_Op(&msg, s, 3, MSG_OP_HALT);
    GuiSetup_SetUp("frame", 1, &msg);
    GuiSetup_StartMsg(0);
    GuiSetup_Run(3);
    CHECK_EQ_INT(g_Gui->msg.pc, 0);
    CHECK_EQ_INT(g_Gui->msg.timer.current, 3);
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_Gui->msg.pc, 1);
    // The halt holds the script and its timer.
    GuiSetup_Run(5);
    CHECK_EQ_INT(g_Gui->msg.pc, 1);
    CHECK_EQ_INT(g_Gui->msg.timer.current, 3);
    GuiSetup_TearDown();
}

TEST(the_timer_runs_at_the_game_speed)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    MsgBuilder_Op(&msg, MsgBuilder_BeginScript(&msg), 10, MSG_OP_HALT);
    GuiSetup_SetUp("speed", 1, &msg);
    GuiSetup_StartMsg(0);
    GameTime_SlowDown(0.5f);
    GuiSetup_Run(4);
    CHECK_EQ_INT(g_Gui->msg.timer.current, 2);
    GuiSetup_TearDown();
}

TEST(each_frame_ends_the_border_and_collects_the_items)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    MsgBuilder_Op(&msg, MsgBuilder_BeginScript(&msg), 0, MSG_OP_HALT);
    GuiSetup_SetUp("border", 1, &msg);
    GuiSetup_StartMsg(0);
    GuiSetup_Run(2);
    CHECK_EQ_INT(fake_Player.border_ends, 0);
    CHECK_EQ_INT(fake_Item.collect_all_count, 2);
    g_Player.border_state = PLAYER_BORDER_PENDING;
    GuiSetup_Run(1);
    CHECK_EQ_INT(fake_Player.border_ends, 1);
    g_Player.border_state = PLAYER_BORDER_RUNNING;
    g_Player.state.value = PLAYER_DYING;
    GuiSetup_Run(1);
    CHECK_EQ_INT(fake_Player.border_ends, 2);
    CHECK_EQ_INT(fake_Item.collect_all_count, 3);
    GuiSetup_TearDown();
}

TEST(a_release_lets_the_timeline_run_for_one_frame)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    const int32_t s = MsgBuilder_BeginScript(&msg);
    MsgBuilder_Op(&msg, s, 1, MSG_OP_RELEASE_TIMELINE);
    MsgBuilder_Op(&msg, s, 1, MSG_OP_RELEASE_TIMELINE);
    MsgBuilder_Op(&msg, s, 1, MSG_OP_HALT);
    GuiSetup_SetUp("release", 1, &msg);
    GuiSetup_StartMsg(0);
    GuiSetup_Run(2);
    CHECK_EQ_INT(g_Gui->msg.timeline_release, 2);
    CHECK(!Gui_MsgHoldsTimeline());
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_Gui->msg.timeline_release, 1);
    GuiSetup_Run(1);
    CHECK(Gui_MsgHoldsTimeline());
    GuiSetup_TearDown();
}

TEST(a_wait_ends_after_its_frames)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    const int32_t s = MsgBuilder_BeginScript(&msg);
    MsgBuilder_OpInt(&msg, s, 0, MSG_OP_WAIT, 3);
    MsgBuilder_Op(&msg, s, 0, MSG_OP_HALT);
    GuiSetup_SetUp("wait", 1, &msg);
    GuiSetup_StartMsg(0);
    GuiSetup_Run(3);
    CHECK_EQ_INT(g_Gui->msg.pc, 0);
    CHECK_EQ_INT(g_Gui->msg.wait_frames, 3);
    CHECK_EQ_INT(g_Gui->msg.timer.current, 0);
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_Gui->msg.pc, 1);
    GuiSetup_TearDown();
}

TEST(the_shoot_button_ends_a_wait_after_12_frames)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    const int32_t s = MsgBuilder_BeginScript(&msg);
    MsgBuilder_OpInt(&msg, s, 0, MSG_OP_WAIT, 1000);
    MsgBuilder_Op(&msg, s, 0, MSG_OP_HALT);
    GuiSetup_SetUp("shoot", 1, &msg);
    GuiSetup_StartMsg(0);
    GuiSetup_Run(11);
    GuiSetup_Press(M_SHOOT);
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_Gui->msg.pc, 0);
    // A held button does not end it.
    GuiSetup_Press(M_SHOOT);
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_Gui->msg.pc, 0);
    GuiSetup_Press(0);
    GuiSetup_Run(1);
    GuiSetup_Press(M_SHOOT);
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_Gui->msg.pc, 1);
    GuiSetup_TearDown();
}

TEST(skip_fast_forwards_a_skippable_script)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    const int32_t s = MsgBuilder_BeginScript(&msg);
    MsgBuilder_OpInt(&msg, s, 0, MSG_OP_WAIT, 1000);
    MsgBuilder_Op(&msg, s, 40, MSG_OP_RELEASE_TIMELINE);
    MsgBuilder_Op(&msg, s, 200, MSG_OP_HALT);
    GuiSetup_SetUp("skip", 1, &msg);
    GuiSetup_StartMsg(0);
    GuiSetup_Press(M_SKIP);
    // The wait ends, the timer jumps to the release and then opens the
    // box.
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_Gui->msg.pc, 1);
    CHECK_EQ_INT(g_Gui->msg.timer.current, GUI_BOX_OPEN_FRAMES);
    // The next frame jumps to the release, and the box keeps the timer
    // at 60 until the halt.
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_Gui->msg.pc, 2);
    CHECK_EQ_INT(g_Gui->msg.timer.current, GUI_BOX_OPEN_FRAMES);
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_Gui->msg.timer.current, 200);
    GuiSetup_TearDown();
}

TEST(an_unskippable_script_ignores_skip)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    const int32_t s = MsgBuilder_BeginScript(&msg);
    MsgBuilder_OpByte(&msg, s, 0, MSG_OP_SKIPPABLE, 0);
    MsgBuilder_OpInt(&msg, s, 0, MSG_OP_WAIT, 1000);
    MsgBuilder_Op(&msg, s, 0, MSG_OP_HALT);
    GuiSetup_SetUp("unskippable", 1, &msg);
    GuiSetup_StartMsg(0);
    GuiSetup_Press(M_SKIP);
    GuiSetup_Run(3);
    CHECK(!Gui_IsMsgSkippable());
    CHECK_EQ_INT(g_Gui->msg.pc, 1);
    CHECK_EQ_INT(g_Gui->msg.timer.current, 0);
    GuiSetup_TearDown();
}

TEST(the_portrait_instructions_place_wide_sprites)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    const int32_t s = MsgBuilder_BeginScript(&msg);
    MsgBuilder_OpWho(&msg, s, 0, MSG_OP_PORTRAIT_SCRIPT, 1, 0);
    MsgBuilder_OpWho(&msg, s, 1, MSG_OP_PORTRAIT_SPRITE, 0, 2);
    MsgBuilder_OpWho(&msg, s, 2, MSG_OP_PORTRAIT_SPRITE, 0, 3);
    MsgBuilder_OpWho(&msg, s, 3, MSG_OP_PORTRAIT_SPRITE, 0, 0);
    MsgBuilder_OpWho(&msg, s, 4, MSG_OP_PORTRAIT_SPRITE, 1, 1);
    MsgBuilder_Op(&msg, s, 4, MSG_OP_HALT);
    GuiSetup_SetUp("portraits", 1, &msg);
    GuiSetup_StartMsg(0);
    GuiSetup_Run(1);
    CHECK(g_Gui->msg.portraits[1].script == Anm_GetScript(0x4a2));
    CHECK(g_Gui->msg.portraits[1].pos_offset.x == 0.0f);
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_Gui->msg.portraits[0].sprite, 0x4a2);
    CHECK(g_Gui->msg.portraits[0].pos_offset.x == -80.0f);
    GuiSetup_Run(1);
    CHECK(g_Gui->msg.portraits[0].pos_offset.x == -208.0f);
    CHECK(g_Gui->msg.portraits[0].pos_offset.y == -50.0f);
    GuiSetup_Run(1);
    // A narrow sprite keeps the y offset of a wider one.
    CHECK(g_Gui->msg.portraits[0].pos_offset.x == 0.0f);
    CHECK(g_Gui->msg.portraits[0].pos_offset.y == -50.0f);
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_Gui->msg.portraits[1].sprite, 0x4ae);
    GuiSetup_TearDown();
}

// Writes front.anm with the lines and the nameplates; line 1 hides at
// GUI_SETUP_LABEL.
static void M_WriteHidingLine(void)
{
    static ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = GuiSetup_AddAnm(&builder);
    GuiSetup_AddScript(anm, 0x100);
    const int32_t script = AnmBuilder_BeginScript(anm, 0x101);
    const uint32_t sprite = 0;
    const uint32_t label = GUI_SETUP_LABEL;
    const uint32_t hidden = 0;
    AnmBuilder_Instr(anm, script, 3, 0, 0, &sprite, 1);
    AnmBuilder_Instr(anm, script, 20, 0, 0, nullptr, 0);
    AnmBuilder_Instr(anm, script, 21, 0, 0, &label, 1);
    AnmBuilder_Instr(anm, script, 28, 0, 0, &hidden, 1);
    AnmBuilder_Instr(anm, script, 20, 0, 0, nullptr, 0);
    AnmBuilder_End(anm, script);
    GuiSetup_AddScript(anm, 0x102);
    GuiSetup_AddScript(anm, 0x103);
    GuiSetup_WriteBuilder(&builder, "data/front.anm");
}

TEST(a_first_line_blanks_a_shown_second_line)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    const int32_t s = MsgBuilder_BeginScript(&msg);
    MsgBuilder_OpText(&msg, s, 0, MSG_OP_LINE, 0, 1, "second");
    MsgBuilder_OpWho(
        &msg, s, 0, MSG_OP_INTERRUPT, MSG_SIDE_COUNT + 1, GUI_SETUP_LABEL);
    MsgBuilder_OpInt(&msg, s, 0, MSG_OP_WAIT, 5);
    MsgBuilder_OpText(&msg, s, 0, MSG_OP_LINE, 1, 0, "first");
    MsgBuilder_Op(&msg, s, 0, MSG_OP_HALT);
    GuiSetup_WriteData("lines", 1, &msg);
    M_WriteHidingLine();
    GuiSetup_Start(1);
    CHECK(Result_Log(Gui_Register(), LOG_LEVEL_ERROR));
    GuiSetup_StartMsg(0);
    GuiSetup_Run(1);
    CHECK(g_Gui->msg.lines[1].script == Anm_GetScript(0x701));
    CHECK(g_Gui->msg.lines[0].script == nullptr);
    CHECK_EQ_INT(g_Gui->msg.lines[1].font_width, 15);
    GuiSetup_Run(4);
    CHECK(!g_Gui->msg.lines[1].shown);
    CHECK_EQ_INT(g_Gui->msg.wait_frames, 5);
    GuiSetup_Run(1);
    CHECK(g_Gui->msg.lines[0].script == Anm_GetScript(0x700));
    CHECK(g_Gui->msg.lines[1].shown);
    CHECK_EQ_INT(g_Gui->msg.wait_frames, 0);
    GuiSetup_TearDown();
}

TEST(a_nameplate_starts_its_script)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    const int32_t s = MsgBuilder_BeginScript(&msg);
    MsgBuilder_OpInt(&msg, s, 0, MSG_OP_WAIT, 5);
    MsgBuilder_OpText(&msg, s, 0, MSG_OP_NAMEPLATE, 1, 1, "Yuyuko");
    MsgBuilder_Op(&msg, s, 0, MSG_OP_HALT);
    GuiSetup_SetUp("nameplate", 1, &msg);
    GuiSetup_StartMsg(0);
    GuiSetup_Run(5);
    CHECK_EQ_INT(g_Gui->msg.wait_frames, 5);
    GuiSetup_Run(1);
    CHECK(g_Gui->msg.nameplates[1].script == Anm_GetScript(0x703));
    CHECK_EQ_INT(g_Gui->msg.wait_frames, 0);
    GuiSetup_TearDown();
}

TEST(an_interrupt_reaches_a_portrait_or_a_line)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    const int32_t s = MsgBuilder_BeginScript(&msg);
    MsgBuilder_OpWho(&msg, s, 0, MSG_OP_PORTRAIT_SCRIPT, 1, 0);
    MsgBuilder_OpText(&msg, s, 0, MSG_OP_LINE, 0, 1, "a");
    MsgBuilder_OpWho(&msg, s, 1, MSG_OP_INTERRUPT, 1, GUI_SETUP_LABEL);
    MsgBuilder_OpWho(&msg, s, 1, MSG_OP_INTERRUPT, 3, GUI_SETUP_LABEL);
    MsgBuilder_Op(&msg, s, 1, MSG_OP_HALT);
    GuiSetup_SetUp("interrupt", 1, &msg);
    GuiSetup_StartMsg(0);
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_Gui->msg.portraits[1].sprite, 0x4a0);
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_Gui->msg.portraits[1].sprite, 0x4a1);
    CHECK_EQ_INT(g_Gui->msg.lines[1].sprite, 0x601);
    GuiSetup_TearDown();
}

TEST(a_song_shows_its_title_and_plays)
{
    static const struct {
        int32_t stage;
        int32_t script;
    } cases[] = { { 1, 0x804 }, { 6, 0x805 } };
    for (size_t i = 0; i < 2; i++) {
        MSG_BUILDER msg;
        MsgBuilder_Init(&msg);
        const int32_t s = MsgBuilder_BeginScript(&msg);
        MsgBuilder_OpInt(&msg, s, 0, MSG_OP_SONG, 1);
        MsgBuilder_Op(&msg, s, 0, MSG_OP_HALT);
        GuiSetup_SetUp("song", cases[i].stage, &msg);
        char path[] = "bgm/th07_02.mid";
        fake_Stage.state.data.song_paths[1] = path;
        GuiSetup_StartMsg(0);
        GuiSetup_Run(1);
        CHECK(
            g_Gui->banners.titles[0].script == Anm_GetScript(cases[i].script));
        CHECK_EQ_INT(g_Gui->banners.titles[0].sprite, 0x804);
        CHECK(g_SoundEvents->music == SOUND_MUSIC_PLAY);
        CHECK_EQ_STR(g_SoundEvents->music_path, "bgm/th07_02.wav");
        fake_Stage.state.data.song_paths[1] = nullptr;
        GuiSetup_TearDown();
    }
}

TEST(stage_6_plays_its_first_song_on_frame_300)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    MsgBuilder_Op(&msg, MsgBuilder_BeginScript(&msg), 0, MSG_OP_END);
    GuiSetup_SetUp("frame_300", 6, &msg);
    char path[] = "bgm/th07_11.mid";
    fake_Stage.state.data.song_paths[0] = path;
    GuiSetup_Run(299);
    CHECK(g_SoundEvents->music == SOUND_MUSIC_KEEP);
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_Gui->frames, 300);
    CHECK_EQ_STR(g_SoundEvents->music_path, "bgm/th07_11.wav");
    fake_Stage.state.data.song_paths[0] = nullptr;
    GuiSetup_TearDown();
}

TEST(the_fade_instructions_fade_the_music_and_the_screen)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    const int32_t s = MsgBuilder_BeginScript(&msg);
    MsgBuilder_Op(&msg, s, 0, MSG_OP_FADE_OUT_MUSIC);
    MsgBuilder_Op(&msg, s, 0, MSG_OP_FADE_OUT_SCREEN);
    MsgBuilder_Op(&msg, s, 0, MSG_OP_HALT);
    GuiSetup_SetUp("fades", 1, &msg);
    GuiSetup_StartMsg(0);
    GuiSetup_Run(1);
    CHECK(g_SoundEvents->fade_out);
    CHECK_EQ_INT(g_SoundEvents->fade_seconds, 4);
    CHECK_EQ_INT(fake_ScreenEffect.call_count, 1);
    CHECK(fake_ScreenEffect.calls[0].kind == FAKE_FADE_OUT_SCREEN);
    CHECK_EQ_INT(fake_ScreenEffect.calls[0].duration, 0x192);
    CHECK_EQ_INT(
        fake_ScreenEffect.calls[0].color, COLOR_ARGB(0x00, 0xff, 0xff, 0xff));
    GuiSetup_TearDown();
}

static void M_SetUpStageClear(const char *const case_name, const int32_t stage)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    const int32_t s = MsgBuilder_BeginScript(&msg);
    MsgBuilder_Op(&msg, s, 0, MSG_OP_STAGE_CLEAR);
    MsgBuilder_Op(&msg, s, 0, MSG_OP_HALT);
    GuiSetup_SetUp(case_name, stage, &msg);
    SESSION session = *g_Session;
    session.player.point_items = 120;
    session.player.graze = 300;
    session.cherry.offset = 1000;
    session.cherry.max = 1000 + 70000;
    session.player.extends = 2;
    Session_Restore(&session);
    GuiSetup_StartMsg(0);
}

TEST(the_stage_clear_pushes_the_bonus_and_starts_the_loading_screen)
{
    M_SetUpStageClear("stage_clear", 5);
    GuiSetup_Run(1);
    CHECK_EQ_INT(fake_Scene.push_count, 1);
    CHECK_EQ_INT(fake_Scene.last_push, SCENE_EVENT_STAGE_CLEAR);
    CHECK(g_Gui->loading.icon.script == Anm_GetScript(0x61e));
    CHECK(g_Gui->loading.snapshot.script == Anm_GetScript(0x725));
    // The snapshot's copy is pending, so another request is refused.
    CHECK(!Anm_SetPendingCopy(4, (GFX_RECT) {}, (GFX_RECT) {}));
    CHECK_EQ_INT(g_Session->player.extends, 2);
    GuiSetup_Run(1);
    CHECK(Gui_IsLoadingShown());
    GuiSetup_TearDown();
}

TEST(the_last_stage_clear_ends_the_extends)
{
    M_SetUpStageClear("last_clear", 6);
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_Session->player.extends, -1);
    CHECK(g_Gui->loading.icon.script == nullptr);
    CHECK(Anm_SetPendingCopy(4, (GFX_RECT) {}, (GFX_RECT) {}));
    GuiSetup_TearDown();
}

static void M_SetUpNextScene(
    const char *const case_name, const int32_t stage, const int32_t difficulty)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    MsgBuilder_Op(&msg, MsgBuilder_BeginScript(&msg), 0, MSG_OP_NEXT_SCENE);
    GuiSetup_SetUp(case_name, stage, &msg);
    Session_SetDifficulty(difficulty);
    Session_SetShotIndex(3);
    SESSION session = *g_Session;
    session.score.value = 12345;
    Session_Restore(&session);
    GuiSetup_StartMsg(0);
}

TEST(the_scene_instruction_goes_on_to_the_next_stage)
{
    M_SetUpNextScene("next_stage", 3, 1);
    CHECK(Result_Log(
        Anm_Load(M_CAPTION_SLOT, "data/caption.anm", 0x10c), LOG_LEVEL_ERROR));
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_Session->score.shown, 12345);
    CHECK_EQ_INT(g_Gui->msg.script, GUI_MSG_TO_NEXT_STAGE);
    CHECK(Gui_IsMsgRunning());
    CHECK(!Gui_MsgHoldsTimeline());
    CHECK_EQ_INT(g_Gui->loading.caption.sprite, 0x10c);
    CHECK_EQ_INT(fake_Scene.request_count, 0);
    GuiSetup_Run(1);
    CHECK_EQ_INT(fake_Scene.request_count, 1);
    CHECK(fake_Scene.last_request == SCENE_EVENT_NEXT_STAGE);
    CHECK(!g_Gui->next_stage_requested);
    GuiSetup_Run(1);
    CHECK_EQ_INT(fake_Scene.request_count, 1);
    CHECK(Gui_IsMsgRunning());
    GuiSetup_TearDown();
}

TEST(the_scene_instruction_picks_the_scene_by_mode)
{
    static const struct {
        int32_t stage;
        int32_t difficulty;
        bool practice;
        bool replay;
        bool has_next;
        SCENE_EVENT scene;
        bool cleared;
    } cases[] = {
        { 3, 1, true, false, false, SCENE_EVENT_ENTER_SCORE, false },
        { 3, 1, false, true, false, SCENE_EVENT_REPLAY_END, false },
        { 6, 1, false, false, false, SCENE_EVENT_GAME_CLEAR, true },
        { 6, 1, false, true, false, SCENE_EVENT_REPLAY_END, false },
        { 7, 4, false, false, false, SCENE_EVENT_ENTER_SCORE, true },
        { 8, 5, false, false, false, SCENE_EVENT_ENTER_SCORE, true },
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        M_SetUpNextScene("by_mode", cases[i].stage, cases[i].difficulty);
        Session_SetPractice(cases[i].practice);
        Session_SetReplay(cases[i].replay);
        GuiSetup_Run(1);
        CHECK(fake_Scene.last_request == cases[i].scene);
        CHECK(g_Session->run.game_cleared == cases[i].cleared);
        CHECK_EQ_INT(g_Session->score.shown, 12345);
        CHECK(!g_Gui->next_stage_requested);
        // The script holds at the instruction.
        CHECK_EQ_INT(g_Gui->msg.script, 0);
        GuiSetup_TearDown();
    }
}

TEST(a_replay_with_the_next_stage_goes_on)
{
    M_SetUpNextScene("replay_next", 3, 1);
    Session_SetReplay(true);
    fake_Replay.has_stage[3] = true;
    GuiSetup_Run(1);
    CHECK(fake_Scene.last_request == SCENE_EVENT_REPLAY_END);
    GuiSetup_TearDown();
    M_SetUpNextScene("replay_next", 3, 1);
    Session_SetReplay(true);
    fake_Replay.has_stage[4] = true;
    GuiSetup_Run(1);
    CHECK(g_Gui->next_stage_requested);
    CHECK_EQ_INT(fake_Scene.request_count, 0);
    GuiSetup_TearDown();
}

TEST(clearing_extra_and_phantasm_counts_the_clear)
{
    M_SetUpNextScene("extra", 7, 4);
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_Progress->clears[3].no_continues[4], 99);
    CHECK_EQ_INT(g_Progress->play_stats.counts[4].clears, 1);
    GuiSetup_TearDown();
    M_SetUpNextScene("phantasm", 8, 5);
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_Progress->clears[3].no_continues[4], 0);
    CHECK_EQ_INT(g_Progress->play_stats.counts[5].clears, 1);
    GuiSetup_TearDown();
    M_SetUpNextScene("ending", 6, 3);
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_Progress->play_stats.counts[3].clears, 0);
    GuiSetup_TearDown();
}

TEST(only_a_phantasm_replay_is_saved_again)
{
    M_SetUpNextScene("resave", 8, 5);
    Session_SetReplay(true);
    GuiSetup_Run(1);
    CHECK_EQ_INT(fake_Replay.resave_count, 1);
    CHECK(fake_Scene.last_request == SCENE_EVENT_REPLAY_END);
    GuiSetup_TearDown();
    M_SetUpNextScene("no_resave", 7, 4);
    Session_SetReplay(true);
    GuiSetup_Run(1);
    CHECK_EQ_INT(fake_Replay.resave_count, 0);
    CHECK_EQ_INT(g_Progress->play_stats.counts[4].clears, 0);
    GuiSetup_TearDown();
}

TEST(an_end_stops_the_dialogue)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    MsgBuilder_Op(&msg, MsgBuilder_BeginScript(&msg), 2, MSG_OP_END);
    GuiSetup_SetUp("end", 1, &msg);
    GuiSetup_StartMsg(0);
    GuiSetup_Run(3);
    CHECK(!Gui_IsMsgRunning());
    CHECK(!Gui_MsgHoldsTimeline());
    const int32_t collected = fake_Item.collect_all_count;
    GuiSetup_Run(1);
    CHECK_EQ_INT(fake_Item.collect_all_count, collected);
    GuiSetup_TearDown();
}
