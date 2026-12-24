#include "tests/gfx_recorder.h"
#include "tests/msg_builder.h"
#include "tests/test.h"
#include "tests/test_engine_file.h"
#include "tests/test_strings.h"
#include "tests/th08/fakes/fake.h"
#include "tests/th08/th08_anm_builder.h"
#include "tests/th08/th08_gui_setup.h"
#include "th08/anm.h"
#include "th08/ascii.h"
#include "th08/buttons.h"
#include "th08/data.h"
#include "th08/engine_config.h"
#include "th08/game_time.h"
#include "th08/gui.h"
#include "th08/playfield.h"
#include "th08/session.h"
#include "th08/sound.h"
#include "th08/stage.h"

#include "core/base/color.h"
#include "core/gfx.h"
#include "core/host/null.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define M_SPRITE_OP 3
#define M_DELETE_OP 1
#define M_STATIC_OP 2
#define M_STOP_OP 20
#define M_LABEL_OP 21
#define M_BAR_APPEAR_FRAMES 100
#define M_BAR_LEAVE_FRAMES 100
#define M_STAGE_CLEAR_MSG 1

// Adds the boss bar's script: it waits at a stop, runs for
// M_BAR_APPEAR_FRAMES at interrupt 1 and for M_BAR_LEAVE_FRAMES at
// interrupt 2.
static void M_AddBarScript(ANM_BUILDER_ANM *const anm, const int32_t id)
{
    const int32_t s = AnmBuilder_BeginScript(anm, id);
    const uint32_t first = 0;
    const uint32_t second = 1;
    const uint32_t appear = 1;
    const uint32_t leave = 2;
    const int16_t shown = M_BAR_APPEAR_FRAMES;
    const int16_t gone = M_BAR_APPEAR_FRAMES + M_BAR_LEAVE_FRAMES;
    AnmBuilder_Instr(anm, s, M_SPRITE_OP, 0, 0, &first, 1);
    AnmBuilder_Instr(anm, s, M_STOP_OP, 0, 0, nullptr, 0);
    AnmBuilder_Instr(anm, s, M_LABEL_OP, 0, 0, &appear, 1);
    AnmBuilder_Instr(anm, s, M_SPRITE_OP, 0, 0, &second, 1);
    AnmBuilder_Instr(anm, s, M_STOP_OP, shown, 0, nullptr, 0);
    AnmBuilder_Instr(anm, s, M_LABEL_OP, shown, 0, &leave, 1);
    AnmBuilder_Instr(anm, s, M_SPRITE_OP, shown, 0, &first, 1);
    AnmBuilder_Instr(anm, s, M_STOP_OP, gone, 0, nullptr, 0);
    AnmBuilder_End(anm, s);
}

// Adds a script that shows sprite 0 and ends after frames.
static void M_AddEndingScript(
    ANM_BUILDER_ANM *const anm, const int32_t id, const int16_t frames)
{
    const int32_t s = AnmBuilder_BeginScript(anm, id);
    const uint32_t first = 0;
    AnmBuilder_Instr(anm, s, M_SPRITE_OP, 0, 0, &first, 1);
    AnmBuilder_Instr(anm, s, M_DELETE_OP, frames, 0, nullptr, 0);
    AnmBuilder_End(anm, s);
}

// Writes front.anm with the boss bar's script, and capture.anm whose tiles
// end after 2 and 4 frames.
static void M_WriteInterface(void)
{
    static ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *anm = GuiSetup_AddAnm(&builder, 0x20);
    for (int32_t i = 0; i < GUI_SPRITE_COUNT; i++) {
        if (i == GUI_HUD_BOSS_BAR) {
            M_AddBarScript(anm, i);
        } else {
            GuiSetup_AddScript(anm, i);
        }
    }
    GuiSetup_WriteBuilder(&builder, "front.anm");
    AnmBuilder_Init(&builder);
    anm = GuiSetup_AddAnm(&builder, 6);
    for (int32_t i = 0; i < 3; i++) {
        GuiSetup_AddScript(anm, i);
    }
    M_AddEndingScript(anm, 3, 2);
    M_AddEndingScript(anm, 4, 4);
    GuiSetup_WriteBuilder(&builder, "capture.anm");
}

// Writes front.anm whose frame side shows sprite 4 and ends, and whose
// value background shows sprite 5 and stops, so that the order of the two
// shows in the recorded quads.
static void M_WriteHudFrame(void)
{
    static ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = GuiSetup_AddAnm(&builder, 0x20);
    for (int32_t i = 0; i < GUI_SPRITE_COUNT; i++) {
        if (i != 13 && i != 15) {
            GuiSetup_AddScript(anm, i);
            continue;
        }
        const int32_t s = AnmBuilder_BeginScript(anm, i);
        const uint32_t sprite = i == 13 ? 4 : 5;
        const int16_t op = i == 13 ? M_STATIC_OP : M_STOP_OP;
        AnmBuilder_Instr(anm, s, M_SPRITE_OP, 0, 0, &sprite, 1);
        AnmBuilder_Instr(anm, s, op, 0, 0, nullptr, 0);
        AnmBuilder_End(anm, s);
    }
    GuiSetup_WriteBuilder(&builder, "front.anm");
}

// Returns the index of the last quad drawn from the sprite at u, or -1.
static int32_t M_FindLastSprite(const float u)
{
    int32_t found = -1;
    for (int32_t i = 0; i < GfxRecorder_QuadCount(); i++) {
        const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(i);
        if (quad->texture != nullptr && quad->vertices[0].uv.x == u) {
            found = i;
        }
    }
    return found;
}

// Returns the number of quads drawn from the sprite at u.
static int32_t M_CountSprite(const float u)
{
    int32_t count = 0;
    for (int32_t i = 0; i < GfxRecorder_QuadCount(); i++) {
        const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(i);
        if (quad->texture != nullptr && quad->vertices[0].uv.x == u) {
            count++;
        }
    }
    return count;
}

// Writes the data with two dialogue scripts, 0 halts and M_STAGE_CLEAR_MSG
// clears the stage and halts, and starts the game state at stage.
static void M_Open(const char *const case_name, const int32_t stage)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    MsgBuilder_Op(&msg, MsgBuilder_BeginScript(&msg), 0, MSG_OP_HALT);
    const int32_t clear = MsgBuilder_BeginScript(&msg);
    MsgBuilder_Op(&msg, clear, 0, MSG_OP_STAGE_CLEAR);
    MsgBuilder_Op(&msg, clear, 0, MSG_OP_HALT);
    GuiSetup_WriteData(case_name, &msg);
    M_WriteInterface();
    GuiSetup_Start(stage);
    Ascii_Reset();
}

static void M_SetUp(const char *const case_name, const int32_t stage)
{
    M_Open(case_name, stage);
    CHECK(Result_Log(Gui_Register(GuiSetup_Calc), LOG_LEVEL_ERROR));
}

static void M_TearDown(void)
{
    Ascii_Reset();
    GuiSetup_TearDown();
}

// Draws the interface into a new tick and a new text queue.
static void M_Draw(void)
{
    Gfx_BeginTick((GFX_COLOR) {});
    Ascii_Reset();
    CHECK(IS_OK(Gui_RegisterDraw()));
    Chain_RunDraw();
    Gui_RemoveDraw();
    Gfx_EndTick();
}

// Returns the first untextured quad drawn from x0, y0, or -1.
static int32_t M_FindFill(const float x0, const float y0)
{
    for (int32_t i = 0; i < GfxRecorder_QuadCount(); i++) {
        const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(i);
        if (quad->texture == nullptr && quad->vertices[0].position.x == x0
            && quad->vertices[0].position.y == y0) {
            return i;
        }
    }
    return -1;
}

// Returns the queued text that is text, or nullptr.
static const ASCII_STRING *M_FindString(const char *const text)
{
    for (int32_t i = 0; i < g_AsciiText->string_count; i++) {
        if (strcmp(g_AsciiText->strings[i].text, text) == 0) {
            return &g_AsciiText->strings[i];
        }
    }
    return nullptr;
}

// Returns the active number popup, or nullptr.
static const ASCII_POPUP *M_FindNumberPopup(void)
{
    for (int32_t i = 0; i < ASCII_NUMBER_POPUP_COUNT; i++) {
        if (g_AsciiText->number_popups[i].active) {
            return &g_AsciiText->number_popups[i];
        }
    }
    return nullptr;
}

// Shows the boss bar for a boss at health, up to the frame the bar shows,
// and returns how many frames it took.
static int32_t M_ShowBossBar(const float health)
{
    Gui_ShowBoss();
    Gui_ShowBossHealth(health);
    int32_t frames = 0;
    while (g_GuiDraw->boss_bar != GUI_BOSS_BAR_SHOWN && frames < 1000) {
        GuiSetup_Run(1);
        frames++;
    }
    return frames;
}

TEST(registering_starts_the_hud)
{
    M_SetUp("hud", STAGE_1);
    CHECK(g_GuiDraw->sprites[0].script == Anm_GetScript(0x600));
    CHECK(g_GuiDraw->sprites[15].script == Anm_GetScript(0x60f));
    CHECK(g_GuiDraw->boss_bar == GUI_BOSS_BAR_HIDDEN);
    CHECK_EQ_INT(g_GuiDraw->tiles_running, 0);
    M_TearDown();
}

TEST(the_boss_bar_fades_in_while_it_appears)
{
    M_SetUp("bar_appears", STAGE_1);
    Gui_ShowBoss();
    GuiSetup_Run(1);
    CHECK(g_GuiDraw->boss_bar == GUI_BOSS_BAR_APPEARING);
    CHECK_EQ_INT(g_GuiDraw->boss_bar_alpha, 0);
    for (uint32_t alpha = 4; alpha <= 0xfc; alpha += 4) {
        GuiSetup_Run(1);
        CHECK_EQ_INT(g_GuiDraw->boss_bar_alpha, alpha);
    }
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_GuiDraw->boss_bar_alpha, 0xff);
    // It shows once its script stops.
    CHECK(g_GuiDraw->boss_bar == GUI_BOSS_BAR_APPEARING);
    CHECK_EQ_INT(M_ShowBossBar(0.0f), M_BAR_APPEAR_FRAMES + 2 - 65);
    M_TearDown();
}

// Draws a tick and returns the right edge of the boss health bar, whose
// quad index goes to index.
static float M_DrawBossHealth(int32_t *const index)
{
    M_Draw();
    *index = M_FindFill(64.0f, 19.0f);
    CHECK(*index >= 0);
    return GfxRecorder_Quad(*index)->vertices[1].position.x;
}

TEST(the_boss_health_bar_blends_as_it_fills)
{
    M_SetUp("bar_blend", 1);
    M_ShowBossBar(0.5f);
    GuiSetup_Run(5);
    int32_t index = -1;
    const float old = M_DrawBossHealth(&index);
    GuiSetup_Run(1);
    const float now = M_DrawBossHealth(&index);
    CHECK(now > old);
    const float half = GfxRecorder_Blend(0.5f, index)[1].position.x;
    const float expected = old + (now - old) * 0.5f;
    CHECK(half - expected < 0.001f && expected - half < 0.001f);
    M_TearDown();
}

TEST(a_shown_boss_bar_hides_on_the_frame_it_starts_to_leave)
{
    M_SetUp("bar_hides", STAGE_1);
    M_ShowBossBar(0.5f);
    GuiSetup_Run(5);
    CHECK(g_GuiDraw->boss_health_shown > 0.0f);
    Gui_HideBoss();
    GuiSetup_Run(1);
    CHECK(g_GuiDraw->boss_bar == GUI_BOSS_BAR_HIDDEN);
    CHECK_EQ_INT(g_GuiDraw->boss_bar_alpha, 0);
    CHECK(g_GuiDraw->boss_health_shown == 0.0f);
    M_TearDown();
}

TEST(the_shown_health_follows_the_boss)
{
    M_SetUp("bar_health", STAGE_1);
    M_ShowBossBar(0.035f);
    float expected = 0.01f;
    CHECK(g_GuiDraw->boss_health_shown == expected);
    GuiSetup_Run(1);
    expected += 0.01f;
    CHECK(g_GuiDraw->boss_health_shown == expected);
    GuiSetup_Run(2);
    CHECK(g_GuiDraw->boss_health_shown == 0.035f);
    Gui_ShowBossHealth(0.0f);
    GuiSetup_Run(1);
    expected = 0.035f - 0.02f;
    CHECK(g_GuiDraw->boss_health_shown == expected);
    GuiSetup_Run(1);
    CHECK(g_GuiDraw->boss_health_shown == 0.0f);
    M_TearDown();
}

TEST(the_boss_bar_draws_its_sections_up_to_the_shown_health)
{
    M_SetUp("bar_sections", STAGE_1);
    M_ShowBossBar(0.0f);
    GuiSetup_Run(70);
    Gui_ShowBossHealth(0.75f);
    GuiSetup_Run(120);
    CHECK(g_GuiDraw->boss_health_shown == 0.75f);
    Gui_ShowBossSection(0, 0.125f, 0.0f, 0x00ffffff);
    Gui_ShowBossSection(1, 0.25f, 0.5f, 0x00ff8040);
    Gui_ShowBossSection(2, 0.8125f, 0.9375f, 0x00ffffff);
    M_Draw();
    const int32_t bar = M_FindFill(64.0f, 19.0f);
    CHECK(bar >= 0);
    CHECK(GfxRecorder_Quad(bar)->vertices[1].position.x == 304.0f);
    // A section at start 0 is unused, and one past the shown health is
    // not drawn.
    CHECK_EQ_INT(M_FindFill(0.125f * 320.0f + 64.0f, 19.0f), -1);
    CHECK_EQ_INT(M_FindFill(0.8125f * 320.0f + 64.0f, 19.0f), -1);
    const int32_t first = M_FindFill(144.0f, 19.0f);
    CHECK(first > bar);
    const GFX_VERTEX *const v = GfxRecorder_Quad(first)->vertices;
    CHECK(v[1].position.x == 224.0f);
    CHECK_EQ_INT(v[0].color.red, 0xff);
    CHECK_EQ_INT(v[0].color.green, 0x80);
    CHECK_EQ_INT(v[3].color.red, 0x3f);
    CHECK_EQ_INT(v[3].color.green, 0x20);
    // A dialogue hides the bar.
    Gui_StartMsg(0);
    M_Draw();
    CHECK_EQ_INT(M_FindFill(64.0f, 19.0f), -1);
    M_TearDown();
}

TEST(the_boss_timer_counts_down_with_sounds_below_10_and_3)
{
    M_SetUp("bar_timer", STAGE_1);
    M_ShowBossBar(0.0f);
    Gui_ShowBossSeconds(123);
    M_Draw();
    CHECK(M_FindString("99") != nullptr);
    CHECK_EQ_INT(g_SoundEvents->queue[0], -1);
    Gui_ShowBossSeconds(9);
    M_Draw();
    CHECK(M_FindString("09") != nullptr);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_TIMEOUT);
    Sound_Reset();
    M_Draw();
    CHECK_EQ_INT(g_SoundEvents->queue[0], -1);
    Gui_ShowBossSeconds(2);
    M_Draw();
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_TIMEOUT_2);
    M_TearDown();
}

TEST(the_boss_bar_counts_the_first_bosss_followers)
{
    M_SetUp("bar_followers", STAGE_1);
    M_ShowBossBar(0.0f);
    static ENEMY boss;
    static ENEMY followers[2];
    boss.followers.next = &followers[0];
    followers[0].followers.leader = &boss;
    followers[0].followers.next = &followers[1];
    followers[1].followers.leader = &boss;
    boss.followers.count = 140;
    fake_EnemyPoolState.bosses[0] = &boss;
    M_Draw();
    // "+2(140)" in yellow under the name, moved right 3.5 a glyph.
    const ASCII_POPUP *const popup = M_FindNumberPopup();
    CHECK(popup != nullptr);
    CHECK_EQ_INT(popup->digit_count, 7);
    CHECK_EQ_INT(popup->digits[0], 0xf);
    CHECK_EQ_INT(popup->digits[4], 0xe);
    CHECK_EQ_INT(popup->digits[5], 2);
    CHECK(popup->color == COLOR_ARGB(0xff, 0xf0, 0xf0, 0x0f));
    CHECK(popup->pos.x == 2.0f + 7 * 3.5f + g_Playfield->area.x);
    CHECK(popup->pos.y == 29.0f + g_Playfield->area.y);
    // Without a boss it shows nothing.
    fake_EnemyPoolState.bosses[0] = nullptr;
    M_Draw();
    CHECK(M_FindNumberPopup() == nullptr);
    M_TearDown();
}

TEST(the_hud_draws_the_values_of_the_run)
{
    M_SetUp("hud_values", STAGE_1);
    SESSION session = *g_Session;
    session.score.shown = 12345;
    session.score.high = 100000;
    session.stats.continues_used = 12;
    session.player.graze_total = 77;
    session.player.point_items_total = 42;
    session.player.next_extend_items = 100;
    session.player.power = 128.0f;
    session.night.time_orbs = 30;
    session.night.time_orbs_needed = 30;
    Session_Restore(&session);
    M_Draw();
    const ASCII_STRING *const score = M_FindString("000012345");
    CHECK(score != nullptr);
    CHECK(score->pos.x == 488.0f && score->pos.y == 56.0f);
    CHECK(M_FindString("000100000") != nullptr);
    // The continues show up to 9.
    CHECK(M_FindString("9") != nullptr);
    CHECK(M_FindString("77") != nullptr);
    CHECK(M_FindString("42") != nullptr);
    CHECK(M_FindString("100") != nullptr);
    CHECK(M_FindString("MAX") != nullptr);
    // The time orbs show in gold once they reach the quota.
    const ASCII_STRING *const orbs = M_FindString("30");
    CHECK(orbs != nullptr);
    CHECK_EQ_INT(orbs->color, 0xfffff0c0);
    CHECK(orbs->pos.y == 184.0f);
    const ASCII_STRING *const slash = M_FindString("/");
    CHECK(slash != nullptr);
    CHECK(slash->scale_x == 0.5f);
    CHECK(slash->pos.x == 488.0f + 2.0f * 13.0f);
    // The power bar runs from 488 to 488 + power.
    const int32_t power = M_FindFill(488.0f, 136.0f);
    CHECK(power >= 0);
    CHECK(GfxRecorder_Quad(power)->vertices[1].position.x == 616.0f);
    M_TearDown();
}

TEST(the_value_backgrounds_lie_over_the_frame_once_it_stops_redrawing)
{
    M_Open("hud_redraw", STAGE_1);
    M_WriteHudFrame();
    CHECK(Result_Log(Gui_Register(GuiSetup_Calc), LOG_LEVEL_ERROR));
    GuiSetup_Run(1);
    const float side = 32.0f / 512.0f;
    const float item = 48.0f / 512.0f;
    // A stage's load redraws the whole HUD for 60 frames: the frame over
    // the backgrounds of the values.
    CHECK_EQ_INT(g_GuiDraw->redraw_frames, 60);
    M_Draw();
    CHECK_EQ_INT(g_GuiDraw->redraw_frames, 59);
    CHECK(M_FindLastSprite(item) < M_FindLastSprite(side));
    for (int32_t i = 0; i < 59; i++) {
        M_Draw();
    }
    CHECK_EQ_INT(g_GuiDraw->redraw_frames, 0);
    M_Draw();
    CHECK_EQ_INT(M_FindLastSprite(side), -1);
    CHECK(M_FindLastSprite(item) >= 0);
    // A popup redraws it for 2 frames.
    Gui_ShowBonusPopup(100);
    CHECK_EQ_INT(g_GuiDraw->redraw_frames, 2);
    M_Draw();
    CHECK(M_FindLastSprite(item) < M_FindLastSprite(side));
    M_TearDown();
}

TEST(between_redraws_only_the_changed_rows_draw)
{
    M_Open("hud_rows", STAGE_1);
    M_WriteHudFrame();
    CHECK(Result_Log(Gui_Register(GuiSetup_Calc), LOG_LEVEL_ERROR));
    GuiSetup_Run(1);
    SESSION session = *g_Session;
    session.player.graze_total = 77;
    Session_Restore(&session);
    const float item = 48.0f / 512.0f;
    for (int32_t i = 0; i < 60; i++) {
        M_Draw();
    }
    // The frame after a whole redraw draws every row once more: the two
    // scores, six rows and the corner. Later frames draw the scores alone.
    M_Draw();
    CHECK_EQ_INT(M_CountSprite(item), 9);
    CHECK(M_FindString("77") != nullptr);
    M_Draw();
    CHECK_EQ_INT(M_CountSprite(item), 3);
    CHECK(M_FindString("77") == nullptr);
    // A graze draws its row for two frames.
    Gui_RedrawGraze(2);
    for (int32_t i = 0; i < 2; i++) {
        M_Draw();
        CHECK_EQ_INT(M_CountSprite(item), 4);
        CHECK(M_FindString("77") != nullptr);
    }
    M_Draw();
    CHECK(M_FindString("77") == nullptr);
    M_TearDown();
}

TEST(the_stage_clear_screen_counts_the_night)
{
    M_SetUp("clear_screen", STAGE_1);
    Gui_StartMsg(M_STAGE_CLEAR_MSG);
    GuiSetup_Run(2);
    M_Draw();
    CHECK(M_FindString("Stage Clear") != nullptr);
    CHECK(M_FindString("Clear =  10000000") != nullptr);
    CHECK(M_FindString("Normal Rank  *1.0") != nullptr);
    const ASCII_STRING *const start = M_FindString("PM11:00");
    CHECK(start != nullptr);
    CHECK(start->pos.x == 120.0f);
    CHECK(M_FindString(">>") != nullptr);
    // The second time counts from the first.
    CHECK_EQ_INT(g_Gui->stage_clear.counted, 660);
    CHECK(M_FindString("Night Bonus") == nullptr);
    M_TearDown();
}

TEST(the_6b_clear_screen_shows_the_night_bonus)
{
    M_SetUp("clear_6b", STAGE_6B);
    Session_AddClock(10);
    SESSION session = *g_Session;
    session.player.lives = 2.0f;
    Session_Restore(&session);
    Gui_StartMsg(M_STAGE_CLEAR_MSG);
    GuiSetup_Run(2);
    M_Draw();
    CHECK(M_FindString("All Clear!") != nullptr);
    CHECK(M_FindString("Player = 50000000") != nullptr);
    CHECK(M_FindString("Last Time =  4:00") != nullptr);
    CHECK(M_FindString("Night Bonus") != nullptr);
    CHECK(M_FindString("         40000000") != nullptr);
    CHECK(M_FindString(">>") == nullptr);
    M_TearDown();
}

TEST(the_stage_clear_screen_shows_the_gauge_shares)
{
    M_SetUp("clear_gauge", STAGE_1);
    Session_SetUpGauge();
    Session_SetGauge(g_Session->gauge.low1);
    Session_CountGaugeFrame();
    Session_SetGauge(0);
    Session_CountGaugeFrame();
    Session_CountGaugeFrame();
    Gui_StartMsg(M_STAGE_CLEAR_MSG);
    GuiSetup_Run(2);
    M_Draw();
    CHECK(M_FindString("over-80% =  33.33%") != nullptr);
    CHECK(M_FindString("over 80% =   0.00%") != nullptr);
    M_TearDown();
}

TEST(the_next_stage_lays_the_tiles_out)
{
    M_SetUp("tiles", STAGE_1);
    Session_SetStageCleared(true);
    Gui_Remove();
    Session_SetStage(STAGE_2);
    CHECK(Result_Log(Gui_Register(GuiSetup_Calc), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(g_GuiDraw->tiles_running, GUI_TILE_COUNT);
    const ANM_VM *const tile = &g_GuiDraw->tiles[GUI_TILE_COLUMNS + 2];
    CHECK(tile->script == Anm_GetScript(ASCII_CAPTURE_SPRITE + 4));
    CHECK_EQ_INT(tile->int_vars[4], 1 + 2 * 2);
    CHECK(tile->pos.x == 2.0f * 32.0f - 0.5f + 16.0f);
    CHECK(tile->uv_scroll_y == 32.0f / 512.0f);
    // The bar comes back over the play area.
    CHECK(g_Gui->loading.bar.script == Anm_GetScript(ASCII_CAPTURE_SPRITE + 1));
    // The tiles run until their scripts end.
    GuiSetup_Run(3);
    CHECK_EQ_INT(g_GuiDraw->tiles_running, GUI_TILE_COUNT / 2);
    GuiSetup_Run(2);
    CHECK_EQ_INT(g_GuiDraw->tiles_running, 0);
    Session_SetStageCleared(false);
    M_TearDown();
}

TEST(the_popups_draw_their_texts)
{
    M_SetUp("popups", STAGE_1);
    Gui_ShowBonusPopup(1234);
    Gui_ShowSpellCardBonus(5678);
    Gui_ShowSpellFailedPopup(false);
    M_Draw();
    const ASCII_STRING *const bonus = M_FindString(" BONUS     1234");
    CHECK(bonus != nullptr);
    CHECK(bonus->in_arena);
    const ASCII_STRING *const failed = M_FindString("Spell Bonus Failed");
    CHECK(failed != nullptr);
    CHECK(failed->scale_x == 0.9f);
    const ASCII_STRING *const card = M_FindString("Spell Card Bonus!");
    CHECK(card != nullptr);
    CHECK(card->pos.x == (384.0f - 17.0f * 14.0f) / 2.0f + 32.0f);
    const ASCII_STRING *const value = M_FindString("+5678");
    CHECK(value != nullptr);
    CHECK(value->scale_x == 2.0f);
    M_TearDown();
}

TEST(center_notices_centers_translated_notices_at_their_adjusted_position)
{
    TestEngineFile_Load(
        EngineConfig_Load, "{gui_layout: {center_notices: true}}");
    TestStrings_Load(
        "[strings]\n"
        "NOTICE_FULL_POWER = Full Power!\n"
        "SPELL_BONUS_NOTICE = Captured!\n");
    M_SetUp("centered_notices", STAGE_1);
    Gui_ShowFullPowerPopup();
    // The notice slides in for 30 frames.
    GuiSetup_Run(31);
    Gui_ShowSpellCardBonus(5678);
    M_Draw();
    CHECK(g_Gui->popups.notice.pos.x == 104.0f);
    const ASCII_STRING *const full = M_FindString("Full Power!");
    CHECK(full != nullptr);
    CHECK(full->pos.x == 152.0f);
    const ASCII_STRING *const card = M_FindString("Captured!");
    CHECK(card != nullptr);
    CHECK(card->pos.x == 165.5f);
    Gui_ShowSpellFailedPopup(true);
    GuiSetup_Run(31);
    M_Draw();
    const ASCII_STRING *const failed = M_FindString("Last Spell Failed");
    CHECK(failed != nullptr);
    CHECK(failed->pos.x > 122.49f && failed->pos.x < 122.51f);
    M_TearDown();
    TestStrings_Load(nullptr);
    EngineConfig_Free();
}

TEST(align_stage_clear_starts_the_table_by_the_clear_line)
{
    TestEngineFile_Load(
        EngineConfig_Load, "{gui_layout: {align_stage_clear: true}}");
    TestStrings_Load("[strings]\nSTAGE_CLEAR_BONUS = Clear Bonus %8d0\n");
    M_SetUp("aligned_clear", STAGE_1);
    Gui_StartMsg(M_STAGE_CLEAR_MSG);
    GuiSetup_Run(2);
    M_Draw();
    const ASCII_STRING *const title = M_FindString("Stage Clear");
    CHECK(title != nullptr);
    CHECK(title->pos.x == 72.0f);
    M_TearDown();
    TestStrings_Load(nullptr);
    EngineConfig_Free();
}

TEST(the_text_box_opens_with_the_dialogue_timer)
{
    M_SetUp("text_box", STAGE_1);
    Gui_StartMsg(0);
    M_Draw();
    // Script 0 halts at once, so its timer and the box stay at 0.
    const int32_t box = M_FindFill(g_Playfield->area.x + 16.0f, 384.0f);
    CHECK(box >= 0);
    CHECK(GfxRecorder_Quad(box)->vertices[2].position.y == 384.0f);
    CHECK(GfxRecorder_Quad(box)->vertices[1].position.x == 32.0f + 368.0f);
    M_TearDown();
}

// Returns the folder of the retail data that $TH08_DATA names, or skips
// the test when it is unset.
static const char *M_GetRetailDir(void)
{
    const char *const dir = getenv("TH08_DATA");
    if (dir == nullptr || dir[0] == '\0') {
        TEST_SKIP("TH08_DATA names no folder of th08 1.00d");
    }
    return dir;
}

static void M_DrawRetail(void)
{
    Gfx_BeginTick((GFX_COLOR) {});
    Ascii_Reset();
    Chain_RunDraw();
    Gfx_EndTick();
}

// The faces that the spell card loads for each stage, 2 and 3 in the order
// that the first dialogue of 6B and Extra swaps them to.
static const char *const m_StageFaces[STAGE_COUNT][2] = {
    { "face_st01.anm", nullptr },
    { "face_st02.anm", nullptr },
    { "face_st03.anm", nullptr },
    { "face_st04a.anm", nullptr },
    { "face_st04b.anm", nullptr },
    { "face_st05.anm", "face_st05b.anm" },
    { "face_st06.anm", nullptr },
    { "face_st07.anm", "face_st06.anm" },
    { "face_st08.anm", "face_st08m.anm" },
};

static void M_LoadRetail(
    const int32_t slot, const char *const path, int32_t first)
{
    CHECK(Result_Log(Anm_Load(slot, path, first), LOG_LEVEL_ERROR));
}

// Runs the dialogue with skip held until it stops holding the timeline, or
// for limit frames, drawing every 30th. Returns the frames it ran.
static int32_t M_SkipRetailMsg(const int32_t limit)
{
    GuiSetup_Press(GUI_SETUP_SKIP);
    int32_t frames = 0;
    for (; frames < limit && Gui_MsgHoldsTimeline(); frames++) {
        GuiSetup_Run(1);
        if (GuiSetup_Result().stage_cleared || GuiSetup_Result().stage_ended) {
            break;
        }
        if (frames % 30 == 0) {
            M_DrawRetail();
        }
    }
    GuiSetup_Press(0);
    return frames;
}

// Loads the interface of every stage for the barrier team from the retail
// data, with the faces the spell card loads, and draws while it skips the
// first dialogue, then the second, and counts a stage clear that it shows
// to its end.
TEST(every_retail_stage_runs_its_dialogue_and_clear)
{
    const char *const dir = M_GetRetailDir();
    CHECK(Result_Log(NullHost_OpenFiles(dir, nullptr), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Data_Mount(), LOG_LEVEL_ERROR));
    GfxRecorder_Start();
    static char song[] = "bgm/th08_01.mid";
    for (int32_t stage = 0; stage < STAGE_COUNT; stage++) {
        Anm_Init(&g_HeapAllocator);
        M_LoadRetail(1, "ascii.anm", 0);
        M_LoadRetail(0, "text.anm", 0x700);
        M_LoadRetail(ASCII_CAPTURE_SLOT, "capture.anm", ASCII_CAPTURE_SPRITE);
        M_LoadRetail(0x10, "face_rm00.anm", GUI_FACE_FIRST_SPRITE(0));
        M_LoadRetail(0x11, "face_yk00.anm", GUI_FACE_FIRST_SPRITE(1));
        for (int32_t i = 0; i < 2 && m_StageFaces[stage][i] != nullptr; i++) {
            const int32_t first = GUI_FACE_FIRST_SPRITE(2 + i);
            M_LoadRetail(0x12 + i, m_StageFaces[stage][i], first);
        }
        Chain_Init();
        Session_Reset();
        Session_SetStage(stage);
        Session_SetDifficulty(DIFFICULTY_NORMAL);
        Playfield_Reset();
        Playfield_Update();
        GameTime_Resume();
        Buttons_ClearPlay();
        memset(&fake_PlayerState, 0, sizeof(fake_PlayerState));
        memset(&fake_Stage.state, 0, sizeof(fake_Stage.state));
        for (int32_t i = 0; i < STAGE_SONG_COUNT; i++) {
            fake_Stage.state.data.song_paths[i] = song;
        }
        CHECK(Result_Log(Gui_Register(GuiSetup_Calc), LOG_LEVEL_ERROR));
        CHECK(Result_Log(Gui_RegisterDraw(), LOG_LEVEL_ERROR));
        Gui_StartClock();
        Gui_StartMsg(0);
        const int32_t first = M_SkipRetailMsg(3000);
        Gui_StartMsg(1);
        const int32_t second = M_SkipRetailMsg(6000);
        int32_t counted = 0;
        if (GuiSetup_Result().stage_cleared) {
            GuiSetup_Press(GUI_SETUP_SHOOT);
            for (; counted < 3000 && !GuiSetup_Result().stage_ended;
                 counted++) {
                GuiSetup_Run(1);
                if (counted % 30 == 0) {
                    M_DrawRetail();
                }
            }
            GuiSetup_Press(0);
            CHECK(GuiSetup_Result().stage_ended);
        }
        printf(
            "stage %d: dialogues for %d and %d frames, clear for %d\n", stage,
            first, second, counted);
        CHECK(first < 3000);
        Sound_Reset();
        Gui_RemoveDraw();
        Gui_Remove();
        Chain_Shutdown();
        Anm_Free(ASCII_CAPTURE_SLOT);
        CHECK(IS_OK(Anm_MakeScreenCopy()));
        Anm_Shutdown();
    }
    GfxRecorder_Stop();
    NullHost_CloseFiles();
}
