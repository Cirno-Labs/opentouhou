#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th10/th10_anm_builder.h"
#include "tests/th10/th10_data.h"
#include "tests/th10/th10_ecl_builder.h"
#include "tests/th10/th10_msg_builder.h"
#include "th10/anm.h"
#include "th10/buttons.h"
#include "th10/enemy/ecl/file.h"
#include "th10/game_time.h"
#include "th10/gui.h"
#include "th10/progress.h"
#include "th10/scene.h"
#include "th10/session.h"

#include "core/base/memory.h"
#include "core/base/utils.h"
#include "stg/chain.h"

#define M_SPRITE_COUNT 0x30
#define M_DIGIT 8
#define M_FAITH_DIGIT 0x1e

// Counts the scripts of front.anm, which reach the bosses' names.
#define M_SCRIPT_COUNT 0x8e

#define M_TEXT_SLOT 0 // text.anm

// Numbers the script of stage 1's boss title.
#define M_BOSS_TITLE_SCRIPT 0x0d

static char *m_Directory;
static ANM_BUILDER m_Builder;

static void M_AddScript(ANM_BUILDER_ANM *const anm, const int32_t id)
{
    const uint32_t args[1] = { 0 };
    const int32_t script = AnmBuilder_BeginScript(anm, id);
    AnmBuilder_Instr(anm, script, 3, 0, 0, args, 1);
    AnmBuilder_Instr(anm, script, 63, 0, 0, args, 0);
    AnmBuilder_End(anm, script);
}

// Writes stage 1's enemy script, which lists enemy.anm and stgenm01.anm,
// and both of them from m_Builder.
static void M_WriteEnemyFiles(void)
{
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "enemy.anm");
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "stgenm01.anm");
    static uint8_t bytes[1024];
    const TH10_ECL_INSTR body[] = { { .opcode = ECL_OP_RETURN } };
    const TH10_ECL_SUB subs[] = { { "main", body, 1 } };
    const char *const anms[] = { "enemy.anm", "stgenm01.anm" };
    const size_t size = Th10Ecl_BuildListing(
        bytes, sizeof(bytes), anms, 2, nullptr, 0, subs, 1);
    Th10Data_WriteFile(m_Directory, "stage01.ecl", bytes, size);
}

// Writes front.anm, whose sprites are 8 by 8 pixels and whose scripts
// show sprite 0 and stop, text.anm, the logos of stages 1, 6 and Extra
// and stage 1's enemy files with scripts 0 to M_BOSS_TITLE_SCRIPT, and
// stage 1's enemy script. The scripts of front.anm fill as many entries
// as they need, which number them on from the last.
static void M_WriteFiles(void)
{
    AnmBuilder_Init(&m_Builder);
    ANM_BUILDER_ANM *front = AnmBuilder_Add(&m_Builder, 512, 16, "@");
    for (int32_t i = 0; i < M_SPRITE_COUNT; i++) {
        AnmBuilder_AddSprite(front, i, (float)i * 8.0f, 0.0f, 8.0f, 8.0f);
    }
    for (int32_t i = 0; i < M_SCRIPT_COUNT; i++) {
        if (i != 0 && i % ANM_BUILDER_MAX_SCRIPTS == 0) {
            front = AnmBuilder_Add(&m_Builder, 16, 16, "@");
        }
        M_AddScript(front, i);
    }
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "front.anm");
    AnmBuilder_Init(&m_Builder);
    ANM_BUILDER_ANM *const logo = AnmBuilder_Add(&m_Builder, 16, 16, "@");
    AnmBuilder_AddSprite(logo, 0, 0.0f, 0.0f, 8.0f, 8.0f);
    for (int32_t i = 0; i <= M_BOSS_TITLE_SCRIPT; i++) {
        M_AddScript(logo, i);
    }
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "text.anm");
    static const char *const logos[] = {
        "st01logo.anm",
        "st02logo.anm",
        "st06logo.anm",
        "st07logo.anm",
    };
    for (size_t i = 0; i < ARRAY_SIZE(logos); i++) {
        AnmBuilder_WriteFile(&m_Builder, m_Directory, logos[i]);
    }
    M_WriteEnemyFiles();
}

// Writes the files, with the dialogue file of each of builders under the
// name of the same index, and starts the game with high_score.
static void M_SetupMsgFiles(
    const char *const case_name, const int32_t high_score,
    TH10_MSG_BUILDER *const *const builders, const char *const *const names,
    const int32_t count)
{
    static const TH10_DATA_FILE version = { "th10_0100a.ver", "0100a" };
    m_Directory = TestDir_Prepare(case_name);
    Th10Data_WriteArchive(m_Directory, &version, 1);
    M_WriteFiles();
    for (int32_t i = 0; i < count; i++) {
        MsgBuilder_WriteFile(builders[i], m_Directory, names[i]);
    }
    CHECK(Result_Log(Th10Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    Session_Reset();
    Session_StartGame(high_score, 0);
}

// Sets up with b's dialogue file as name.
static void M_SetupMsg(
    const char *const case_name, const int32_t high_score,
    TH10_MSG_BUILDER *const b, const char *const name)
{
    M_SetupMsgFiles(case_name, high_score, &b, &name, 1);
}

// Sets up with Reimu's stage 1 dialogue file of one script that ends.
static void M_Setup(const char *const case_name, const int32_t high_score)
{
    TH10_MSG_BUILDER b;
    MsgBuilder_Init(&b, 1);
    MsgBuilder_Instr(&b, 0, GUI_MSG_OP_END, nullptr, 0);
    M_SetupMsg(case_name, high_score, &b, "st01_00.msg");
}

static void M_Register(void)
{
    CHECK(Result_Log(Gui_Register(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Gui_RegisterDraw(), LOG_LEVEL_ERROR));
}

static void M_Teardown(void)
{
    Gui_RemoveDraw();
    Gui_Remove();
    Chain_Shutdown();
    Anm_Shutdown();
    Th10Data_Unmount();
    Mem_Free(m_Directory);
}

// Runs frames calcs, each after the score's update, as the gameplay runs
// it before the interface.
static void M_Run(const int32_t frames)
{
    for (int32_t i = 0; i < frames; i++) {
        Gui_UpdateScore();
        Chain_RunCalc();
    }
}

// Checks that row shows value, from the ones up.
static void M_CheckRow(const GUI_SCORE_ROW *const row, int32_t value)
{
    for (int32_t i = 0; i < GUI_SCORE_DIGITS; i++) {
        CHECK_EQ_INT(row->digits[i].sprite, M_DIGIT + value % 10);
        value /= 10;
    }
}

TEST(the_panel_shows_the_lives_and_the_power)
{
    M_Setup("gui_lives_power", 0);
    Session_SetPower(47);
    M_Register();
    CHECK(g_GuiDraw->lives[0].shown);
    CHECK(g_GuiDraw->lives[1].shown);
    CHECK(!g_GuiDraw->lives[2].shown);
    CHECK_EQ_INT(g_GuiDraw->power[0].sprite, M_DIGIT + 2);
    CHECK_EQ_INT(g_GuiDraw->power[2].sprite, M_DIGIT + 3);
    CHECK_EQ_INT(g_GuiDraw->power[3].sprite, M_DIGIT + 5);
    Session_SetPower(SESSION_POWER_MAX);
    Session_LoseLife();
    M_Run(1);
    CHECK(g_GuiDraw->lives[0].shown);
    CHECK(!g_GuiDraw->lives[1].shown);
    CHECK_EQ_INT(g_GuiDraw->power[0].sprite, M_DIGIT + 5);
    CHECK_EQ_INT(g_GuiDraw->power[2].sprite, M_DIGIT);
    CHECK_EQ_INT(g_GuiDraw->power[3].sprite, M_DIGIT);
    M_Teardown();
}

TEST(the_panel_shows_the_faith_from_its_highest_digit)
{
    M_Setup("gui_faith", 0);
    Session_SetFaith(123450);
    M_Register();
    M_Run(1);
    for (int32_t i = 0; i < GUI_FAITH_DIGITS; i++) {
        CHECK_EQ_INT(g_GuiDraw->faith.digits[i].sprite, M_FAITH_DIGIT + 1 + i);
    }
    M_Teardown();
}

TEST(the_score_shown_climbs_by_a_32nd_of_the_difference)
{
    M_Setup("gui_score_climb", 0);
    M_Register();
    Session_AddScore(3200);
    M_Run(1);
    CHECK_EQ_INT(g_Gui->displayed_score, 100);
    M_CheckRow(&g_GuiDraw->score, 100);
    M_Run(31);
    CHECK_EQ_INT(g_Gui->displayed_score, 3200);
    CHECK_EQ_INT(g_Gui->score_velocity, 0);
    M_CheckRow(&g_GuiDraw->score, 3200);
    M_Teardown();
}

// Returns whether a VM runs the first stage's caption, script 79 of
// front.anm.
// Finds the VM of front.anm's script, nullptr for none.
static const ANM_VM *M_FindCaption(const int32_t script)
{
    for (ANM_ID id = 1; id < 0x400; id++) {
        const ANM_VM *const vm = Anm_Find(id);
        if (vm != nullptr && vm->file == GUI_SLOT
            && vm->script_index == script) {
            return vm;
        }
    }
    return nullptr;
}

static bool M_HasFirstStageCaption(void)
{
    return M_FindCaption(79) != nullptr;
}

// An extend does not keep it out, as in the original (0x00413bc0).
TEST(the_first_stage_caption_shows_outside_replays_before_a_continue)
{
    M_Setup("gui_first_stage", 0);
    Session_Extend();
    M_Register();
    Gui_StartStage();
    CHECK(M_HasFirstStageCaption());
    M_Teardown();
    M_Setup("gui_first_stage_replay", 0);
    Session_SetReplay(true);
    M_Register();
    Gui_StartStage();
    CHECK(!M_HasFirstStageCaption());
    M_Teardown();
    M_Setup("gui_first_stage_continue", 0);
    Session_Continue();
    M_Register();
    Gui_StartStage();
    CHECK(!M_HasFirstStageCaption());
    M_Teardown();
}

// The difficulty caption of a normal run is script 103 of front.anm,
// which interrupt 3 moves to the top of the play area (0x00413bc0). A
// retry shows it again; only a stage switch clears 0x00491fc4.
TEST(the_difficulty_caption_blinks_but_after_a_cleared_stage)
{
    M_Setup("gui_difficulty_caption", 0);
    M_Register();
    Gui_StartStage();
    const ANM_VM *const caption = M_FindCaption(102 + DIFFICULTY_NORMAL);
    CHECK(caption != nullptr);
    CHECK_EQ_INT(caption->pending_interrupt, 3);
    CHECK(M_FindCaption(107 + DIFFICULTY_NORMAL) != nullptr);
    M_Teardown();
    M_Setup("gui_difficulty_caption_next_stage", 0);
    Session_SetStageCleared(true);
    M_Register();
    Gui_StartStage();
    CHECK(M_FindCaption(102 + DIFFICULTY_NORMAL) == nullptr);
    CHECK(M_FindCaption(107 + DIFFICULTY_NORMAL) != nullptr);
    M_Teardown();
}

TEST(the_score_climbs_in_its_update_and_the_calc_shows_it)
{
    M_Setup("gui_score_update", 0);
    M_Register();
    Session_AddScore(3200);
    Chain_RunCalc();
    CHECK_EQ_INT(g_Gui->displayed_score, 0);
    M_CheckRow(&g_GuiDraw->score, 0);
    Gui_UpdateScore();
    CHECK_EQ_INT(g_Gui->displayed_score, 100);
    M_CheckRow(&g_GuiDraw->score, 0);
    Chain_RunCalc();
    M_CheckRow(&g_GuiDraw->score, 100);
    M_Teardown();
}

TEST(the_score_shown_raises_the_high_score_once_past_it)
{
    M_Setup("gui_high_score", 150);
    M_Register();
    M_Run(1);
    M_CheckRow(&g_GuiDraw->high, 150);
    Session_AddScore(3200);
    M_Run(1);
    CHECK_EQ_INT(g_Session->score.high, 150);
    M_Run(1);
    CHECK_EQ_INT(g_Session->score.high, 200);
    M_CheckRow(&g_GuiDraw->high, 200);
    M_Teardown();
}

TEST(the_score_shown_gives_an_extend_at_its_score)
{
    M_Setup("gui_extend", 0);
    M_Register();
    Session_AddScore(2000000 - 1);
    M_Run(60);
    CHECK_EQ_INT(g_Gui->displayed_score, 2000000 - 1);
    CHECK_EQ_INT(g_Session->player.lives, 2);
    Session_AddScore(1);
    M_Run(1);
    CHECK_EQ_INT(g_Session->player.lives, 3);
    CHECK_EQ_INT(g_Session->player.extends, 1);
    CHECK(g_Gui->banner != 0);
    M_Run(1);
    CHECK(g_GuiDraw->lives[2].shown);
    M_Teardown();
}

TEST(a_practice_gives_no_extends)
{
    M_Setup("gui_practice", 0);
    Session_SetPractice(true);
    M_Register();
    Session_AddScore(2000000);
    M_Run(60);
    CHECK_EQ_INT(g_Session->player.extends, 0);
    M_Teardown();
}

TEST(a_popup_holds_its_digits_from_the_ones_up)
{
    M_Setup("gui_popup_digits", 0);
    CHECK(Result_Log(Gui_RegisterPopups(), LOG_LEVEL_ERROR));
    const VEC3 pos = { 10.0f, 20.0f, 0.0f };
    Gui_ShowPopup(1230, pos, 0xff00ff00u);
    Gui_ShowPopup(0, pos, 0xffffffffu);
    Gui_ShowPopup(-5, pos, 0xffffffffu);
    const GUI_POPUP *const popups = g_GuiPopups->popups;
    CHECK(popups[0].active);
    CHECK_EQ_INT(popups[0].length, 4);
    CHECK_EQ_INT(popups[0].glyphs[0], 0);
    CHECK_EQ_INT(popups[0].glyphs[1], 3);
    CHECK_EQ_INT(popups[0].glyphs[3], 1);
    CHECK_EQ_INT(popups[1].length, 1);
    CHECK_EQ_INT(popups[1].glyphs[0], 0);
    CHECK_EQ_INT(popups[2].length, 1);
    CHECK_EQ_INT(popups[2].glyphs[0], 10);
    CHECK_EQ_INT(g_GuiPopups->next, 3);
    Gui_RemovePopups();
    M_Teardown();
}

TEST(a_popup_rises_for_60_frames_and_ends)
{
    M_Setup("gui_popup_rise", 0);
    CHECK(Result_Log(Gui_RegisterPopups(), LOG_LEVEL_ERROR));
    const VEC3 pos = { 10.0f, 20.0f, 0.0f };
    Gui_ShowPopup(100, pos, 0xffffffffu);
    M_Run(60);
    const GUI_POPUP *const popup = &g_GuiPopups->popups[0];
    CHECK(popup->active);
    CHECK(popup->pos.y == -10.0f);
    M_Run(1);
    CHECK(!popup->active);
    Gui_RemovePopups();
    M_Teardown();
}

TEST(the_popups_wrap_before_the_last_three)
{
    M_Setup("gui_popup_wrap", 0);
    CHECK(Result_Log(Gui_RegisterPopups(), LOG_LEVEL_ERROR));
    const VEC3 pos = {};
    for (int32_t i = 0; i < 0x2d0; i++) {
        Gui_ShowPopup(1, pos, 0xffffffffu);
    }
    CHECK(!g_GuiPopups->popups[0x2d0].active);
    Gui_ShowPopup(7, pos, 0xffffffffu);
    CHECK_EQ_INT(g_GuiPopups->popups[0].glyphs[0], 7);
    CHECK_EQ_INT(g_GuiPopups->next, 1);
    Gui_RemovePopups();
    M_Teardown();
}

// Sets up with b as Reimu's stage 1 dialogue file, registers the
// interface and starts script 0.
static void M_StartScript(
    const char *const case_name, TH10_MSG_BUILDER *const b)
{
    M_SetupMsg(case_name, 0, b, "st01_00.msg");
    M_Register();
    CHECK(Result_Log(Gui_StartMsg(0), LOG_LEVEL_ERROR));
}

static GUI_RESULT M_UpdateMsg(const BUTTONS_SAMPLE input)
{
    Buttons_Latch(&input);
    Buttons_Update();
    Buttons_TakeLive();
    return Gui_Update();
}

TEST(marisa_loads_her_own_dialogue_file)
{
    TH10_MSG_BUILDER b;
    MsgBuilder_Init(&b, 2);
    MsgBuilder_Instr(&b, 0, GUI_MSG_OP_END, nullptr, 0);
    MsgBuilder_NextScript(&b);
    MsgBuilder_Instr(&b, 0, GUI_MSG_OP_END, nullptr, 0);
    M_SetupMsg("gui_marisa", 0, &b, "st01_01.msg");
    Session_SetCharacter(CHARACTER_MARISA);
    M_Register();
    CHECK(Result_Log(Gui_StartMsg(1), LOG_LEVEL_ERROR));
    CHECK(Gui_IsMsgRunning());
    CHECK_EQ_INT(g_Gui->msg.progress, 2);
    M_Teardown();
}

TEST(a_bad_dialogue_file_fails_the_register)
{
    TH10_MSG_BUILDER b;
    MsgBuilder_Init(&b, 1);
    MsgBuilder_Instr(&b, 0, GUI_MSG_OP_COUNT, nullptr, 0);
    M_SetupMsg("gui_bad_msg", 0, &b, "st01_00.msg");
    CHECK(!IS_OK(Gui_Register()));
    M_Teardown();
}

TEST(a_script_past_the_file_fails_to_start)
{
    M_Setup("gui_bad_index", 0);
    M_Register();
    CHECK(!IS_OK(Gui_StartMsg(1)));
    CHECK(!IS_OK(Gui_StartMsg(-1)));
    CHECK(!Gui_IsMsgRunning());
    M_Teardown();
}

TEST(the_boss_title_shows_from_the_second_listed_anm)
{
    TH10_MSG_BUILDER b;
    MsgBuilder_Init(&b, 1);
    MsgBuilder_Instr(&b, 0, GUI_MSG_OP_BOSS_TITLE, nullptr, 0);
    MsgBuilder_Instr(&b, 2, GUI_MSG_OP_END, nullptr, 0);
    M_SetupMsg("gui_msg_boss_title", 0, &b, "st01_00.msg");
    CHECK(Result_Log(EnemyEcl_Load(STAGE_1), LOG_LEVEL_ERROR));
    M_Register();
    CHECK(Result_Log(Gui_StartMsg(0), LOG_LEVEL_ERROR));
    const BUTTONS_SAMPLE none = {};
    M_UpdateMsg(none);
    const ANM_VM *const title = Anm_Find(g_Gui->msg.boss_title);
    CHECK(title != nullptr);
    CHECK_EQ_INT(title->file, EnemyEcl_GetAnmSlot(2));
    CHECK_EQ_INT(title->file, ECL_ANM_SLOT_FIRST_LISTED + 1);
    EnemyEcl_Free();
    M_Teardown();
}

// Finds the VM of the stage's logo ANM's script, nullptr for none.
static const ANM_VM *M_FindLogoScript(const int32_t script)
{
    for (ANM_ID id = 1; id < 0x400; id++) {
        const ANM_VM *const vm = Anm_Find(id);
        if (vm != nullptr && vm->file == GUI_LOGO_SLOT
            && vm->script_index == script) {
            return vm;
        }
    }
    return nullptr;
}

// A practice shows the stage logo and no demo sign, front.anm's script
// 113; a demo shows no logo, as in the original (0x00413bc0).
TEST(a_practice_shows_the_stage_logo_and_a_demo_none)
{
    M_Setup("gui_practice_logo", 0);
    Session_SetPractice(true);
    M_Register();
    Gui_StartStage();
    CHECK(M_FindLogoScript(0) != nullptr);
    CHECK(M_FindCaption(113) == nullptr);
    M_Teardown();
    M_Setup("gui_demo_logo", 0);
    Session_SetDemo(true);
    M_Register();
    Gui_StartStage();
    CHECK(M_FindLogoScript(0) == nullptr);
    M_Teardown();
}

TEST(the_boss_music_shows_its_title_from_the_logo)
{
    TH10_MSG_BUILDER b;
    MsgBuilder_Init(&b, 1);
    MsgBuilder_Instr(&b, 0, GUI_MSG_OP_BOSS_MUSIC, nullptr, 0);
    MsgBuilder_Instr(&b, 2, GUI_MSG_OP_END, nullptr, 0);
    M_StartScript("gui_msg_boss_music", &b);
    CHECK(M_FindLogoScript(2) == nullptr);
    const BUTTONS_SAMPLE none = {};
    M_UpdateMsg(none);
    CHECK(M_FindLogoScript(2) != nullptr);
    M_Teardown();
}

TEST(a_wait_holds_the_script_until_its_frames_pass)
{
    TH10_MSG_BUILDER b;
    MsgBuilder_Init(&b, 1);
    MsgBuilder_Instr(&b, 0, GUI_MSG_OP_FOCUS_BOSS, nullptr, 0);
    MsgBuilder_Text(&b, GUI_MSG_OP_TEXT, "a");
    MsgBuilder_Text(&b, GUI_MSG_OP_TEXT, "b");
    MsgBuilder_Value(&b, 0, GUI_MSG_OP_WAIT, 3);
    MsgBuilder_Instr(&b, 5, GUI_MSG_OP_RELEASE_TIMELINE, nullptr, 0);
    MsgBuilder_Instr(&b, 5, GUI_MSG_OP_STAGE_CLEAR, nullptr, 0);
    MsgBuilder_Instr(&b, 6, GUI_MSG_OP_END, nullptr, 0);
    M_StartScript("gui_msg_wait", &b);
    CHECK(Gui_IsMsgRunning());
    CHECK_EQ_INT(g_Gui->msg.progress, 1);
    const BUTTONS_SAMPLE none = {};
    M_UpdateMsg(none);
    CHECK_EQ_INT(g_Gui->msg.speaker, GUI_MSG_SIDE_BOSS);
    CHECK(!g_Gui->msg.second_line_next);
    CHECK_EQ_INT(g_Gui->msg.pc, 3);
    M_UpdateMsg(none);
    CHECK_EQ_INT(g_Gui->msg.pc, 3);
    M_UpdateMsg(none);
    CHECK_EQ_INT(g_Gui->msg.pc, 4);
    for (int32_t i = 0; i < 4; i++) {
        CHECK(!M_UpdateMsg(none).stage_cleared);
    }
    CHECK(M_UpdateMsg(none).stage_cleared);
    CHECK(g_Gui->caption != 0);
    const SCORE_RECORD *const record =
        Progress_GetRecord(g_Session->run.character, g_Session->run.shot_type);
    const PRACTICE_SCORE *const practice =
        &record->practice[g_Session->run.difficulty][0];
    CHECK(practice->open && practice->cleared);
    CHECK_EQ_INT(g_Gui->msg.release_frames, 1);
    const GUI_RESULT result = M_UpdateMsg(none);
    CHECK(result.msg_ended);
    CHECK(!Gui_IsMsgRunning());
    CHECK_EQ_INT(g_Gui->msg.progress, 0);
    M_Teardown();
}

TEST(the_lines_come_from_text_anm_placed_by_their_offset)
{
    TH10_MSG_BUILDER b;
    MsgBuilder_Init(&b, 1);
    MsgBuilder_Instr(&b, 0, GUI_MSG_OP_FOCUS_BOSS, nullptr, 0);
    MsgBuilder_Instr(&b, 1, GUI_MSG_OP_END, nullptr, 0);
    M_SetupMsg("gui_msg_lines", 0, &b, "st01_00.msg");
    CHECK(Result_Log(Anm_LoadCached(M_TEXT_SLOT, "text.anm"), LOG_LEVEL_ERROR));
    M_Register();
    CHECK(Result_Log(Gui_StartMsg(0), LOG_LEVEL_ERROR));
    M_UpdateMsg((BUTTONS_SAMPLE) {});
    for (int32_t i = 0; i < 2; i++) {
        const ANM_VM *const vm = Anm_Find(g_Gui->msg.lines[i]);
        CHECK(vm != nullptr);
        CHECK_EQ_INT(vm->file, M_TEXT_SLOT);
        CHECK_EQ_INT(vm->script_index, i);
        CHECK(vm->pos_offset.x == 24.0f && vm->pos.x == 0.0f);
    }
    M_Teardown();
}

TEST(the_end_of_a_stage_removes_a_running_dialogue)
{
    TH10_MSG_BUILDER b;
    MsgBuilder_Init(&b, 1);
    MsgBuilder_Value(&b, 0, GUI_MSG_OP_WAIT, 1000);
    MsgBuilder_Instr(&b, 1, GUI_MSG_OP_END, nullptr, 0);
    M_SetupMsg("gui_msg_end_stage", 0, &b, "st01_00.msg");
    CHECK(Result_Log(Anm_LoadCached(M_TEXT_SLOT, "text.anm"), LOG_LEVEL_ERROR));
    M_Register();
    CHECK(Result_Log(Gui_StartMsg(0), LOG_LEVEL_ERROR));
    M_UpdateMsg((BUTTONS_SAMPLE) {});
    const ANM_ID line = g_Gui->msg.lines[0];
    CHECK(Anm_Find(line) != nullptr);
    Gui_EndStage();
    Anm_UpdatePrimary();
    Anm_UpdateSecondary();
    CHECK(Anm_Find(line) == nullptr);
    CHECK_EQ_INT(g_Gui->msg.lines[0], 0);
    CHECK_EQ_INT(g_Gui->msg.lines[1], 0);
    M_Teardown();
}

TEST(a_next_stage_keeps_the_stage_clear_caption)
{
    // Reimu's stage 2 file is there for the next stage's interface.
    TH10_MSG_BUILDER stage_1;
    TH10_MSG_BUILDER stage_2;
    TH10_MSG_BUILDER *const builders[] = { &stage_1, &stage_2 };
    for (int32_t i = 0; i < 2; i++) {
        MsgBuilder_Init(builders[i], 1);
        MsgBuilder_Instr(builders[i], 0, GUI_MSG_OP_STAGE_CLEAR, nullptr, 0);
        MsgBuilder_Instr(builders[i], 1, GUI_MSG_OP_END, nullptr, 0);
    }
    static const char *const names[] = { "st01_00.msg", "st02_00.msg" };
    M_SetupMsgFiles("gui_next_stage", 0, builders, names, 2);
    M_Register();
    CHECK(Result_Log(Gui_StartMsg(0), LOG_LEVEL_ERROR));
    const BUTTONS_SAMPLE none = {};
    CHECK(M_UpdateMsg(none).stage_cleared);
    // The clear moves the run on to stage 2 at once, before gameplay ends
    // stage 1.
    CHECK_EQ_INT(g_Session->run.stage, STAGE_2);
    const ANM_ID caption = g_Gui->caption;
    CHECK(caption != 0);
    Gui_EndStage();
    Session_SetStageCleared(true);
    CHECK(Result_Log(Gui_LoadStage(), LOG_LEVEL_ERROR));
    Gui_StartStage();
    CHECK(g_Gui->caption == caption);
    CHECK(Anm_Find(caption) != nullptr);
    // The next stage's first calc ends it, as it ends a spell card's.
    Gui_EndCaption();
    CHECK_EQ_INT(Anm_Find(caption)->pending_interrupt, 1);
    CHECK_EQ_INT(g_Gui->timer.current, 0);
    CHECK(!Gui_IsMsgRunning());
    M_Teardown();
}

TEST(the_shoot_button_ends_a_wait)
{
    TH10_MSG_BUILDER b;
    MsgBuilder_Init(&b, 1);
    MsgBuilder_Value(&b, 0, GUI_MSG_OP_WAIT, 600);
    MsgBuilder_Instr(&b, 0, GUI_MSG_OP_END, nullptr, 0);
    M_StartScript("gui_msg_shoot", &b);
    const BUTTONS_SAMPLE none = {};
    const BUTTONS_SAMPLE shoot = { .shoot = true };
    CHECK(!M_UpdateMsg(none).msg_ended);
    CHECK(!M_UpdateMsg(none).msg_ended);
    CHECK(M_UpdateMsg(shoot).msg_ended);
    M_Teardown();
}

TEST(the_skip_button_hurries_a_skippable_script)
{
    TH10_MSG_BUILDER b;
    MsgBuilder_Init(&b, 1);
    MsgBuilder_Value(&b, 0, GUI_MSG_OP_SKIPPABLE, 1);
    MsgBuilder_Instr(&b, 100, GUI_MSG_OP_END, nullptr, 0);
    M_StartScript("gui_msg_skip", &b);
    const BUTTONS_SAMPLE skip = { .skip = true };
    CHECK(!M_UpdateMsg(skip).msg_ended);
    CHECK(g_Gui->msg.skippable);
    CHECK(M_UpdateMsg(skip).msg_ended);
    M_Teardown();
}

static void M_ShowBoss(const float health, const int32_t life_to_interrupt)
{
    Gui_ShowBoss();
    Gui_ShowBossHealth(health);
    Gui_ShowBossMarker(0.0f, life_to_interrupt, false);
}

TEST(the_boss_gauge_climbs_by_a_40th_to_the_health)
{
    M_Setup("gui_boss_gauge", 0);
    M_Register();
    M_ShowBoss(0.5f, 1000);
    M_Run(1);
    CHECK(g_Gui->boss.gauge == 0.025f);
    M_Run(20);
    CHECK(g_Gui->boss.gauge == 0.5f);
    M_ShowBoss(0.25f, 1000);
    M_Run(1);
    CHECK(g_Gui->boss.gauge == 0.25f);
    M_Teardown();
}

TEST(the_boss_shows_its_name_and_a_star_for_each_life)
{
    M_Setup("gui_boss_name", 0);
    M_Register();
    Gui_ShowBossLives(3);
    M_ShowBoss(1.0f, 1000);
    M_Run(1);
    CHECK(g_Gui->boss.name != 0);
    CHECK(g_Gui->boss.stars[2] != 0);
    CHECK(g_Gui->boss.stars[3] == 0);
    Gui_ShowBossLives(1);
    M_Run(1);
    CHECK(g_Gui->boss.stars[0] != 0);
    CHECK(g_Gui->boss.stars[1] == 0);
    M_Teardown();
}

TEST(hiding_the_boss_lets_its_name_go_and_empties_the_gauge)
{
    M_Setup("gui_boss_hide", 0);
    M_Register();
    Gui_ShowBossSection(0, 0.5f, 0);
    M_ShowBoss(1.0f, 1000);
    M_Run(2);
    Gui_HideBoss();
    M_Run(1);
    CHECK(g_Gui->boss.name == 0);
    CHECK(g_Gui->boss.gauge == 0.0f);
    CHECK(g_Gui->boss.sections[0].ratio == 0.0f);
    M_Teardown();
}

TEST(the_timer_shows_the_seconds_and_turns_at_ten)
{
    M_Setup("gui_boss_timer", 0);
    M_Register();
    M_ShowBoss(1.0f, 1000);
    Gui_ShowBossSeconds(12);
    M_Run(1);
    CHECK_EQ_INT(g_GuiDraw->timer[0].sprite, M_DIGIT + 1);
    CHECK_EQ_INT(g_GuiDraw->timer[1].sprite, M_DIGIT + 2);
    CHECK_EQ_INT(g_GuiDraw->timer[0].pending_interrupt, 7);
    M_Run(1);
    Gui_ShowBossSeconds(10);
    M_Run(1);
    CHECK_EQ_INT(g_GuiDraw->timer[1].sprite, M_DIGIT);
    CHECK_EQ_INT(g_GuiDraw->timer[0].pending_interrupt, 8);
    M_Teardown();
}

TEST(a_dialogue_hides_the_boss_bar_and_holds_the_timer)
{
    TH10_MSG_BUILDER b;
    MsgBuilder_Init(&b, 1);
    MsgBuilder_Instr(&b, 2, GUI_MSG_OP_END, nullptr, 0);
    M_StartScript("gui_msg_boss", &b);
    M_ShowBoss(1.0f, 1000);
    Gui_ShowBossSeconds(12);
    const BUTTONS_SAMPLE none = {};
    M_UpdateMsg(none);
    CHECK(Gui_IsMsgRunning());
    CHECK(g_Gui->boss.gauge == 0.0f);
    CHECK(g_Gui->boss.name == 0);
    CHECK_EQ_INT(g_Gui->boss.shown_seconds, -1);
    M_UpdateMsg(none);
    M_UpdateMsg(none);
    CHECK(!Gui_IsMsgRunning());
    CHECK_EQ_INT(g_Gui->boss.shown_seconds, 12);
    M_UpdateMsg(none);
    CHECK(g_Gui->boss.gauge == 0.025f);
    CHECK(g_Gui->boss.name != 0);
    M_Teardown();
}

TEST(the_progress_an_enemy_sets_picks_the_boss_name)
{
    M_Setup("gui_set_progress", 0);
    M_Register();
    // Stage 1's boss, past the midboss, from progress 0x18 on.
    Gui_SetProgress(0x18);
    M_ShowBoss(1.0f, 1000);
    M_Run(1);
    const ANM_VM *const name = Anm_Find(g_Gui->boss.name);
    CHECK(name != nullptr);
    CHECK_EQ_INT(name->script_index, 0x86);
    M_Teardown();
}

TEST(a_next_stage_starts_its_progress_over)
{
    TH10_MSG_BUILDER stage_1;
    TH10_MSG_BUILDER stage_2;
    TH10_MSG_BUILDER *const builders[] = { &stage_1, &stage_2 };
    for (int32_t i = 0; i < 2; i++) {
        MsgBuilder_Init(builders[i], 1);
        MsgBuilder_Instr(builders[i], 0, GUI_MSG_OP_STAGE_CLEAR, nullptr, 0);
        MsgBuilder_Instr(builders[i], 1, GUI_MSG_OP_END, nullptr, 0);
    }
    static const char *const names[] = { "st01_00.msg", "st02_00.msg" };
    M_SetupMsgFiles("gui_next_progress", 0, builders, names, 2);
    M_Register();
    CHECK(Result_Log(Gui_StartMsg(0), LOG_LEVEL_ERROR));
    const BUTTONS_SAMPLE none = {};
    CHECK(M_UpdateMsg(none).stage_cleared);
    CHECK_EQ_INT(g_Gui->msg.progress, 1);
    Gui_EndStage();
    Session_SetStageCleared(true);
    CHECK(Result_Log(Gui_LoadStage(), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(g_Gui->msg.progress, 0);
    // Stage 2's boss shows no name before its boss's progress.
    M_ShowBoss(1.0f, 1000);
    M_Run(1);
    CHECK(g_Gui->boss.name == 0);
    M_Teardown();
}

TEST(the_marker_blinks_faster_and_fades_over_the_player)
{
    M_Setup("gui_boss_marker", 0);
    M_Register();
    M_ShowBoss(1.0f, 600);
    M_Run(1);
    CHECK_EQ_INT(g_Gui->boss.marker.pace, 1);
    CHECK(g_GuiDraw->marker.pos.x == 224.0f);
    CHECK_EQ_INT(g_GuiDraw->marker.color >> 24, 0x40);
    M_ShowBoss(1.0f, 100);
    M_Run(2);
    CHECK_EQ_INT(g_Gui->boss.marker.pace, 3);
    M_ShowBoss(1.0f, 300);
    M_Run(1);
    CHECK_EQ_INT(g_Gui->boss.marker.pace, 0);
    M_Teardown();
}

TEST(the_spell_card_bonus_hides_its_leading_zeros)
{
    M_Setup("gui_spell_bonus", 0);
    M_Register();
    Gui_ShowSpellCardBonus(1234560);
    CHECK(g_Gui->caption != 0);
    const ANM_VM *const first = Anm_Find(g_Gui->bonus_digits[0]);
    const ANM_VM *const second = Anm_Find(g_Gui->bonus_digits[1]);
    CHECK(first != nullptr && !first->shown);
    CHECK(second != nullptr && second->shown);
    CHECK_EQ_INT(second->sprite, M_DIGIT + 1);
    Gui_ShowSpellFailedPopup();
    CHECK(g_Gui->caption != 0);
    M_Teardown();
}

static RESULT M_BeginScene(const SCENE scene, const SCENE from)
{
    return OK;
}

static void M_EndScene(const SCENE next)
{
}

// Clears stage with the scene driver open on gameplay, on the game's own
// edges, and checks that scene opens delay frames after the clear.
static void M_CheckClearOpens(
    const char *const case_name, const int32_t stage, const bool practice,
    const SCENE scene, const int32_t delay)
{
    TH10_MSG_BUILDER b;
    MsgBuilder_Init(&b, 1);
    MsgBuilder_Instr(&b, 0, GUI_MSG_OP_STAGE_CLEAR, nullptr, 0);
    MsgBuilder_Instr(&b, 0, GUI_MSG_OP_END, nullptr, 0);
    const char *const name =
        Session_GetStageRoute(stage)->msg_paths[CHARACTER_REIMU];
    M_SetupMsg(case_name, 0, &b, name);
    Session_SetStage(stage);
    Session_SetPractice(practice);
    // The driver keeps a pointer to the flow, so it outlives this call.
    static SCENE_FLOW flow;
    flow = (SCENE_FLOW) {
        .edges = g_SceneFlow.edges,
        .scene_count = g_SceneFlow.scene_count,
        .first = SCENE_GAMEPLAY,
        .begin_scene = M_BeginScene,
        .end_scene = M_EndScene,
    };
    Scene_Init(&flow, &g_HeapAllocator);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    M_Register();
    CHECK(Result_Log(Gui_StartMsg(0), LOG_LEVEL_ERROR));
    const BUTTONS_SAMPLE none = {};
    CHECK(M_UpdateMsg(none).stage_cleared);
    for (int32_t i = 0; i < delay; i++) {
        CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_NOTHING);
        M_UpdateMsg(none);
    }
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    CHECK(Scene_IsOpen(scene));
    // Closes every scene, so that the next test's stage clear notifies none.
    Scene_Init(&flow, &g_HeapAllocator);
    M_Teardown();
}

TEST(a_stage_6_clear_goes_on_to_the_ending_120_frames_later)
{
    M_CheckClearOpens("gui_clear_6", STAGE_6, false, SCENE_ENDING, 120);
}

TEST(an_extra_clear_goes_on_to_the_title_for_its_name_entry)
{
    M_CheckClearOpens("gui_clear_extra", STAGE_EXTRA, false, SCENE_TITLE, 0);
}

TEST(a_practice_clear_goes_back_to_the_title)
{
    M_CheckClearOpens("gui_clear_practice", STAGE_6, true, SCENE_TITLE, 0);
}

TEST(a_new_run_drops_the_wait_for_the_ending)
{
    TH10_MSG_BUILDER b;
    MsgBuilder_Init(&b, 1);
    MsgBuilder_Instr(&b, 0, GUI_MSG_OP_STAGE_CLEAR, nullptr, 0);
    MsgBuilder_Instr(&b, 0, GUI_MSG_OP_END, nullptr, 0);
    const char *const name =
        Session_GetStageRoute(STAGE_6)->msg_paths[CHARACTER_REIMU];
    M_SetupMsg("gui_clear_restart", 0, &b, name);
    Session_SetStage(STAGE_6);
    Session_SetPractice(false);
    static SCENE_FLOW flow;
    flow = (SCENE_FLOW) {
        .edges = g_SceneFlow.edges,
        .scene_count = g_SceneFlow.scene_count,
        .first = SCENE_GAMEPLAY,
        .begin_scene = M_BeginScene,
        .end_scene = M_EndScene,
    };
    Scene_Init(&flow, &g_HeapAllocator);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    M_Register();
    CHECK(Result_Log(Gui_StartMsg(0), LOG_LEVEL_ERROR));
    const BUTTONS_SAMPLE none = {};
    CHECK(M_UpdateMsg(none).stage_cleared);
    CHECK(g_Gui->ending.pending);
    // The run ends halfway through the wait, as by a reset, and another
    // registers the interface again.
    for (int32_t i = 0; i < 60; i++) {
        M_UpdateMsg(none);
    }
    Gui_RemoveDraw();
    Gui_Remove();
    M_Register();
    CHECK(!g_Gui->ending.pending);
    CHECK_EQ_INT(g_Gui->ending.frames, 0);
    for (int32_t i = 0; i < 120; i++) {
        M_UpdateMsg(none);
        CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_NOTHING);
    }
    Scene_Init(&flow, &g_HeapAllocator);
    M_Teardown();
}
