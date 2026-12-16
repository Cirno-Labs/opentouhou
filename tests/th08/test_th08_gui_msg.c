#include "tests/msg_builder.h"
#include "tests/test.h"
#include "tests/th08/fakes/fake.h"
#include "tests/th08/th08_gui_setup.h"
#include "tests/th08/th08_notes.h"
#include "th08/anm.h"
#include "th08/game_time.h"
#include "th08/gui.h"
#include "th08/progress.h"
#include "th08/session.h"
#include "th08/sound.h"
#include "th08/stage.h"

#include "core/base/color.h"
#include "stg/note.h"

#define M_FACE(face, sprite) (GUI_FACE_FIRST_SPRITE(face) + (sprite))

// Returns whether the sound effects of the frame queue effect.
static bool M_Queued(const int32_t effect)
{
    for (int32_t i = 0; i < SOUND_QUEUE_SIZE && g_SoundEvents->queue[i] >= 0;
         i++) {
        if (g_SoundEvents->queue[i] == effect) {
            return true;
        }
    }
    return false;
}

// Builds a file of count scripts that each halt.
static void M_HaltingScripts(MSG_BUILDER *const msg, const int32_t count)
{
    MsgBuilder_Init(msg);
    for (int32_t i = 0; i < count; i++) {
        MsgBuilder_Op(msg, MsgBuilder_BeginScript(msg), 0, MSG_OP_HALT);
    }
}

TEST(a_rejected_file_fails_the_add)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    MsgBuilder_Op(
        &msg, MsgBuilder_BeginScript(&msg), 0, MSG_OP_START_CHOICE + 1);
    CHECK(!Result_Ignore(GuiSetup_SetUpStage("rejected", STAGE_1, &msg)));
    CHECK(Anm_GetScript(0x600) == nullptr);
    CHECK(Anm_GetScript(0x630) == nullptr);
    CHECK(Anm_GetScript(0x800) == nullptr);
    GuiSetup_TearDown();
}

TEST(registering_loads_the_files_of_the_stage)
{
    MSG_BUILDER msg;
    M_HaltingScripts(&msg, 1);
    GuiSetup_SetUp("register", STAGE_1, &msg);
    CHECK(Anm_GetScript(0x600) != nullptr);
    CHECK(Anm_GetScript(0x632) != nullptr);
    CHECK(Anm_GetScript(0x640) != nullptr);
    CHECK(Anm_GetScript(0x803) != nullptr);
    CHECK(!Gui_IsMsgRunning());
    CHECK_EQ_INT(g_Gui->loading.icon.sprite, -1);
    CHECK_EQ_INT(g_Gui->loading.bar.sprite, -1);
    CHECK_EQ_INT(g_Gui->difficulty.sprite, 0x11c);
    CHECK(g_Gui->titles.tracks[3].script == Anm_GetScript(0x803));
    // The clock hides until the stage starts it.
    CHECK_EQ_INT(g_Gui->clock.color >> 24, 0);
    GuiSetup_TearDown();
}

TEST(a_last_word_practice_shows_its_label_and_song)
{
    MSG_BUILDER msg;
    M_HaltingScripts(&msg, 1);
    GuiSetup_WriteData("last_word", &msg);
    GuiSetup_Start(STAGE_EXTRA);
    Session_SetSpellCardPractice(true);
    Session_SetPracticeSpellCard(0xd4);
    CHECK(Result_Log(Gui_Register(GuiSetup_Calc), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(g_Gui->difficulty.sprite, 0x120);
    // Cards up to 222 play the third song; only its title shows.
    CHECK(g_Gui->titles.tracks[0].script == Anm_GetScript(0x803));
    CHECK_EQ_INT(g_Gui->titles.tracks[0].sprite, 0x805);
    CHECK(g_Gui->titles.tracks[1].script == nullptr);
    GuiSetup_TearDown();
}

TEST(starting_a_script_sets_its_defaults)
{
    MSG_BUILDER msg;
    M_HaltingScripts(&msg, 2);
    GuiSetup_SetUp("start", STAGE_1, &msg);
    Gui_StartMsg(1);
    CHECK(Gui_IsMsgRunning());
    CHECK(Gui_MsgHoldsTimeline());
    CHECK(Gui_IsMsgSkippable());
    CHECK_EQ_INT(g_Gui->msg.script, 1);
    CHECK(g_Gui->msg.text_box_shown);
    CHECK_EQ_INT(g_Gui->msg.min_wait_frames, 6);
    CHECK_EQ_INT(g_Gui->msg.active_portrait, -1);
    CHECK_EQ_INT(g_Gui->msg.lines[0].script_index, -1);
    CHECK_EQ_INT(g_Gui->msg.lines[1].script_index, -1);
    GuiSetup_TearDown();
}

TEST(a_dialogue_turns_the_bullets_into_items_and_collects_them)
{
    MSG_BUILDER msg;
    M_HaltingScripts(&msg, 1);
    GuiSetup_SetUp("collect", STAGE_1, &msg);
    Gui_StartMsg(0);
    CHECK_EQ_INT(fake_Bullet.clear_to_items_count, 1);
    CHECK_EQ_INT(fake_Item.collect_all_count, 1);
    GuiSetup_Run(1);
    CHECK_EQ_INT(fake_Item.collect_all_count, 2);
    fake_PlayerState.state.value = PLAYER_DYING;
    GuiSetup_Run(1);
    CHECK_EQ_INT(fake_Item.collect_all_count, 2);
    GuiSetup_TearDown();
}

TEST(an_instruction_runs_on_its_frame)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    const int32_t s = MsgBuilder_BeginScript(&msg);
    MsgBuilder_Op(&msg, s, 3, MSG_OP_RELEASE_TIMELINE);
    MsgBuilder_Op(&msg, s, 3, MSG_OP_HALT);
    GuiSetup_SetUp("frame", STAGE_1, &msg);
    Gui_StartMsg(0);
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
    GuiSetup_SetUp("speed", STAGE_1, &msg);
    Gui_StartMsg(0);
    GameTime_SlowDown(0.5f);
    GuiSetup_Run(4);
    CHECK_EQ_INT(g_Gui->msg.timer.current, 2);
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
    GuiSetup_SetUp("release", STAGE_1, &msg);
    Gui_StartMsg(0);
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
    GuiSetup_SetUp("wait", STAGE_1, &msg);
    Gui_StartMsg(0);
    GuiSetup_Run(3);
    CHECK_EQ_INT(g_Gui->msg.pc, 0);
    CHECK_EQ_INT(g_Gui->msg.wait_frames, 3);
    CHECK_EQ_INT(g_Gui->msg.timer.current, 0);
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_Gui->msg.pc, 1);
    // A wait that ran out lets the button end the next only after 30.
    CHECK_EQ_INT(g_Gui->msg.min_wait_frames, 30);
    GuiSetup_TearDown();
}

TEST(the_shoot_button_ends_a_wait_after_its_least_frames)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    const int32_t s = MsgBuilder_BeginScript(&msg);
    MsgBuilder_OpInt(&msg, s, 0, MSG_OP_WAIT, 1000);
    MsgBuilder_Op(&msg, s, 0, MSG_OP_HALT);
    GuiSetup_SetUp("shoot", STAGE_1, &msg);
    Gui_StartMsg(0);
    GuiSetup_Run(5);
    GuiSetup_Press(GUI_SETUP_SHOOT);
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_Gui->msg.pc, 0);
    // A held button does not end it.
    GuiSetup_Press(GUI_SETUP_SHOOT);
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_Gui->msg.pc, 0);
    GuiSetup_Press(0);
    GuiSetup_Run(1);
    GuiSetup_Press(GUI_SETUP_SHOOT);
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_Gui->msg.pc, 1);
    CHECK_EQ_INT(g_Gui->msg.min_wait_frames, 8);
    CHECK(g_Gui->msg.new_page);
    GuiSetup_TearDown();
}

TEST(a_press_as_a_wait_runs_out_ends_it_as_a_press)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    const int32_t s = MsgBuilder_BeginScript(&msg);
    MsgBuilder_OpInt(&msg, s, 0, MSG_OP_WAIT, 7);
    MsgBuilder_Op(&msg, s, 0, MSG_OP_HALT);
    GuiSetup_SetUp("press_out", STAGE_1, &msg);
    Gui_StartMsg(0);
    GuiSetup_Run(7);
    CHECK_EQ_INT(g_Gui->msg.wait_frames, 7);
    GuiSetup_Press(GUI_SETUP_SHOOT);
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_Gui->msg.pc, 1);
    CHECK_EQ_INT(g_Gui->msg.min_wait_frames, 8);
    CHECK(g_Gui->msg.new_page);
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
    GuiSetup_SetUp("skip", STAGE_1, &msg);
    Gui_StartMsg(0);
    GuiSetup_Press(GUI_SETUP_SKIP);
    // The wait ends, the timer jumps to the release and then opens the
    // box.
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_Gui->msg.pc, 1);
    CHECK_EQ_INT(g_Gui->msg.timer.current, GUI_BOX_OPEN_FRAMES);
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_Gui->msg.pc, 2);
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
    MsgBuilder_OpByte(&msg, s, 0, MSG_OP_TEXT_BOX, 0);
    MsgBuilder_OpInt(&msg, s, 0, MSG_OP_WAIT, 1000);
    MsgBuilder_Op(&msg, s, 0, MSG_OP_HALT);
    GuiSetup_SetUp("unskippable", STAGE_1, &msg);
    Gui_StartMsg(0);
    GuiSetup_Press(GUI_SETUP_SKIP);
    GuiSetup_Run(3);
    CHECK(!Gui_IsMsgSkippable());
    CHECK(!g_Gui->msg.text_box_shown);
    CHECK_EQ_INT(g_Gui->msg.pc, 2);
    CHECK_EQ_INT(g_Gui->msg.timer.current, 0);
    GuiSetup_TearDown();
}

TEST(a_speaker_sets_the_faces_and_takes_the_front)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    const int32_t s = MsgBuilder_BeginScript(&msg);
    const int32_t speaker[] = { 0, 1, -1, 1, -1 };
    MsgBuilder_Instr(&msg, s, 0, MSG_OP_SPEAKER, speaker, sizeof(speaker));
    const int32_t sprite[] = { 3, 2 };
    MsgBuilder_Instr(&msg, s, 1, MSG_OP_SPEAKER_SPRITE, sprite, sizeof(sprite));
    MsgBuilder_Op(&msg, s, 1, MSG_OP_HALT);
    GuiSetup_SetUp("speaker", STAGE_1, &msg);
    Gui_StartMsg(0);
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_Gui->msg.speaker, 0);
    CHECK_EQ_INT(g_Gui->msg.active_portrait, 0);
    CHECK_EQ_INT(g_Gui->msg.portraits[0].sprite, M_FACE(0, 1));
    CHECK_EQ_INT(g_Gui->msg.portraits[2].sprite, M_FACE(2, 1));
    CHECK_EQ_INT(g_Gui->msg.portraits[1].sprite, 0);
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_Gui->msg.active_portrait, 3);
    CHECK_EQ_INT(g_Gui->msg.portraits[3].sprite, M_FACE(3, 2));
    GuiSetup_TearDown();
}

TEST(the_first_dialogue_of_stage_6b_swaps_the_boss_faces)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    const int32_t s = MsgBuilder_BeginScript(&msg);
    const int32_t sprite[] = { 3, 2 };
    MsgBuilder_Instr(&msg, s, 0, MSG_OP_SPEAKER_SPRITE, sprite, sizeof(sprite));
    MsgBuilder_Op(&msg, s, 0, MSG_OP_HALT);
    GuiSetup_SetUp("swap", STAGE_6B, &msg);
    Gui_StartMsg(0);
    GuiSetup_Run(1);
    CHECK(fake_SpellCard.state.boss_faces_swapped);
    CHECK_EQ_INT(g_Gui->msg.portraits[3].sprite, M_FACE(2, 2));
    Gui_StartMsg(0);
    CHECK(!fake_SpellCard.state.boss_faces_swapped);
    GuiSetup_TearDown();
}

TEST(the_text_fills_two_lines_and_then_a_new_page)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    const int32_t s = MsgBuilder_BeginScript(&msg);
    GuiSetup_OpText(&msg, s, 0, MSG_OP_TEXT, "one");
    GuiSetup_OpText(&msg, s, 0, MSG_OP_TEXT, "two");
    MsgBuilder_OpInt(&msg, s, 0, MSG_OP_WAIT, 2);
    GuiSetup_OpText(&msg, s, 0, MSG_OP_TEXT, "three");
    MsgBuilder_Op(&msg, s, 0, MSG_OP_HALT);
    GuiSetup_SetUp("text", STAGE_1, &msg);
    Gui_StartMsg(0);
    GuiSetup_Run(1);
    CHECK(g_Gui->msg.lines[0].script == Anm_GetScript(0x700));
    CHECK(g_Gui->msg.lines[1].script == Anm_GetScript(0x701));
    CHECK_EQ_INT(g_Gui->msg.lines[0].font_width, 15);
    CHECK_EQ_INT(g_Gui->msg.next_line, 2);
    CHECK(!g_Gui->msg.new_page);
    GuiSetup_Run(2);
    CHECK_EQ_INT(g_Gui->msg.pc, 4);
    CHECK_EQ_INT(g_Gui->msg.next_line, 1);
    GuiSetup_TearDown();
}

TEST(the_portrait_instructions_place_wide_sprites)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    const int32_t s = MsgBuilder_BeginScript(&msg);
    MsgBuilder_OpWho(&msg, s, 0, MSG_OP_PORTRAIT_SCRIPT, 3, 1);
    MsgBuilder_OpWho(&msg, s, 1, MSG_OP_PORTRAIT_SPRITE, 0, 2);
    MsgBuilder_OpWho(&msg, s, 2, MSG_OP_PORTRAIT_SPRITE, 0, 3);
    MsgBuilder_OpWho(&msg, s, 3, MSG_OP_PORTRAIT_SPRITE, 0, 0);
    MsgBuilder_Op(&msg, s, 3, MSG_OP_HALT);
    GuiSetup_SetUp("portraits", STAGE_1, &msg);
    Gui_StartMsg(0);
    GuiSetup_Run(1);
    CHECK(g_Gui->msg.portraits[3].script == Anm_GetScript(M_FACE(3, 1)));
    CHECK(g_Gui->msg.portraits[3].pos_offset.x == 0.0f);
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_Gui->msg.portraits[0].sprite, M_FACE(0, 2));
    CHECK(g_Gui->msg.portraits[0].pos_offset.x == -80.0f);
    GuiSetup_Run(1);
    CHECK(g_Gui->msg.portraits[0].pos_offset.x == -208.0f);
    CHECK(g_Gui->msg.portraits[0].pos_offset.y == -50.0f);
    GuiSetup_Run(1);
    // A narrow sprite keeps the y offset of a wider one.
    CHECK(g_Gui->msg.portraits[0].pos_offset.x == 0.0f);
    CHECK(g_Gui->msg.portraits[0].pos_offset.y == -50.0f);
    GuiSetup_TearDown();
}

// Builds the choice of the ending in script 0, held for frames, and
// scripts 1 and 2.
static void M_ChoiceScripts(MSG_BUILDER *const msg, const int32_t frames)
{
    MsgBuilder_Init(msg);
    const int32_t s = MsgBuilder_BeginScript(msg);
    GuiSetup_OpText(msg, s, 0, MSG_OP_FIRST_CHOICE, "A");
    GuiSetup_OpText(msg, s, 0, MSG_OP_SECOND_CHOICE, "B");
    MsgBuilder_OpInt(msg, s, 0, MSG_OP_CHOOSE, frames);
    MsgBuilder_Op(msg, s, 0, MSG_OP_START_CHOICE);
    for (int32_t i = 0; i < 2; i++) {
        MsgBuilder_Op(msg, MsgBuilder_BeginScript(msg), 0, MSG_OP_HALT);
    }
}

TEST(the_choice_picks_the_ending_with_the_arrows)
{
    MSG_BUILDER msg;
    M_ChoiceScripts(&msg, 1000);
    GuiSetup_SetUp("choice", STAGE_5, &msg);
    Gui_StartMsg(0);
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_Gui->msg.lines[0].color, COLOR_WHITE);
    CHECK_EQ_INT(g_Gui->msg.lines[1].color, COLOR_ARGB(0xe0, 0x60, 0x60, 0x60));
    GuiSetup_Press(GUI_SETUP_DOWN);
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_Gui->msg.clear_level, 1);
    CHECK_EQ_INT(g_Gui->msg.lines[1].color, COLOR_WHITE);
    CHECK(M_Queued(SOUND_EFFECT_SELECT));
    // The shoot button picks only after 60 frames.
    GuiSetup_Press(0);
    GuiSetup_Run(10);
    GuiSetup_Press(GUI_SETUP_SHOOT);
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_Gui->msg.script, 0);
    GuiSetup_Press(0);
    GuiSetup_Run(60);
    GuiSetup_Press(GUI_SETUP_SHOOT);
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_Gui->msg.script, 2);
    CHECK_EQ_INT(g_Session->run.clear_level, 1);
    CHECK(M_Queued(SOUND_EFFECT_OK));
    GuiSetup_TearDown();
}

TEST(a_press_as_the_choice_runs_out_still_sounds)
{
    MSG_BUILDER msg;
    M_ChoiceScripts(&msg, 60);
    GuiSetup_SetUp("choice_out", STAGE_5, &msg);
    Gui_StartMsg(0);
    GuiSetup_Run(60);
    CHECK_EQ_INT(g_Gui->msg.wait_frames, 60);
    GuiSetup_Press(GUI_SETUP_SHOOT);
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_Gui->msg.script, 1);
    CHECK(M_Queued(SOUND_EFFECT_OK));
    GuiSetup_TearDown();
}

TEST(stage_5_picks_the_ending_by_the_clears)
{
    static const struct {
        int32_t final; // the final cleared, or -1 for none
        uint8_t continues;
        int32_t script;
        uint8_t level;
    } cases[] = {
        { -1, 0, 1, 0 },
        { STAGE_6A, 0, 2, 1 },
        { STAGE_6B, 0, 3, 1 },
        { STAGE_6B, 1, 1, 0 },
    };
    for (size_t i = 0; i < 4; i++) {
        MSG_BUILDER msg;
        M_HaltingScripts(&msg, 11);
        GuiSetup_SetUp("ending", STAGE_5, &msg);
        if (cases[i].final >= 0) {
            Progress_MarkCleared(
                SHOT_TYPE_BARRIER_TEAM, DIFFICULTY_NORMAL, cases[i].final,
                false);
        }
        SESSION session = *g_Session;
        session.stats.continues_used = cases[i].continues;
        Session_Restore(&session);
        Gui_StartMsg(10);
        CHECK_EQ_INT(g_Gui->msg.script, cases[i].script);
        CHECK_EQ_INT(g_Gui->msg.clear_level, cases[i].level);
        CHECK_EQ_INT(g_Session->run.clear_level, cases[i].level);
        GuiSetup_TearDown();
    }
}

TEST(a_replay_picks_the_ending_by_its_recorded_clear_level)
{
    static const struct {
        uint8_t recorded;
        int32_t script;
        uint8_t level;
    } cases[] = {
        { 0, 1, 0 },
        { 1, 2, 1 },
        { 2, 3, 1 },
        { 3, 1, 0 },
    };
    for (size_t i = 0; i < 4; i++) {
        MSG_BUILDER msg;
        M_HaltingScripts(&msg, 11);
        GuiSetup_SetUp("replay_ending", STAGE_5, &msg);
        // The saves of the player do not count in a replay.
        Progress_MarkCleared(
            SHOT_TYPE_BARRIER_TEAM, DIFFICULTY_NORMAL, STAGE_6B, false);
        SESSION session = *g_Session;
        session.run.in_replay = true;
        session.run.replay_clear_level = cases[i].recorded;
        Session_Restore(&session);
        Gui_StartMsg(10);
        CHECK_EQ_INT(g_Gui->msg.script, cases[i].script);
        CHECK_EQ_INT(g_Gui->msg.clear_level, cases[i].level);
        GuiSetup_TearDown();
    }
}

TEST(stage_6b_shortens_its_late_dialogues)
{
    MSG_BUILDER msg;
    M_HaltingScripts(&msg, 11);
    GuiSetup_SetUp("late", STAGE_6B, &msg);
    Gui_StartMsg(7);
    CHECK_EQ_INT(g_Gui->msg.script, 7);
    Session_AddClock(12);
    Gui_StartMsg(5);
    CHECK_EQ_INT(g_Gui->msg.script, 5);
    Gui_StartMsg(7);
    CHECK_EQ_INT(g_Gui->msg.script, 5);
    // Script 10 is the ending's only on stage 5.
    Gui_StartMsg(10);
    CHECK_EQ_INT(g_Gui->msg.script, 10);
    GuiSetup_TearDown();
}

TEST(a_song_shows_its_title_and_plays_or_stops)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    const int32_t s = MsgBuilder_BeginScript(&msg);
    MsgBuilder_OpInt(&msg, s, 0, MSG_OP_SONG, 1);
    MsgBuilder_OpInt(&msg, s, 1, MSG_OP_SONG, -1);
    MsgBuilder_Op(&msg, s, 1, MSG_OP_HALT);
    GuiSetup_SetUp("song", STAGE_1, &msg);
    char path[] = "bgm/th08_02.mid";
    fake_Stage.state.data.song_paths[1] = path;
    Gui_StartMsg(0);
    GuiSetup_Run(1);
    CHECK(g_Gui->titles.tracks[3].script == Anm_GetScript(0x803));
    CHECK_EQ_INT(g_Gui->titles.tracks[3].sprite, 0x804);
    CHECK(g_SoundEvents->music == SOUND_MUSIC_PLAY);
    Sound_Reset();
    GuiSetup_Run(1);
    CHECK(g_SoundEvents->music == SOUND_MUSIC_STOP);
    fake_Stage.state.data.song_paths[1] = nullptr;
    GuiSetup_TearDown();
}

TEST(the_fade_instruction_fades_the_music)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    const int32_t s = MsgBuilder_BeginScript(&msg);
    MsgBuilder_Op(&msg, s, 0, MSG_OP_FADE_OUT_MUSIC);
    MsgBuilder_Op(&msg, s, 0, MSG_OP_HALT);
    GuiSetup_SetUp("fade", STAGE_1, &msg);
    Gui_StartMsg(0);
    GuiSetup_Run(1);
    CHECK(g_SoundEvents->fade == SOUND_FADE_OUT);
    CHECK_EQ_INT(g_SoundEvents->fade_seconds, 4);
    GuiSetup_TearDown();
}

// Sets up a stage whose script 0 clears it, with 120 point items, 300
// grazes and orbs time orbs of a quota of 100.
static void M_SetUpStageClear(
    const char *const case_name, const int32_t stage, const int32_t orbs)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    const int32_t s = MsgBuilder_BeginScript(&msg);
    MsgBuilder_Op(&msg, s, 0, MSG_OP_STAGE_CLEAR);
    MsgBuilder_Op(&msg, s, 0, MSG_OP_NEXT_SCENE);
    GuiSetup_SetUp(case_name, stage, &msg);
    SESSION session = *g_Session;
    session.player.point_items = 120;
    session.player.graze = 300;
    session.night.time_orbs = orbs;
    session.night.time_orbs_needed = 100;
    Session_Restore(&session);
    Gui_StartMsg(0);
}

TEST(the_stage_clear_adds_its_bonus_and_steps_the_night)
{
    M_SetUpStageClear("stage_clear", STAGE_1, 50);
    GuiSetup_Run(1);
    CHECK(GuiSetup_Result().stage_cleared);
    CHECK(!GuiSetup_Result().stage_ended);
    CHECK_EQ_INT(g_Gui->stage_clear.shown, 1);
    CHECK_EQ_INT(g_Gui->stage_clear.bonus, 1000000);
    CHECK_EQ_INT(g_Gui->stage_clear.clock_step, 2);
    CHECK_EQ_INT(g_Session->night.clock, 2);
    CHECK_EQ_INT(g_Gui->stage_clear.start_time, 660);
    CHECK_EQ_INT(g_Gui->stage_clear.end_time, 720);
    CHECK_EQ_INT(g_Gui->clock_step.sprite, 0x82);
    CHECK(g_Gui->loading.icon.script == Anm_GetScript(0x640));
    CHECK(g_Gui->loading.bar.script == Anm_GetScript(0x725));
    // The loading icon starts at its stop, fully up.
    CHECK(Gui_IsLoadingShown());
    // The next frame adds the total, in tens, to the score.
    GuiSetup_Run(1);
    const int32_t total = 1000000 + 120 * 5000 + 300 * 50 + 50 * 100;
    CHECK_EQ_INT(g_Gui->stage_clear.total, total);
    CHECK_EQ_INT(g_Gui->stage_clear.shown, 2);
    CHECK_EQ_INT((int32_t)g_Session->score.value, total);
    GuiSetup_TearDown();
}

TEST(the_time_counts_to_the_end_and_ends_the_stage)
{
    M_SetUpStageClear("count", STAGE_2, 100);
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_Gui->stage_clear.end_time, 690);
    GuiSetup_Run(60);
    CHECK_EQ_INT(g_Gui->stage_clear.counted, 660);
    GuiSetup_Run(10);
    CHECK_EQ_INT(g_Gui->stage_clear.counted, 670);
    // The shoot button counts four times as fast, up to the end.
    GuiSetup_Press(GUI_SETUP_SHOOT);
    GuiSetup_Run(5);
    CHECK_EQ_INT(g_Gui->stage_clear.counted, 690);
    CHECK(!GuiSetup_Result().stage_ended);
    GuiSetup_Run(1);
    CHECK(GuiSetup_Result().stage_ended);
    GuiSetup_TearDown();
}

TEST(the_final_stages_end_at_the_scene_instruction)
{
    M_SetUpStageClear("final", STAGE_6A, 0);
    GuiSetup_Run(1);
    CHECK(GuiSetup_Result().stage_cleared);
    CHECK(GuiSetup_Result().stage_ended);
    CHECK_EQ_INT(g_Gui->stage_clear.clock_step, 0);
    CHECK(g_Gui->loading.icon.script == nullptr);
    // The script holds at the instruction.
    CHECK_EQ_INT(g_Gui->msg.script, 0);
    GuiSetup_TearDown();
}

TEST(a_ghost_team_gets_a_bomb_at_a_stage_clear)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    const int32_t s = MsgBuilder_BeginScript(&msg);
    MsgBuilder_Op(&msg, s, 0, MSG_OP_STAGE_CLEAR);
    MsgBuilder_Op(&msg, s, 0, MSG_OP_HALT);
    GuiSetup_WriteData("ghost", &msg);
    GuiSetup_WriteAnm("loading03.anm", (const int32_t[]) { 0 }, 1);
    GuiSetup_Start(STAGE_1);
    Session_SetCharacter(SHOT_TYPE_GHOST_TEAM);
    Session_SetBombs(2.0f);
    CHECK(Result_Log(Gui_Register(GuiSetup_Calc), LOG_LEVEL_ERROR));
    Gui_StartMsg(0);
    GuiSetup_Run(1);
    CHECK(g_Session->player.bombs == 3.0f);
    CHECK(M_Queued(SOUND_EFFECT_CARD_GET));
    GuiSetup_TearDown();
}

TEST(an_end_stops_the_dialogue)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    MsgBuilder_Op(&msg, MsgBuilder_BeginScript(&msg), 2, MSG_OP_END);
    GuiSetup_SetUp("end", STAGE_1, &msg);
    Gui_StartMsg(0);
    GuiSetup_Run(3);
    CHECK(!Gui_IsMsgRunning());
    CHECK(!Gui_MsgHoldsTimeline());
    GuiSetup_TearDown();
}

TEST(the_clock_fades_while_the_player_is_near_it)
{
    MSG_BUILDER msg;
    M_HaltingScripts(&msg, 1);
    GuiSetup_SetUp("clock", STAGE_1, &msg);
    Session_AddClock(3);
    Gui_StartClock();
    CHECK_EQ_INT(g_Gui->clock.sprite, 0x633);
    CHECK_EQ_INT(g_Gui->clock.color >> 24, 0xff);
    fake_PlayerState.pos = (VEC3) { 100.0f, 50.0f, 0.0f };
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_Gui->clock.color >> 24, 0xfb);
    // It stops at the first step to 0x40 or below.
    GuiSetup_Run(100);
    CHECK_EQ_INT(g_Gui->clock.color >> 24, 0x3f);
    fake_PlayerState.pos = (VEC3) { 100.0f, 300.0f, 0.0f };
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_Gui->clock.color >> 24, 0x43);
    Gui_AdvanceClock();
    CHECK_EQ_INT(g_Gui->clock.pending_interrupt, 1);
    Gui_HideClock();
    CHECK_EQ_INT(g_Gui->clock.color >> 24, 0);
    GuiSetup_TearDown();
}

TEST(the_popups_show_for_their_frames)
{
    MSG_BUILDER msg;
    M_HaltingScripts(&msg, 1);
    GuiSetup_SetUp("popups", STAGE_1, &msg);
    Gui_ShowBonusPopup(1234);
    Gui_ShowSpellCardBonus(5678);
    Gui_ShowFullPowerPopup();
    Gui_ShowSpellFailedPopup(true);
    CHECK(g_Gui->popups.notice_kind == GUI_NOTICE_LAST_SPELL_FAILED);
    CHECK_EQ_INT(g_Gui->popups.bonus.value, 1234);
    GuiSetup_Run(15);
    // The bonus and the notice slide in from the right over 30 frames.
    CHECK(g_Gui->popups.bonus.pos.x == 14.0f * -312.0f / 30.0f + 416.0f);
    GuiSetup_Run(166);
    CHECK(!g_Gui->popups.notice.shown);
    CHECK(g_Gui->popups.bonus.shown);
    CHECK(g_Gui->popups.bonus.pos.x == 104.0f);
    GuiSetup_Run(70);
    CHECK(!g_Gui->popups.bonus.shown);
    CHECK(g_Gui->popups.spell_bonus.shown);
    GuiSetup_Run(30);
    CHECK(!g_Gui->popups.spell_bonus.shown);
    GuiSetup_TearDown();
}

// Translator notes

// Builds a script of auto lines: a box of first and second, a wait of 2
// frames, then a box of third.
static void M_AutoLines(
    MSG_BUILDER *const msg, const char *const first, const char *const second,
    const char *const third)
{
    MsgBuilder_Init(msg);
    const int32_t s = MsgBuilder_BeginScript(msg);
    GuiSetup_OpText(msg, s, 0, MSG_OP_TEXT, first);
    GuiSetup_OpText(msg, s, 0, MSG_OP_TEXT, second);
    MsgBuilder_OpInt(msg, s, 0, MSG_OP_WAIT, 2);
    GuiSetup_OpText(msg, s, 0, MSG_OP_TEXT, third);
    MsgBuilder_Op(msg, s, 0, MSG_OP_HALT);
}

// Sets up stage 1 of the barrier team with msg as its dialogue file and
// the notes started.
static void M_SetUpNotes(const char *const case_name, const MSG_BUILDER *msg)
{
    GuiSetup_WriteData(case_name, msg);
    GuiSetup_Start(STAGE_1);
    Th08Notes_Start("");
    CHECK(Result_Log(Gui_Register(GuiSetup_Calc), LOG_LEVEL_ERROR));
}

static void M_TearDownNotes(void)
{
    GuiSetup_TearDown();
    Th08Notes_Stop();
}

TEST(a_note_shows_with_its_auto_line_until_a_line_that_removes_it)
{
    MSG_BUILDER msg;
    M_AutoLines(
        &msg, "A",
        "B\x14"
        "A note",
        "\x15"
        "C");
    M_SetUpNotes("auto_note", &msg);
    Gui_StartMsg(0);
    GuiSetup_Run(1);
    CHECK(Th08Notes_Shows());
    GuiSetup_Run(2);
    CHECK_EQ_INT(g_Gui->msg.pc, 4);
    CHECK(!Th08Notes_Shows());
    M_TearDownNotes();
}

TEST(a_line_that_does_not_remove_the_note_keeps_it)
{
    MSG_BUILDER msg;
    M_AutoLines(&msg, "a", "b", "c");
    M_SetUpNotes("kept_note", &msg);
    Note_Show(
        "\x14"
        "A note");
    Gui_StartMsg(0);
    GuiSetup_Run(3);
    CHECK_EQ_INT(g_Gui->msg.pc, 4);
    CHECK(Th08Notes_Shows());
    M_TearDownNotes();
}
