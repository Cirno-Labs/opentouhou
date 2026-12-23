#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th10/th10_anm_builder.h"
#include "tests/th10/th10_data.h"
#include "th10/anm.h"
#include "th10/game_time.h"
#include "th10/gui.h"
#include "th10/session.h"

#include "core/base/memory.h"
#include "stg/chain.h"

#define M_SPRITE_COUNT 0x30
#define M_DIGIT 8
#define M_FAITH_DIGIT 0x1e

// Counts the scripts of front.anm, which reach the practice caption.
#define M_SCRIPT_COUNT 114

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

// Writes front.anm, whose sprites are 8 by 8 pixels and whose scripts
// show sprite 0 and stop, and st01logo.anm with scripts 0 and 1. The
// scripts of front.anm fill as many entries as they need, which number
// them on from the last.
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
    M_AddScript(logo, 0);
    M_AddScript(logo, 1);
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "st01logo.anm");
}

static void M_Setup(const char *const case_name, const int32_t high_score)
{
    static const TH10_DATA_FILE version = { "th10_0100a.ver", "0100a" };
    m_Directory = TestDir_Prepare(case_name);
    Th10Data_WriteArchive(m_Directory, &version, 1);
    M_WriteFiles();
    CHECK(Result_Log(Th10Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    Session_Reset();
    Session_StartGame(high_score, 0);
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

static void M_Run(const int32_t frames)
{
    for (int32_t i = 0; i < frames; i++) {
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
