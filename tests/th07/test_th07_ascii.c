#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th07/fakes/fake.h"
#include "tests/th07/th07_anm_builder.h"
#include "tests/th07/th07_data.h"
#include "th07/anm.h"
#include "th07/ascii.h"
#include "th07/data.h"
#include "th07/game_time.h"
#include "th07/player.h"
#include "th07/playfield.h"
#include "th07/session.h"
#include "th07/settings.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "stg/chain.h"

#include <SDL3/SDL.h>
#include <string.h>

#define I(x) { .i = (x) }
#define F(x) { .f = (x) }
#define INSTR(op_, ...)                                                        \
    {                                                                          \
        .opcode = (op_),                                                       \
        .args = { __VA_ARGS__ },                                               \
    }
#define M_SPRITE_COUNT 0x200

static const TH07_DATA_FILE m_Version = { "th07_0100b.ver", "0100b" };
static char *m_Directory;
static ANM_INSTR m_Instrs[] = {
    INSTR(3, I(0)),
    INSTR(20),
    INSTR(-1),
};

// The summary's script places it at 100, 200 with alpha 0xc0.
static ANM_INSTR m_SummaryInstrs[] = {
    INSTR(3, I(0)),    INSTR(6, F(100.0f), F(200.0f), F(0.0f)),
    INSTR(8, I(0xc0)), INSTR(20),
    INSTR(-1),
};

static ANM_SCRIPT m_Scripts[8];

static void M_WriteAnm(const char *const name)
{
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 256, 256, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 8.0f, 8.0f);
    AnmBuilder_WriteFile(&builder, m_Directory, name);
}

// Gives sprite i u0 = i / 1024 and the scripts in the mask scripts (3 to 7)
// sprite 0x100 + script.
static void M_SetEntries(const uint32_t scripts)
{
    for (int32_t i = 0; i < M_SPRITE_COUNT; i++) {
        const float u = (float)i / 1024.0f;
        const ANM_SPRITE sprite = {
            .slot = 1,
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
    for (int32_t i = 3; i < 8; i++) {
        if ((scripts & 1u << i) != 0) {
            m_Scripts[i] = (ANM_SCRIPT) {
                i == 4 ? m_SummaryInstrs : m_Instrs,
                i == 4 ? 5 : 3,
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
    memset(&fake_PlayerState, 0, sizeof(fake_PlayerState));
    GfxRecorder_Start();
    GameTime_Resume();
    m_Directory = TestDir_Prepare(case_name);
    Th07Data_WriteArchive(m_Directory, &m_Version, 1);
    Th07Data_WriteMusic(m_Directory, nullptr, 0);
    char *const data = Str_Format("%s/data", m_Directory);
    CHECK(SDL_CreateDirectory(data));
    Mem_Free(data);
    M_WriteAnm("data/ascii.anm");
    if (capture) {
        M_WriteAnm("data/capture.anm");
    }
    CHECK(Result_Log(Th07Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    Playfield_ResetArea();
    Playfield_Update();
    Playfield_SetViewport(true);
    fake_PlayerState.pos = (VEC3) { 1000.0f, 1000.0f, 0.0f };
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
    M_SetEntries(0xf8);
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
    Th07Data_Unmount();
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

static int32_t M_Sprite(const int32_t quad)
{
    return (int32_t)(GfxRecorder_Quad(quad)->vertices[0].uv.x * 1024.0f);
}

// Returns the pixel quad's corner was placed at; its pre-transformed
// vertex lies half a pixel before it.
static float M_X(const int32_t quad)
{
    return GfxRecorder_Quad(quad)->vertices[0].position.x + 0.5f;
}

static float M_Y(const int32_t quad)
{
    return GfxRecorder_Quad(quad)->vertices[0].position.y + 0.5f;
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

TEST(initialize_keeps_the_summary_and_resends_its_interrupt)
{
    M_Setup("initialize");
    Ascii_SetGlyphWidth(11);
    Ascii_SetSummaryInterrupt(3);
    Ascii_ColorBossMarker(2, true);
    Ascii_AddString((VEC3) {}, "A");
    Ascii_Reset();
    CHECK_EQ_INT(g_AsciiText->glyph_width, 14);
    CHECK_EQ_INT(g_AsciiText->string_count, 0);
    CHECK_EQ_INT(g_AsciiText->summary.pending_interrupt, 3);
    CHECK(g_AsciiText->boss_marker_blue[2]);
    CHECK_EQ_INT(g_AsciiText->digit.anchor, 0);
    M_Teardown();
}

TEST(strings_advance_by_glyph_width_and_scale)
{
    M_Setup("strings");
    Ascii_SetScale(2.0f, 0.5f);
    Ascii_SetGlyphWidth(11);
    Ascii_SetColor(COLOR_ARGB(0xff, 0x10, 0x20, 0x30));
    Ascii_AddString((VEC3) { 100.0f, 50.0f, 0.0f }, "AB C\nD");
    Ascii_SetHighlight(true);
    Ascii_AddFormat((VEC3) { 10.0f, 20.0f, 0.0f }, "%c", 'A');
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 5);
    CHECK_EQ_INT(M_Sprite(0), 'A' - 1);
    CHECK(M_X(0) == 100.0f && M_Y(0) == 50.0f);
    CHECK(M_X(1) == 106.0f);
    CHECK(M_X(2) == 116.0f);
    CHECK(M_X(3) == 100.0f && M_Y(3) == 82.0f);
    const GFX_RECORDED_QUAD *const glyph = GfxRecorder_Quad(0);
    CHECK(
        glyph->vertices[1].position.x - glyph->vertices[0].position.x == 4.0f);
    CHECK(
        glyph->vertices[2].position.y - glyph->vertices[0].position.y == 16.0f);
    CHECK_EQ_INT(M_Color(0), COLOR_ARGB(0xff, 0x10, 0x20, 0x30));
    CHECK_EQ_INT(M_Sprite(4), 'A' + 0x7c);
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
    for (int32_t i = 0; i < 60; i++) {
        Chain_RunCalc();
    }
    CHECK(popup->active);
    CHECK(popup->pos.y == 6.0f);
    Chain_RunCalc();
    CHECK(!popup->active);
    M_Teardown();
}

TEST(popups_move_and_count_at_the_game_speed)
{
    M_Setup("popup_speed");
    Ascii_AddPopup2((VEC3) {}, -3, COLOR_WHITE);
    const ASCII_POPUP *const popup = &g_AsciiText->popups[0x2d0];
    CHECK_EQ_INT(popup->digits[0], 10);
    GameTime_SlowDown(0.5f);
    Chain_RunCalc();
    Chain_RunCalc();
    Chain_RunCalc();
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
    M_Teardown();
}

TEST(popups_fade_near_the_player_and_swap_digits_late)
{
    M_Setup("popup_draw");
    Ascii_AddPopup2(
        (VEC3) { 10.0f, 20.0f, 0.0f }, -1, COLOR_ARGB(0xff, 0x00, 0xff, 0x00));
    Ascii_AddPopup2(
        (VEC3) { 10.0f, 20.0f, 0.0f }, 7, COLOR_ARGB(0xff, 0x00, 0xff, 0x00));
    M_Run(52);
    Ascii_AddPopup(
        (VEC3) { 10.0f, 20.0f, 0.0f }, 105, COLOR_ARGB(0xff, 0x00, 0xff, 0x00));
    fake_PlayerState.pos = (VEC3) { 74.0f, 68.0f, 0.0f };
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 5);
    CHECK_EQ_INT(M_Sprite(0), 1);
    CHECK_EQ_INT(M_Sprite(1), 0);
    CHECK_EQ_INT(M_Sprite(2), 5);
    CHECK(M_X(0) == 26.0f && M_X(1) == 34.0f);
    CHECK_EQ_INT(M_Color(0), COLOR_ARGB(0x7a, 0x00, 0xff, 0x00));
    CHECK_EQ_INT(GfxRecorder_Quad(0)->state.depth_test, GFX_DEPTH_ALWAYS);
    CHECK_EQ_INT(M_Sprite(3), 10);
    CHECK_EQ_INT(M_Sprite(4), 7 + 0xb);
    M_Teardown();
}

TEST(popup_alpha_bounds)
{
    M_Setup("popup_alpha");
    Ascii_AddPopup2((VEC3) { 10.0f, 20.0f, 0.0f }, 3, COLOR_WHITE);
    M_Run(56);
    Ascii_AddPopup((VEC3) { 10.0f, 20.0f, 0.0f }, 1, COLOR_WHITE);
    fake_PlayerState.pos = (VEC3) { 42.75f, 77.75f, 0.0f };
    M_Draw();
    CHECK_EQ_INT(M_Color(0) >> 24, 0x6d);
    CHECK_EQ_INT(M_Sprite(1), 3 + 0x15);
    M_Teardown();
    M_Setup("popup_alpha_near");
    Ascii_AddPopup((VEC3) { 10.0f, 20.0f, 0.0f }, 1, COLOR_WHITE);
    fake_PlayerState.pos = (VEC3) { 42.0f, 36.0f, 0.0f };
    M_Draw();
    CHECK_EQ_INT(M_Color(0) >> 24, 0x50);
    M_Teardown();
    M_Setup("popup_alpha_far");
    Ascii_AddPopup((VEC3) { 10.0f, 20.0f, 0.0f }, 1, COLOR_WHITE);
    M_Draw();
    CHECK_EQ_INT(M_Color(0) >> 24, 0xd0);
    M_Teardown();
}

TEST(boss_markers_fade_near_the_player_and_turn_blue)
{
    M_SetupStarted("boss_markers", 1u << 6);
    const float xs[4] = { 200.0f, 232.0f, 50.0f, 300.0f };
    for (int32_t i = 0; i < 4; i++) {
        Ascii_MoveBossMarker(i, (VEC3) { xs[i], 470.0f, 0.0f });
    }
    Ascii_ColorBossMarker(3, true);
    fake_PlayerState.pos.x = 160.0f;
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 3);
    CHECK_EQ_INT(M_Sprite(0), 0x106);
    CHECK_EQ_INT(M_Color(0), COLOR_ARGB(0x40, 0xff, 0xff, 0xff));
    CHECK_EQ_INT(M_Color(1), COLOR_ARGB(0x80, 0xff, 0xff, 0xff));
    CHECK_EQ_INT(M_Color(2), COLOR_ARGB(0x80, 0x40, 0x40, 0xff));
    M_Teardown();
}

TEST(boss_markers_beyond_64_pixels_stay_dim)
{
    M_SetupStarted("boss_markers_far", 1u << 6);
    Ascii_MoveBossMarker(0, (VEC3) { 392.0f, 470.0f, 0.0f });
    fake_PlayerState.pos.x = 296.0f;
    M_Draw();
    CHECK_EQ_INT(M_Color(0), COLOR_ARGB(0xb0, 0xff, 0xff, 0xff));
    M_Teardown();
}

static void M_ShowSummary(void)
{
    SESSION session = *g_Session;
    session.cherry.offset = 777;
    session.cherry.value = 777;
    session.cherry.max = 777;
    session.cherry.plus = 777;
    Session_Restore(&session);
}

TEST(summary_shows_cherry_and_its_maximum)
{
    M_SetupStarted("summary", 0x38);
    M_ShowSummary();
    SESSION session = *g_Session;
    session.cherry.value = 777 + 12345;
    session.cherry.max = 777 + 1000000;
    Session_Restore(&session);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1 + 5 + 7 + 1);
    CHECK_EQ_INT(M_Sprite(0), 0x104);
    CHECK_EQ_INT(M_Sprite(1), 0x85);
    CHECK(M_X(1) == 149.0f && M_Y(1) == 207.0f);
    CHECK(M_X(5) == 177.0f);
    CHECK_EQ_INT(M_Color(1), COLOR_ARGB(0xc0, 0xff, 0xff, 0xff));
    CHECK_EQ_INT(M_Sprite(6), 0x85);
    CHECK(M_X(6) == 193.0f);
    CHECK_EQ_INT(M_Color(6), COLOR_ARGB(0xc0, 0xf0, 0xd0, 0xe0));
    CHECK_EQ_INT(M_Sprite(13), 0x84);
    CHECK(M_X(13) == 177.0f && M_Y(13) == 198.0f);
    CHECK_EQ_INT(M_Color(13), COLOR_ARGB(0xc0, 0xc0, 0x80, 0xb0));
    M_Teardown();
}

TEST(summary_colors_full_and_high_cherry)
{
    M_SetupStarted("summary_full", 0x38);
    M_ShowSummary();
    SESSION session = *g_Session;
    session.cherry.value = 777 + 50000;
    session.cherry.max = 777 + 60000;
    Session_Restore(&session);
    M_Draw();
    CHECK_EQ_INT(M_Color(1), COLOR_ARGB(0xc0, 0xff, 0xff, 0x80));
    M_Teardown();
    M_SetupStarted("summary_max", 0x38);
    M_ShowSummary();
    session = *g_Session;
    session.cherry.value = 777 + 60000;
    session.cherry.max = 777 + 60000;
    Session_Restore(&session);
    M_Draw();
    CHECK_EQ_INT(M_Color(1), COLOR_ARGB(0xc0, 0xff, 0xd0, 0x80));
    M_Teardown();
}

TEST(summary_pulses_during_the_border_with_the_bomb_icon)
{
    M_SetupStarted("summary_border", 0x38);
    M_ShowSummary();
    SESSION session = *g_Session;
    session.cherry.plus = 777 + 27000;
    Session_Restore(&session);
    fake_PlayerState.border_state = PLAYER_BORDER_RUNNING;
    M_Draw();
    const int32_t count = GfxRecorder_QuadCount();
    CHECK_EQ_INT(count, 1 + 1 + 1 + 5 + 1);
    CHECK_EQ_INT(M_Sprite(3), 0x86);
    CHECK(M_X(3) == 149.0f && M_Y(3) == 194.0f);
    CHECK(M_X(4) == 159.0f);
    CHECK(GfxRecorder_Quad(3)->vertices[1].position.x == 160.5f);
    CHECK_EQ_INT(M_Color(3), COLOR_ARGB(0xc0, 0xff, 0x87, 0x87));
    CHECK_EQ_INT(M_Sprite(count - 1), 0x105);
    CHECK(M_X(count - 1) == 120.0f && M_Y(count - 1) == 204.0f);
    M_Teardown();
}

TEST(summary_hides_the_bomb_icon_unless_the_border_runs)
{
    M_SetupStarted("summary_border_pending", 0x38);
    M_ShowSummary();
    fake_PlayerState.border_state = PLAYER_BORDER_PENDING;
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1 + 1 + 1 + 1);
    M_Teardown();
}

TEST(demo_icon_runs_only_in_a_demo)
{
    M_Setup("demo_icon");
    Session_SetDemo(true);
    Chain_RunCalc();
    CHECK_EQ_INT(g_AsciiText->demo_icon.script_index, 7);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    CHECK_EQ_INT(M_Sprite(0), 0x107);
    Session_SetDemo(false);
    Chain_RunCalc();
    CHECK_EQ_INT(g_AsciiText->demo_icon.script_index, 0);
    M_Teardown();
}

TEST(replay_rate_follows_only_a_playing_replay)
{
    M_Setup("replay_rate");
    Session_SetReplay(true);
    Session_SetPlaying(true);
    fake_Replay.playback.fps = 42;
    Ascii_SetFrameRate(60.0f);
    CHECK_EQ_STR(g_AsciiText->replay_rate, "42");
    fake_Replay.playback.fps = 30;
    Session_SetPlaying(false);
    Ascii_SetFrameRate(60.0f);
    CHECK_EQ_STR(g_AsciiText->replay_rate, "42");
    Session_SetPlaying(true);
    Session_SetReplay(false);
    Ascii_SetFrameRate(60.0f);
    CHECK_EQ_STR(g_AsciiText->replay_rate, "42");
    M_Teardown();
}

TEST(frame_rate_keeps_its_style_and_shows_replay_speed)
{
    M_Setup("frame_rate");
    Session_SetReplay(true);
    Session_SetPlaying(true);
    fake_Replay.playback.fps = 42;
    Ascii_SetFrameRate(59.5f);
    Ascii_Reset();
    Ascii_SetColor(COLOR_ARGB(0xff, 0x10, 0x20, 0x30));
    Ascii_SetScale(2.0f, g_AsciiText->scale_y);
    Ascii_SetHighlight(true);
    Ascii_SetInArena(true);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 10);
    CHECK_EQ_INT(M_Color(0), COLOR_WHITE);
    CHECK(M_X(0) == 512.0f && M_Y(0) == 464.0f);
    CHECK_EQ_INT(M_Color(8), COLOR_ARGB(0xff, 0xff, 0xff, 0xd0));
    CHECK(M_X(8) == 384.0f && M_Y(8) == 448.0f);
    CHECK_EQ_INT(g_AsciiText->color, COLOR_ARGB(0xff, 0x10, 0x20, 0x30));
    CHECK(g_AsciiText->scale_x == 2.0f);
    CHECK(g_AsciiText->highlight && g_AsciiText->in_arena);
    Gfx_BeginTick((GFX_COLOR) {});
    fake_Replay.playback.fps_warning = true;
    M_Draw();
    CHECK_EQ_INT(M_Color(8), COLOR_ARGB(0xff, 0xff, 0x40, 0x40));
    SETTINGS settings = *g_Settings;
    settings.show_fps = false;
    Settings_Set(&settings);
    Ascii_AddString((VEC3) { 10.0f, 20.0f, 0.0f }, "A");
    Gfx_BeginTick((GFX_COLOR) {});
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    settings = *g_Settings;
    settings.show_fps = true;
    Settings_Set(&settings);
    Ascii_HideFrameRate(true);
    Ascii_Reset();
    CHECK(g_AsciiText->hide_frame_rate);
    Ascii_AddString((VEC3) { 10.0f, 20.0f, 0.0f }, "A");
    Gfx_BeginTick((GFX_COLOR) {});
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    CHECK(M_X(0) == 10.0f && M_Y(0) == 20.0f);
    Ascii_HideFrameRate(false);
    Gfx_BeginTick((GFX_COLOR) {});
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 10);
    settings = *g_Settings;
    settings.show_fps = false;
    Settings_Set(&settings);
    Session_SetReplay(false);
    fake_Replay.playback.fps_warning = false;
    M_Teardown();
}
