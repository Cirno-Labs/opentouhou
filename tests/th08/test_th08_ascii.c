#include "tests/gfx_recorder.h"
#include "tests/host_fake.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th08/th08_anm_builder.h"
#include "tests/th08/th08_data.h"
#include "th08/anm.h"
#include "th08/ascii.h"
#include "th08/effect_pool.h"
#include "th08/game.h"
#include "th08/game_time.h"
#include "th08/player.h"
#include "th08/playfield.h"
#include "th08/replay.h"
#include "th08/saves.h"
#include "th08/session.h"
#include "th08/settings.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "stg/chain.h"

#include <string.h>

#define I(x) { .i = (x) }
#define F(x) { .f = (x) }
#define INSTR(op_, ...)                                                        \
    {                                                                          \
        .opcode = (op_),                                                       \
        .args = { __VA_ARGS__ },                                               \
    }
#define M_SPRITE_COUNT 0x200
#define M_FIRST_SCRIPT 4
#define M_LAST_SCRIPT 11
#define M_SUMMARY_SCRIPT 5
#define M_MIN_SCRIPT 6
#define M_MAX_SCRIPT 7
#define M_NEEDLE_SCRIPT 8

static char *m_Directory;
static ANM_INSTR m_Instrs[] = {
    INSTR(3, I(0)),
    INSTR(20),
    INSTR(-1),
};

// The scripts of the summary, its ends and its needle place them at 100,
// 200 with alpha 0xc0.
static ANM_INSTR m_SummaryInstrs[] = {
    INSTR(3, I(0)),    INSTR(6, F(100.0f), F(200.0f), F(0.0f)),
    INSTR(8, I(0xc0)), INSTR(20),
    INSTR(-1),
};

static ANM_SCRIPT m_Scripts[M_LAST_SCRIPT + 1];

static void M_WriteAnm(const char *const name)
{
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 256, 256, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 8.0f, 8.0f);
    AnmBuilder_WriteFile(&builder, m_Directory, name);
}

// Gives sprite i u0 = i / 1024 and the scripts in the mask scripts (4 to
// 11) sprite 0x100 + script.
static void M_SetEntries(const uint32_t scripts)
{
    for (int32_t i = 0; i < M_SPRITE_COUNT; i++) {
        const float u = (float)i / 1024.0f;
        const ANM_SPRITE sprite = {
            .slot = 1,
            .texture = ANM_SLOT_TEXTURE(1, 0),
            .x1 = 8.0f,
            .y1 = 8.0f,
            .texture_width = 256.0f,
            .texture_height = 256.0f,
            .u0 = u,
            .u1 = u,
            .width = 8.0f,
            .height = 8.0f,
            .scale_x = 1.0f,
            .scale_y = 1.0f,
            .id = i,
        };
        Anm_SetSpriteEntry(i, &sprite);
    }
    for (int32_t i = M_FIRST_SCRIPT; i <= M_LAST_SCRIPT; i++) {
        if ((scripts & 1u << i) != 0) {
            const bool summary = i == M_SUMMARY_SCRIPT || i == M_MIN_SCRIPT
                || i == M_MAX_SCRIPT || i == M_NEEDLE_SCRIPT;
            m_Scripts[i] = (ANM_SCRIPT) {
                summary ? m_SummaryInstrs : m_Instrs,
                summary ? 5 : 3,
                0x100 + i,
            };
            Anm_SetScriptEntry(i, &m_Scripts[i]);
        }
    }
}

static RESULT M_Start(
    const char *const case_name, const bool capture, const uint32_t started)
{
    Playfield_Reset();
    Session_Reset();
    GfxRecorder_Start();
    GameTime_Resume();
    m_Directory = TestDir_Prepare(case_name);
    M_WriteAnm("ascii.anm");
    if (capture) {
        M_WriteAnm("capture.anm");
    }
    Th08Data_OpenFiles(m_Directory);
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    Playfield_ResetArea();
    Playfield_Update();
    Playfield_SetViewport(true);
    if (started != 0) {
        M_SetEntries(started);
    }
    return Ascii_Register();
}

// Registers, with the scripts in the mask started already loaded so the
// summary and the boss markers start them, then sets every entry.
static void M_SetupStarted(const char *const case_name, const uint32_t started)
{
    CHECK(Result_Log(M_Start(case_name, true, started), LOG_LEVEL_ERROR));
    M_SetEntries(0xff0);
    Ascii_Reset();
    Gfx_BeginTick((GFX_COLOR) {});
}

static void M_Setup(const char *const case_name)
{
    M_SetupStarted(case_name, 0);
}

static void M_Teardown(void)
{
    Chain_Shutdown();
    Anm_Shutdown();
    Th08Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

static void M_Run(const int32_t calcs)
{
    for (int32_t i = 0; i < calcs; i++) {
        Chain_RunCalc();
    }
}

static void M_Draw(void)
{
    Chain_RunDraw();
    Gfx_EndTick();
}

static void M_Redraw(void)
{
    Gfx_BeginTick((GFX_COLOR) {});
    M_Draw();
}

static int32_t M_Sprite(const int32_t quad)
{
    return (int32_t)(GfxRecorder_Quad(quad)->vertices[0].uv.x * 1024.0f);
}

static float M_X(const int32_t quad)
{
    return GfxRecorder_Quad(quad)->vertices[0].position.x;
}

static float M_Y(const int32_t quad)
{
    return GfxRecorder_Quad(quad)->vertices[0].position.y;
}

static float M_Width(const int32_t quad)
{
    const GFX_RECORDED_QUAD *const q = GfxRecorder_Quad(quad);
    return q->vertices[1].position.x - q->vertices[0].position.x;
}

static uint32_t M_Color(const int32_t quad)
{
    const GFX_COLOR c = GfxRecorder_Quad(quad)->vertices[0].color;
    return (uint32_t)c.alpha << 24 | (uint32_t)c.red << 16
        | (uint32_t)c.green << 8 | c.blue;
}

TEST(register_fails_without_the_capture_sprites)
{
    CHECK(!Result_Log(M_Start("register_fails", false, 0), LOG_LEVEL_INFO));
    M_Teardown();
}

TEST(reset_keeps_the_summary_and_the_number_popup_slot)
{
    M_Setup("reset");
    Ascii_SetGlyphWidth(11);
    Ascii_SetSummaryInterrupt(3);
    Ascii_SetBossMarkerState(2, ASCII_BOSS_MARKER_DIMMED);
    Ascii_AddString((VEC3) {}, "A");
    Ascii_AddNumberPopup((VEC3) {}, 1, 0, COLOR_WHITE);
    Ascii_Reset();
    CHECK_EQ_INT(g_AsciiText->glyph_width, 13);
    CHECK_EQ_INT(g_AsciiText->string_count, 0);
    CHECK_EQ_INT(g_AsciiText->summary.pending_interrupt, 3);
    CHECK_EQ_INT(g_AsciiText->summary_needle.pending_interrupt, 3);
    CHECK_EQ_INT(g_AsciiText->boss_marker_states[2], ASCII_BOSS_MARKER_DIMMED);
    CHECK_EQ_INT(g_AsciiText->next_number_popup, 1);
    CHECK(!g_AsciiText->number_popups[0].active);
    CHECK_EQ_INT(g_AsciiText->digit.anchor, 0);
    M_Teardown();
}

TEST(strings_advance_by_glyph_width_and_scale)
{
    M_Setup("strings");
    Ascii_SetScale(2.0f, 0.5f);
    Ascii_SetGlyphWidth(11);
    Ascii_SetColor(COLOR_ARGB(0xff, 0x10, 0x20, 0x30));
    Ascii_SetAlpha(0x80);
    Ascii_AddString((VEC3) { 100.0f, 50.0f, 0.0f }, "AB C\nD");
    Ascii_SetHighlight(true);
    CHECK_EQ_INT(
        Ascii_AddFormatLen((VEC3) { 10.0f, 20.0f, 0.0f }, "%c", 'A'), 1);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 5);
    CHECK_EQ_INT(M_Sprite(0), 'A' - 1);
    CHECK(M_X(0) == 99.5f && M_Y(0) == 49.5f);
    CHECK(M_X(1) == 121.5f);
    CHECK(M_X(2) == 165.5f);
    CHECK(M_X(3) == 99.5f && M_Y(3) == 57.5f);
    CHECK(M_Width(0) == 16.0f);
    CHECK_EQ_INT(M_Color(0), COLOR_ARGB(0x80, 0x10, 0x20, 0x30));
    CHECK_EQ_INT(M_Sprite(4), 'A' + 0x8a);
    CHECK_EQ_INT(M_Color(4), COLOR_WHITE);
    CHECK_EQ_INT(g_AsciiText->string_count, 0);
    M_Teardown();
}

TEST(popups_start_in_the_play_area_and_end_after_sixty_frames)
{
    M_Setup("popup_lifetime");
    Ascii_AddPopup(
        (VEC3) { 10.0f, 20.0f, 0.0f }, 105, COLOR_ARGB(0xff, 0x00, 0xff, 0x00));
    const ASCII_POPUP *const popup = &g_AsciiText->popups[0];
    CHECK(popup->pos.x == 42.0f && popup->pos.y == 36.0f);
    CHECK_EQ_INT(popup->digit_count, 3);
    M_Run(60);
    CHECK(popup->active);
    CHECK(popup->pos.y == 6.0f);
    Chain_RunCalc();
    CHECK(!popup->active);
    M_Teardown();
}

TEST(the_deathbomb_freeze_holds_the_popups)
{
    M_Setup("popup_freeze");
    Ascii_AddPopup((VEC3) {}, 1, COLOR_WHITE);
    const ASCII_POPUP *const popup = &g_AsciiText->popups[0];
    Session_SetDeathbombFreeze(true);
    M_Run(100);
    CHECK(popup->active);
    CHECK_EQ_INT(popup->timer.current, 0);
    Session_SetDeathbombFreeze(false);
    M_Run(1);
    CHECK_EQ_INT(popup->timer.current, 1);
    M_Teardown();
}

TEST(popups_move_and_count_at_the_game_speed)
{
    M_Setup("popup_speed");
    Ascii_AddPopup2((VEC3) {}, -3, COLOR_WHITE);
    const ASCII_POPUP *const popup = &g_AsciiText->popups[0x2d0];
    CHECK_EQ_INT(popup->digits[0], 10);
    GameTime_SlowDown(0.5f);
    M_Run(3);
    CHECK_EQ_INT(popup->timer.current, 1);
    CHECK(popup->pos.y == 15.25f);
    Session_SetOutOfLives(true);
    Chain_RunCalc();
    CHECK(popup->pos.y == 15.25f);
    M_Teardown();
}

TEST(popup_slots_wrap)
{
    M_Setup("popup_slots");
    while (g_AsciiText->next_popup < ASCII_NORMAL_POPUP_COUNT) {
        Ascii_AddPopup((VEC3) {}, 1, 0);
    }
    Ascii_AddPopup((VEC3) {}, 1, 0);
    CHECK_EQ_INT(g_AsciiText->next_popup, 1);
    while (g_AsciiText->next_popup2 < 3) {
        Ascii_AddPopup2((VEC3) {}, 1, 0);
    }
    Ascii_AddPopup2((VEC3) {}, 1, 0);
    CHECK_EQ_INT(g_AsciiText->next_popup2, 1);
    CHECK(g_AsciiText->popups[0x2d0].active);
    while (g_AsciiText->next_number_popup < ASCII_NUMBER_POPUP_COUNT) {
        Ascii_AddNumberPopup((VEC3) {}, 1, 0, 0);
    }
    Ascii_AddNumberPopup((VEC3) {}, 1, 0, 0);
    CHECK_EQ_INT(g_AsciiText->next_number_popup, 1);
    M_Teardown();
}

TEST(popups_swap_digits_late_in_the_text_scale)
{
    M_Setup("popup_draw");
    Ascii_AddPopup2(
        (VEC3) { 200.0f, 300.0f, 0.0f }, -1,
        COLOR_ARGB(0xff, 0x00, 0xff, 0x00));
    Ascii_AddPopup2(
        (VEC3) { 200.0f, 300.0f, 0.0f }, 7, COLOR_ARGB(0xff, 0x00, 0xff, 0x00));
    M_Run(52);
    Ascii_AddPopup(
        (VEC3) { 200.0f, 300.0f, 0.0f }, 105,
        COLOR_ARGB(0xff, 0x00, 0xff, 0x00));
    Ascii_SetScale(0.5f, 1.0f);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 5);
    CHECK_EQ_INT(M_Sprite(0), 1);
    CHECK_EQ_INT(M_Sprite(1), 0);
    CHECK_EQ_INT(M_Sprite(2), 5);
    CHECK(M_X(1) - M_X(0) == 8.0f);
    CHECK(M_Width(0) == 4.0f);
    CHECK_EQ_INT(M_Color(0), COLOR_ARGB(0xd0, 0x00, 0xff, 0x00));
    CHECK_EQ_INT(GfxRecorder_Quad(0)->state.depth_test, GFX_DEPTH_ALWAYS);
    CHECK_EQ_INT(M_Sprite(3), 10 + 0xb);
    CHECK_EQ_INT(M_Sprite(4), 7 + 0xb);
    M_Teardown();
}

TEST(popups_fade_near_the_player)
{
    M_Setup("popup_fade");
    const VEC3 player = g_Player->pos;
    const VEC3 far = { player.x + 200.0f, player.y + 300.0f, 0.0f };
    const VEC3 near = { player.x + 10.0f, player.y + 20.0f, 0.0f };
    Ascii_AddNumberPopup(far, 1, 0, COLOR_WHITE);
    Ascii_AddNumberPopup(near, 1, 0, COLOR_WHITE);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 4);
    CHECK_EQ_INT(M_Color(0) >> 24, 0xd0);
    // 42 * 42 + 36 * 36 = 3060 lies between 32 * 32 and 64 * 64.
    CHECK_EQ_INT(M_Color(2) >> 24, 0xa4);
    M_Teardown();
}

TEST(number_popups_show_count_and_value_and_end_after_ninety_frames)
{
    M_Setup("number_popup");
    Ascii_SetScale(2.0f, 1.0f);
    Ascii_AddNumberPopup((VEC3) { 10.0f, 20.0f, 0.0f }, 12, 3, COLOR_WHITE);
    Ascii_SetScale(1.0f, 1.0f);
    const ASCII_POPUP *const popup = &g_AsciiText->number_popups[0];
    CHECK_EQ_INT(popup->digit_count, 6);
    CHECK(popup->pos.x == 42.0f && popup->pos.y == 36.0f);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 6);
    const int32_t sprites[6] = { 0x95, 0x89, 0x8a, 0x96, 0x8b, 0x97 };
    for (int32_t i = 0; i < 6; i++) {
        CHECK_EQ_INT(M_Sprite(i), sprites[i]);
    }
    CHECK(M_X(1) - M_X(0) == 14.0f);
    CHECK(M_Width(0) == 16.0f);
    M_Run(90);
    CHECK(popup->active);
    CHECK(popup->pos.y == 36.0f);
    Chain_RunCalc();
    CHECK(!popup->active);
    M_Teardown();
}

TEST(brief_number_popups_show_three_frames_right_of_pos)
{
    M_Setup("number_popup_brief");
    Ascii_AddNumberPopupBrief((VEC3) { 10.0f, 20.0f, 0.0f }, 0, 0, COLOR_WHITE);
    const ASCII_POPUP *const popup = &g_AsciiText->number_popups[0];
    CHECK_EQ_INT(popup->digit_count, 2);
    CHECK_EQ_INT(popup->digits[0], 0);
    CHECK_EQ_INT(popup->digits[1], 0xd);
    CHECK(popup->pos.x == 49.0f);
    M_Run(2);
    CHECK(popup->active);
    Chain_RunCalc();
    CHECK(!popup->active);
    M_Teardown();
}

TEST(boss_markers_dim_and_flash_by_state)
{
    M_SetupStarted("boss_markers", 1u << 10);
    const float xs[4] = { 200.0f, 232.0f, 50.0f, 300.0f };
    for (int32_t i = 0; i < 4; i++) {
        Ascii_MoveBossMarker(i, (VEC3) { xs[i], 470.0f, 0.0f });
    }
    Ascii_SetBossMarkerState(1, ASCII_BOSS_MARKER_FLASH_FAST);
    Ascii_SetBossMarkerState(3, ASCII_BOSS_MARKER_DIMMED);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 3);
    CHECK_EQ_INT(M_Sprite(0), 0x9d);
    CHECK_EQ_INT(M_Color(0), COLOR_ARGB(0xa0, 0xff, 0xff, 0xff));
    CHECK_EQ_INT(M_Sprite(1), 0x9e);
    CHECK_EQ_INT(M_Color(1), COLOR_WHITE);
    CHECK_EQ_INT(M_Sprite(2), 0x9d);
    CHECK_EQ_INT(M_Color(2), COLOR_ARGB(0x80, 0xff, 0x40, 0x40));
    Chain_RunCalc();
    M_Redraw();
    CHECK_EQ_INT(M_Sprite(1), 0x9d);
    CHECK_EQ_INT(M_Color(1), COLOR_ARGB(0xa0, 0xff, 0xff, 0xff));
    // Within 64 pixels of the player it fades: 40.5 away gives 0x88.
    Ascii_MoveBossMarker(0, (VEC3) { g_Player->pos.x + 72.5f, 470.0f, 0.0f });
    M_Redraw();
    CHECK_EQ_INT(M_Color(0), COLOR_ARGB(0x88, 0xff, 0xff, 0xff));
    M_Teardown();
}

static float M_Bottom(const int32_t quad)
{
    return GfxRecorder_Quad(quad)->vertices[2].position.y;
}

TEST(the_ring_darkens_all_but_a_square_around_the_player)
{
    M_Setup("ring");
    static const ANM_SCRIPT ring = { m_Instrs, 3, 0x100 };
    Anm_SetScriptEntry(EFFECT_FIRST_SCRIPT + 0x69, &ring);
    // The player at the play area's top left corner, at screen 32, 16:
    // only the strips right of and below the square show.
    Ascii_SetRing(0x80, 32.0f);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 3);
    const uint32_t tint = COLOR_ARGB(0x80, 0x00, 0x00, 0x00);
    CHECK(M_X(0) == 64.0f && M_Y(0) == 16.0f && M_Width(0) == 352.0f);
    CHECK(M_Bottom(0) == 464.0f);
    CHECK_EQ_INT(M_Color(0), tint);
    CHECK(M_X(1) == 32.0f && M_Y(1) == 48.0f && M_Width(1) == 32.0f);
    CHECK_EQ_INT(M_Color(1), tint);
    CHECK_EQ_INT(M_Sprite(2), 0x100);
    CHECK_EQ_INT(M_Color(2) >> 24, 0x80);
    Ascii_SetRing(0, 32.0f);
    M_Redraw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 0);
    M_Teardown();
}

static void M_SetGauge(const int16_t value)
{
    SESSION session = *g_Session;
    session.gauge.value = value;
    session.gauge.low1 = -8000;
    session.gauge.low2 = -4000;
    session.gauge.high1 = 8000;
    session.gauge.high2 = 4000;
    session.player.max_point_value = 51230;
    Session_Restore(&session);
}

TEST(summary_shows_the_gauge_in_percent_and_the_point_value)
{
    M_SetupStarted("summary", 0x1f0);
    M_SetGauge(1234);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 4 + 6 + 5);
    CHECK_EQ_INT(M_Sprite(0), 0x108);
    CHECK_EQ_INT(M_Sprite(1), 0x105);
    CHECK_EQ_INT(M_Color(1), COLOR_ARGB(0xc0, 0xff, 0xff, 0xff));
    CHECK_EQ_INT(M_Sprite(2), 0x106);
    CHECK_EQ_INT(M_Sprite(3), 0x107);
    const int32_t percent[6] = { 0x89, 0x8a, 0x93, 0x8b, 0x8c, 0x92 };
    for (int32_t i = 0; i < 6; i++) {
        CHECK_EQ_INT(M_Sprite(4 + i), percent[i]);
    }
    CHECK_EQ_INT(M_Color(4), COLOR_ARGB(0xc0, 0xff, 0xff, 0xff));
    CHECK(M_X(5) - M_X(4) == 7.0f);
    const int32_t points[5] = { 0x8d, 0x89, 0x8a, 0x8b, 0x88 };
    for (int32_t i = 0; i < 5; i++) {
        CHECK_EQ_INT(M_Sprite(10 + i), points[i]);
    }
    CHECK(M_X(10) == 143.5f && M_Y(10) == 206.5f);
    CHECK(M_X(11) == 150.5f);
    M_Teardown();
}

TEST(summary_colors_the_gauge_by_its_zone_and_caps_the_percent)
{
    M_SetupStarted("summary_zones", 0x1f0);
    const int16_t values[4] = { -9000, -5000, 9000, 5000 };
    const uint32_t colors[4] = {
        COLOR_ARGB(0xc0, 0x70, 0x70, 0xff),
        COLOR_ARGB(0xc0, 0xb0, 0xb0, 0xff),
        COLOR_ARGB(0xc0, 0xff, 0x70, 0x70),
        COLOR_ARGB(0xc0, 0xff, 0xb0, 0xb0),
    };
    for (int32_t i = 0; i < 4; i++) {
        M_SetGauge(values[i]);
        M_Redraw();
        CHECK_EQ_INT(M_Color(1), colors[i]);
        CHECK_EQ_INT(M_Color(4), colors[i]);
    }
    M_SetGauge(-10000);
    M_Redraw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 4 + 8 + 5);
    const int32_t percent[8] = {
        0x94, 0x89, 0x88, 0x88, 0x93, 0x88, 0x88, 0x92,
    };
    for (int32_t i = 0; i < 8; i++) {
        CHECK_EQ_INT(M_Sprite(4 + i), percent[i]);
    }
    M_Teardown();
}

// Starts the summary scripts again with the gauge reaching limit to each
// side.
static void M_StartWithGaugeLimit(const int16_t limit)
{
    SESSION session = *g_Session;
    session.gauge.min = (int16_t)-limit;
    session.gauge.max = limit;
    Session_Restore(&session);
    Ascii_StartScripts();
}

TEST(restarted_summary_scripts_place_the_gauge_ends_anew)
{
    M_SetupStarted("summary_restart", 0x1f0);
    M_StartWithGaugeLimit(10000);
    CHECK(g_AsciiText->summary_min.pos.x == 44.0f);
    CHECK(g_AsciiText->summary_max.pos.x == 156.0f);
    M_StartWithGaugeLimit(5000);
    CHECK(g_AsciiText->summary_min.pos.x == 72.0f);
    CHECK(g_AsciiText->summary_max.pos.x == 128.0f);
    M_Teardown();
}

TEST(demo_icon_runs_only_in_a_demo)
{
    M_Setup("demo_icon");
    Session_SetDemo(true);
    Chain_RunCalc();
    CHECK_EQ_INT(g_AsciiText->demo_icon.script_index, 11);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    CHECK_EQ_INT(M_Sprite(0), 0x10b);
    Session_SetDemo(false);
    Chain_RunCalc();
    CHECK_EQ_INT(g_AsciiText->demo_icon.script_index, 0);
    CHECK_EQ_INT(g_AsciiText->frame_counter, 2);
    M_Teardown();
}

TEST(a_tick_shows_and_counts_the_measured_tick_rate)
{
    M_Setup("tick_rate");
    FakeHost_Reset();
    Saves_ResetFrames();
    Session_SetPlaying(true);
    const BUTTONS_SAMPLE input = {};
    CHECK(Game_Tick(&input));
    CHECK(Saves_GetClock()->expected_frames == 0.0f);
    g_FakeHost.tick_rate_measured = true;
    g_FakeHost.tick_rate = 45.0f;
    CHECK(Game_Tick(&input));
    CHECK(!g_FakeHost.tick_rate_measured);
    CHECK_EQ_STR(g_AsciiText->frame_rate, "45.00fps");
    CHECK(Saves_GetClock()->expected_frames == 60.0f);
    CHECK(Saves_GetClock()->achieved_frames == 48.0f);
    Session_SetPlaying(false);
    Saves_ResetFrames();
    M_Teardown();
}

TEST(a_tick_keeps_the_screen_of_the_tick_before)
{
    Playfield_Reset();
    Session_Reset();
    GfxRecorder_Start();
    GameTime_Resume();
    m_Directory = TestDir_Prepare("keeps_screen");
    M_WriteAnm("text.anm");
    M_WriteAnm("ascii.anm");
    M_WriteAnm("capture.anm");
    M_WriteAnm("nowloading.anm");
    Th08Data_OpenFiles(m_Directory);
    CHECK(Result_Log(Game_Init(), LOG_LEVEL_ERROR));
    Gfx_BeginTick((GFX_COLOR) {});
    CHECK(GfxRecorder_ScreenPreserved());
    Gfx_EndTick();
    Gfx_SetPersistentScreen(GFX_KEEP_NOTHING);
    Game_Shutdown();
    Th08Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

TEST(a_replay_shows_its_recorded_frame_rate_under_the_play_area)
{
    M_Setup("replay_rate");
    Replay_Reset();
    Session_SetPlaying(true);
    Session_SetReplay(true);
    Ascii_SetFrameRate(59.5f);
    // The load starts the timer; a draw measures once half a second
    // passed since.
    Ascii_MeasureLoad();
    g_FakeHost.wall_clock += 1000;
    M_Draw();
    // "59.50fps", then the replay's 60.
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 10);
    CHECK(M_X(8) == 383.5f && M_Y(8) == 447.5f);
    CHECK_EQ_INT(M_Color(8), COLOR_ARGB(0xff, 0xff, 0xff, 0xd0));
    CHECK_EQ_INT(g_AsciiText->color, COLOR_WHITE);
    Session_SetReplay(false);
    Session_SetPlaying(false);
    M_Teardown();
}

TEST(a_replay_shows_its_recorded_frame_rate_only_from_a_measurement)
{
    M_Setup("replay_rate_timed");
    Replay_Reset();
    Session_SetPlaying(true);
    Session_SetReplay(true);
    Ascii_SetFrameRate(59.5f);
    // The load measures without showing the rate; a draw 499 ms later
    // does not measure.
    Ascii_MeasureLoad();
    g_FakeHost.wall_clock += 1000;
    Ascii_MeasureLoad();
    g_FakeHost.wall_clock += 499;
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 8);
    Session_SetReplay(false);
    Session_SetPlaying(false);
    M_Teardown();
}

TEST(a_clock_that_went_back_starts_the_replay_rate_timer_again)
{
    M_Setup("replay_rate_back");
    Replay_Reset();
    Session_SetPlaying(true);
    Session_SetReplay(true);
    Ascii_SetFrameRate(59.5f);
    g_FakeHost.wall_clock += 1000;
    Ascii_MeasureLoad();
    // 600 ms back: the draw starts the timer there and does not measure.
    g_FakeHost.wall_clock -= 600;
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 8);
    Session_SetReplay(false);
    Session_SetPlaying(false);
    M_Teardown();
}

TEST(a_dropped_calc_skips_the_replay_rate_measurement)
{
    M_Setup("replay_rate_dropped");
    Replay_Reset();
    Session_SetPlaying(true);
    Session_SetReplay(true);
    Ascii_SetFrameRate(59.5f);
    Ascii_MeasureLoad();
    g_FakeHost.wall_clock += 1000;
    Ascii_SkipMeasure(true);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 8);
    Ascii_SkipMeasure(false);
    Session_SetReplay(false);
    Session_SetPlaying(false);
    M_Teardown();
}

TEST(frame_rate_keeps_the_text_style)
{
    M_Setup("frame_rate");
    Ascii_SetFrameRate(59.5f);
    CHECK_EQ_STR(g_AsciiText->frame_rate, "59.50fps");
    Ascii_SetColor(COLOR_ARGB(0xff, 0x10, 0x20, 0x30));
    Ascii_SetScale(2.0f, g_AsciiText->scale_y);
    Ascii_SetHighlight(true);
    Ascii_SetInArena(true);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 8);
    CHECK_EQ_INT(M_Color(0), COLOR_WHITE);
    CHECK(M_X(0) == 511.5f && M_Y(0) == 463.5f);
    CHECK_EQ_INT(g_AsciiText->color, COLOR_ARGB(0xff, 0x10, 0x20, 0x30));
    CHECK(g_AsciiText->scale_x == 2.0f);
    CHECK(g_AsciiText->highlight && g_AsciiText->in_arena);
    SETTINGS settings = *g_Settings;
    settings.show_fps = false;
    Settings_Set(&settings);
    Ascii_AddString((VEC3) { 10.0f, 20.0f, 0.0f }, "A");
    M_Redraw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    settings = *g_Settings;
    settings.show_fps = true;
    Settings_Set(&settings);
    Ascii_HideFrameRate(true);
    Ascii_AddString((VEC3) { 10.0f, 20.0f, 0.0f }, "A");
    M_Redraw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    Ascii_HideFrameRate(false);
    M_Teardown();
}
