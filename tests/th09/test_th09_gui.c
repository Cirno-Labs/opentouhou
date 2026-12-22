#include "tests/chain_probe.h"
#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/th09/th09_data.h"
#include "tests/th09/th09_menu_setup.h"
#include "th09/anm.h"
#include "th09/ascii.h"
#include "th09/buttons.h"
#include "th09/gui.h"
#include "th09/player.h"
#include "th09/playfield.h"
#include "th09/session.h"

#include "core/base/color.h"
#include "stg/chain.h"

#include <string.h>

// The frame and opcode of an instruction, then its argument size.
#define M_INSTR(time_, op_, size_) (time_), 0, (op_), (size_)
#define M_I32(value_) (value_), 0, 0, 0

static CHAIN_STATUS M_Calc(void *const arg)
{
    Gui_Update();
    return CHAIN_CONTINUE;
}

// Brings both players in and ends, as the setup's scripts do.
static const uint8_t m_Enter[] = {
    M_INSTR(0, GUI_MSG_OP_ENTER, 4), M_I32(0),
    M_INSTR(0, GUI_MSG_OP_ENTER, 4), M_I32(1),
    M_INSTR(0, GUI_MSG_OP_END, 0),
};

// Lists each triangle in play-area coordinates.
static const VEC2 m_WipeClosed[4][3] = {
    { { -144, 0 }, { 144, 0 }, { -144, 448 } },
    { { -144, 448 }, { 144, 448 }, { 144, 0 } },
    { { -144, 0 }, { -144, 448 }, { 144, 448 } },
    { { 144, 448 }, { 144, 0 }, { -144, 0 } },
};

static const VEC2 m_WipeHalf[4][3] = {
    { { -144, 0 }, { 144, 0 }, { -144, 224 } },
    { { -144, 448 }, { 144, 448 }, { 144, 224 } },
    { { -144, 0 }, { -144, 448 }, { 0, 448 } },
    { { 144, 448 }, { 144, 0 }, { 0, 0 } },
};

static const VEC2 m_WipeOpen[4][3] = {
    { { -144, 0 }, { 144, 0 }, { -144, 0 } },
    { { -144, 448 }, { 144, 448 }, { 144, 448 } },
    { { -144, 0 }, { -144, 448 }, { -144, 448 } },
    { { 144, 448 }, { 144, 0 }, { 144, 0 } },
};

// Starts a match of Reimu against Reimu on Reimu's stage. A script of
// size, when set, replaces the scripts below last of Reimu's match file,
// which both sides read.
static void M_Start(
    const char *const case_name, const uint8_t *const script, const size_t size,
    const int32_t last)
{
    MenuSetup_Start(case_name);
    if (script != nullptr) {
        static TH09_DATA_MSG_SCRIPT scripts[220];
        for (int32_t i = 0; i < 220; i++) {
            const bool replaced = i < last;
            scripts[i] = (TH09_DATA_MSG_SCRIPT) {
                .bytes = replaced ? script : m_Enter,
                .size = replaced ? size : sizeof(m_Enter),
                .weight = 0x80,
            };
        }
        MenuSetup_WriteMsg("pl00_match.msg", scripts, 220);
    }
    Session_SetMode(SESSION_MODE_MATCH);
    Session_SetCharacter(SIDE_P2, CHARACTER_REIMU);
    Session_SetStageChoice(CHARACTER_REIMU);
    Session_StartStage(true);
    Session_PickOpponent();
}

// Registers the interface and both players.
static void M_Register(void)
{
    CHECK(Result_Log(Gui_Register(M_Calc), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Gui_RegisterDraw(), LOG_LEVEL_ERROR));
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        CHECK(
            Result_Log(Player_Register(side, &g_PlayerHuman), LOG_LEVEL_ERROR));
        CHECK(Result_Log(Gui_RegisterSide(side), LOG_LEVEL_ERROR));
        CHECK(Result_Log(Gui_RegisterSideDraw(side), LOG_LEVEL_ERROR));
    }
}

static void M_Teardown(void)
{
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        Player_Remove(side);
        Gui_RemoveSide(side);
        Gui_RemoveSideDraw(side);
    }
    Gui_Remove();
    Gui_RemoveDraw();
    MenuSetup_Stop();
}

static void M_Run(const int32_t ticks)
{
    for (int32_t i = 0; i < ticks; i++) {
        Chain_RunCalc();
    }
}

// Starts the match of M_Start with the interface and both players.
static void M_Setup(
    const char *const case_name, const uint8_t *const script, const size_t size,
    const int32_t last)
{
    M_Start(case_name, script, size, last);
    M_Register();
}

// Returns the element at priority in chain, or nullptr.
static const CHAIN_ELEM *M_Find(const CHAIN_ELEM *elem, const int16_t priority)
{
    for (; elem != nullptr; elem = elem->next) {
        if (elem->priority == priority) {
            return elem;
        }
    }
    return nullptr;
}

TEST(registering_chains_the_sides_in_side_order)
{
    M_Setup("register", nullptr, 0, 0);
    const CHAIN_ELEM *const calc = M_Find(ChainProbe_GetCalc(), 0x16);
    CHECK(calc != nullptr);
    CHECK(calc->next->priority == 0x17);
    CHECK(calc->next->arg == &g_GuiSides[SIDE_P1]);
    CHECK(calc->next->next->priority == 0x18);
    CHECK(calc->next->next->arg == &g_GuiSides[SIDE_P2]);
    const CHAIN_ELEM *const draw = M_Find(ChainProbe_GetDraw(), 0x1a);
    CHECK(draw != nullptr);
    CHECK(draw->arg == &g_GuiSides[SIDE_P1]);
    CHECK(draw->next->priority == 0x1b);
    CHECK(draw->next->next->priority == 0x1c);
    CHECK(Gui_IsMsgRunning());
    CHECK_EQ_INT(g_GuiMsg->script, g_Session->story.opponent->intro_script);
    M_Teardown();
}

TEST(the_enter_op_brings_both_players_in)
{
    M_Setup("enter", nullptr, 0, 0);
    CHECK_EQ_INT(g_Players[SIDE_P1].state.value, PLAYER_WAITING);
    M_Run(1);
    CHECK_EQ_INT(g_Players[SIDE_P1].state.value, PLAYER_RESPAWNING);
    CHECK_EQ_INT(g_Players[SIDE_P2].state.value, PLAYER_RESPAWNING);
    CHECK(!Gui_IsMsgRunning());
    M_Teardown();
}

TEST(a_wait_holds_the_script_until_it_runs_out)
{
    static const uint8_t script[] = {
        M_INSTR(0, GUI_MSG_OP_WAIT, 4),  M_I32(10),
        M_INSTR(0, GUI_MSG_OP_ENTER, 4), M_I32(1),
        M_INSTR(0, GUI_MSG_OP_END, 0),
    };
    M_Setup("wait", script, sizeof(script), 220);
    M_Run(10);
    CHECK_EQ_INT(g_Players[SIDE_P2].state.value, PLAYER_WAITING);
    CHECK_EQ_INT(g_GuiMsg->wait_frames, 10);
    M_Run(1);
    CHECK_EQ_INT(g_Players[SIDE_P2].state.value, PLAYER_RESPAWNING);
    CHECK_EQ_INT(g_GuiMsg->min_wait_frames, 30);
    M_Teardown();
}

TEST(skipping_a_wait_writes_the_third_line_into_the_nameplate)
{
    static const uint8_t script[] = {
        M_INSTR(0, GUI_MSG_OP_TEXT, 2),
        0x36,
        0x7e,
        M_INSTR(0, GUI_MSG_OP_WAIT, 4),
        M_I32(60),
        M_INSTR(0, GUI_MSG_OP_TEXT, 2),
        0x36,
        0x7e,
        M_INSTR(0, GUI_MSG_OP_TEXT, 2),
        0x36,
        0x7e,
        M_INSTR(0, GUI_MSG_OP_HALT, 0),
        M_INSTR(0, GUI_MSG_OP_END, 0),
    };
    M_Setup("third_line", script, sizeof(script), 220);
    Gui_StartMsg(SIDE_P1, 0);
    Buttons_Play(SIDE_SHARED, BUTTONS_MASK_skip);
    CHECK_EQ_INT(Gui_RunMsg(), GUI_NEXT_NONE);
    CHECK_EQ_INT(g_GuiMsg->next_line, 3);
    CHECK_EQ_INT(g_GuiMsg->lines[0].script_index, 0x700);
    CHECK_EQ_INT(g_GuiMsg->lines[1].script_index, 0x701);
    CHECK_EQ_INT(g_GuiMsg->nameplate.script_index, 0x702);
    CHECK_EQ_INT(g_GuiMsg->nameplate.font_height, 24);
    M_Teardown();
}

TEST(a_script_without_its_end_fails_the_add)
{
    static const uint8_t script[] = { M_INSTR(0, GUI_MSG_OP_HALT, 0) };
    MenuSetup_Start("no_end");
    const TH09_DATA_MSG_SCRIPT scripts[1] = { { script, sizeof(script), 0 } };
    MenuSetup_WriteMsg("pl00_match.msg", scripts, 1);
    Session_SetMode(SESSION_MODE_MATCH);
    Session_SetStageChoice(CHARACTER_REIMU);
    Session_PickOpponent();
    CHECK(!Result_Ignore(Gui_Register(M_Calc)));
    CHECK(!Gui_IsMsgRunning());
    MenuSetup_Stop();
}

TEST(a_round_won_short_of_the_match_starts_the_next_round)
{
    M_Setup("next_round", nullptr, 0, 0);
    M_Run(1);
    Gui_CountRoundWin(SIDE_P1);
    CHECK(g_Gui->round.decided);
    CHECK_EQ_INT(g_Session->match.wins[SIDE_P1], 1);
    M_Run(61);
    CHECK(g_Session->match.held[SIDE_P2]);
    CHECK(g_Gui->round.next_round);
    CHECK(!Gui_IsMsgRunning());
    M_Run(100);
    CHECK_EQ_INT(g_GuiSides[SIDE_P1].wipe, GUI_WIPE_IN);
    M_Run(30);
    CHECK_EQ_INT(g_Gui->round.state, GUI_ROUND_PLAYING);
    CHECK(!g_Gui->round.decided);
    CHECK_EQ_INT(g_GuiSides[SIDE_P1].wipe, GUI_WIPE_OUT);
    CHECK_EQ_INT(g_GuiMsg->script, 201);
    CHECK_EQ_INT(g_Players[SIDE_P1].state.value, PLAYER_WAITING);
    M_Teardown();
}

static void M_CheckWipe(const VEC2 triangles[4][3], const bool opening)
{
    Gfx_BeginTick((GFX_COLOR) {});
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        const CHAIN_ELEM *const draw =
            M_Find(ChainProbe_GetDraw(), (int16_t)(0x1a + side));
        CHECK_EQ_INT(draw->callback(draw->arg), CHAIN_CONTINUE);
    }
    Gfx_EndTick();
    int32_t count = 0;
    for (int32_t i = 0; i < GfxRecorder_QuadCount(); i++) {
        const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(i);
        if (quad->texture != nullptr) {
            continue;
        }
        CHECK(triangles != nullptr);
        if (triangles == nullptr || count >= 8) {
            continue;
        }
        const SIDE_ID side = (SIDE_ID)(count / 4);
        const int32_t triangle = count % 4;
        CHECK(side < SIDE_SHARED);
        CHECK_EQ_INT(quad->state.depth_test, GFX_DEPTH_ALWAYS);
        CHECK(!quad->state.depth_write);
        CHECK_EQ_INT(quad->state.blend, GFX_BLEND_NONE);
        CHECK(quad->view.scissor_x == (side == SIDE_P1 ? 16.0f : 336.0f));
        CHECK(quad->view.scissor_y == 16.0f);
        CHECK(quad->view.scissor_width == 288.0f);
        CHECK(quad->view.scissor_height == 448.0f);
        for (int32_t j = 0; j < 4; j++) {
            const int32_t vertex = j < 3 ? j : 2;
            VEC2 expected = triangles[triangle][vertex];
            if (opening) {
                if (triangle < 2) {
                    expected.x = -expected.x;
                } else {
                    expected.y = 448.0f - expected.y;
                }
            }
            const float screen_x = side == SIDE_P1 ? 160.0f : 480.0f;
            CHECK(quad->vertices[j].position.x == expected.x + screen_x);
            CHECK(quad->vertices[j].position.y == expected.y + 16.0f);
            CHECK(quad->vertices[j].position.z == 0.0f);
            CHECK_EQ_INT(quad->vertices[j].color.alpha, 255);
            CHECK_EQ_INT(quad->vertices[j].color.red, 0);
            CHECK_EQ_INT(quad->vertices[j].color.green, 0);
            CHECK_EQ_INT(quad->vertices[j].color.blue, 0);
        }
        count++;
    }
    CHECK_EQ_INT(count, triangles == nullptr ? 0 : 8);
}

static void M_RunSideHud(const int32_t frames)
{
    for (int32_t i = 0; i < frames; i++) {
        for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
            const CHAIN_ELEM *const calc =
                M_Find(ChainProbe_GetCalc(), (int16_t)(0x17 + side));
            CHECK_EQ_INT(calc->callback(calc->arg), CHAIN_CONTINUE);
        }
    }
}

// Moves P1's enemy marker to x, draws a tick of the shared interface and
// returns the index of the marker's quad.
static int32_t M_DrawMarker(const float x)
{
    Gui_ShowEnemyMarker(SIDE_P1, (VEC3) { x, 100.0f, 0.0f });
    Gfx_BeginTick((GFX_COLOR) {});
    const CHAIN_ELEM *const draw = M_Find(ChainProbe_GetDraw(), 0x1c);
    CHECK_EQ_INT(draw->callback(draw->arg), CHAIN_CONTINUE);
    Gfx_EndTick();
    const ANM_VM *const marker = &g_Gui->enemy_markers[SIDE_P1];
    const uint64_t id = (uint64_t)marker->presentation_generation << 32;
    int32_t index = -1;
    for (int32_t i = 0; i < GfxRecorder_QuadCount(); i++) {
        if (GfxRecorder_QuadId(i) == id) {
            index = i;
        }
    }
    CHECK(index >= 0);
    return index;
}

TEST(the_enemy_marker_blends_between_ticks)
{
    M_Start("marker_blend", nullptr, 0, 0);
    // The markers run script 0, which the game's ascii.anm holds.
    CHECK(Result_Log(Anm_Load(ANM_SLOT_ASCII, "text.anm", 0), LOG_LEVEL_ERROR));
    M_Register();
    Playfield_Reset();
    // The script shows the markers' sprite on the first frame.
    M_Run(1);
    int32_t index = M_DrawMarker(-50.0f);
    const float old = GfxRecorder_Quad(index)->vertices[0].position.x;
    index = M_DrawMarker(-30.0f);
    const float now = GfxRecorder_Quad(index)->vertices[0].position.x;
    CHECK(now == old + 20.0f);
    CHECK(GfxRecorder_Blend(0.5f, index)[0].position.x == old + 10.0f);
    M_Teardown();
}

TEST(round_wipes_cover_each_play_area_then_open_in_reverse)
{
    M_Setup("wipe_draw", nullptr, 0, 0);
    Playfield_Reset();
    M_CheckWipe(nullptr, false);
    M_Run(1);
    Gui_CountRoundWin(SIDE_P1);
    for (int32_t i = 0; i < 161; i++) {
        Gui_Update();
    }
    CHECK_EQ_INT(g_GuiSides[SIDE_P1].wipe, GUI_WIPE_IN);
    CHECK_EQ_INT(g_GuiSides[SIDE_P1].wipe_timer.current, 0);
    M_CheckWipe(m_WipeOpen, false);
    M_RunSideHud(15);
    M_CheckWipe(m_WipeHalf, false);
    M_RunSideHud(15);
    M_CheckWipe(m_WipeClosed, false);
    Gui_ResetRound();
    CHECK_EQ_INT(g_GuiSides[SIDE_P1].wipe, GUI_WIPE_OUT);
    M_CheckWipe(m_WipeClosed, true);
    M_RunSideHud(15);
    M_CheckWipe(m_WipeHalf, true);
    M_RunSideHud(15);
    CHECK_EQ_INT(g_GuiSides[SIDE_P1].wipe, GUI_WIPE_NONE);
    M_CheckWipe(nullptr, true);
    M_Teardown();
}

TEST(a_round_reset_restarts_the_popup_slots)
{
    M_Setup("round_popups", nullptr, 0, 0);
    Ascii_AddPopup(SIDE_P1, (VEC3) {}, 10, COLOR_WHITE);
    Ascii_AddPopup(SIDE_P2, (VEC3) {}, 10, COLOR_WHITE);
    CHECK_EQ_INT(g_AsciiText->next_popup, 2);
    Gui_ResetRound();
    CHECK_EQ_INT(g_AsciiText->next_popup, 0);
    CHECK(!g_AsciiText->popups[SIDE_P1][0].active);
    CHECK(g_AsciiText->popups[SIDE_P2][1].active);
    M_Teardown();
}

TEST(the_match_won_starts_the_winners_dialogue)
{
    static const uint8_t script[] = {
        M_INSTR(0, GUI_MSG_OP_ROUND_BONUS, 0),
        M_INSTR(0, GUI_MSG_OP_HALT, 0),
        M_INSTR(0, GUI_MSG_OP_END, 0),
    };
    // The random dialogue of the winner against Reimu draws from scripts 0
    // to 9.
    M_Setup("match_won", script, sizeof(script), 10);
    CHECK(g_Session->story.opponent->intro_script >= 10);
    M_Run(1);
    Gui_CountRoundWin(SIDE_P2);
    Gui_CountRoundWin(SIDE_P2);
    CHECK_EQ_INT(g_Gui->round.winner, SIDE_P2);
    M_Run(62);
    CHECK(Gui_IsMsgRunning());
    CHECK_EQ_INT(g_GuiMsg->side, SIDE_P2);
    CHECK_EQ_INT(g_Gui->round.state, GUI_ROUND_SCORED);
    const int32_t lives = g_Players[SIDE_P2].state.lives;
    CHECK_EQ_INT(g_Gui->round.bonus.lives, lives * 100000);
    CHECK_EQ_INT(g_Gui->round.bonus.total, g_Gui->round.bonus.lives);
    M_Teardown();
}

// Moves the match result's shared sprite to x, draws a tick of the shared
// interface and returns the index of the sprite's quad.
static int32_t M_DrawResult(const float x)
{
    ANM_VM *const result = (ANM_VM *)&g_Gui->round.sprites[0];
    result->pos.x = x;
    Gfx_BeginTick((GFX_COLOR) {});
    const CHAIN_ELEM *const draw = M_Find(ChainProbe_GetDraw(), 0x1c);
    CHECK_EQ_INT(draw->callback(draw->arg), CHAIN_CONTINUE);
    Gfx_EndTick();
    const uint64_t id = (uint64_t)result->presentation_generation << 32;
    int32_t index = -1;
    for (int32_t i = 0; i < GfxRecorder_QuadCount(); i++) {
        if (GfxRecorder_QuadId(i) == id) {
            CHECK(index < 0);
            index = i;
        }
    }
    CHECK(index >= 0);
    return index;
}

TEST(the_match_result_blends_between_ticks)
{
    M_Setup("result_blend", nullptr, 0, 0);
    M_Run(1);
    Gui_CountRoundWin(SIDE_P1);
    Gui_CountRoundWin(SIDE_P1);
    M_Run(1);
    int32_t index = M_DrawResult(100.0f);
    const float old = GfxRecorder_Quad(index)->vertices[0].position.x;
    index = M_DrawResult(120.0f);
    const float now = GfxRecorder_Quad(index)->vertices[0].position.x;
    CHECK(now == old + 20.0f);
    CHECK(GfxRecorder_Blend(0.5f, index)[0].position.x == old + 10.0f);
    M_Teardown();
}
