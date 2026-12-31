#include "tests/gfx_recorder.h"
#include "tests/host_fake.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th11/th11_anm_builder.h"
#include "tests/th11/th11_data.h"
#include "th11/ascii.h"
#include "th11/chain.h"
#include "th11/frame_timing.h"
#include "th11/game.h"
#include "th11/game_time.h"
#include "th11/random.h"
#include "th11/render.h"

#include "core/base/color.h"
#include "core/base/memory.h"

#include <limits.h>
#include <string.h>

#define M_TEXTURE_WIDTH 1024
#define M_SPRITE_COUNT 288

static const TH11_DATA_FILE m_Version = { "th11_0100a.ver", "0100a" };
static ANM_BUILDER m_Builder;
static char *m_Directory;
static MAT4 m_AfterOverlay;
static MAT4 m_AfterNormal;

static void M_WriteFile(void)
{
    AnmBuilder_Init(&m_Builder);
    ANM_BUILDER_ANM *const anm =
        AnmBuilder_Add(&m_Builder, M_TEXTURE_WIDTH, 16, "@");
    for (int32_t i = 0; i < M_SPRITE_COUNT; i++) {
        AnmBuilder_AddSprite(anm, i, (float)i, 0, 8, 8);
    }
    const int32_t script = AnmBuilder_BeginScript(anm, 0);
    const uint32_t random[3] = { 10000, 0, 10 };
    AnmBuilder_Instr(anm, script, 25, 0, 0, random, 3);
    AnmBuilder_End(anm, script);
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "ascii.anm");
}

static void M_OpenFiles(const char *const name)
{
    m_Directory = TestDir_Prepare(name);
    Th11Data_WriteArchive(m_Directory, &m_Version, 1);
    M_WriteFile();
    GfxRecorder_Start();
    CHECK(Result_Log(Th11Data_Mount(m_Directory), LOG_LEVEL_ERROR));
}

static void M_CloseFiles(void)
{
    Th11Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

static void M_SetupFiles(const char *const name)
{
    M_OpenFiles(name);
    GameTime_Resume();
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    Render_Reset();
}

static void M_Setup(const char *const name, const bool active)
{
    M_SetupFiles(name);
    CHECK(Result_Log(Ascii_Register(), LOG_LEVEL_ERROR));
    Ascii_HideFrameRate(true);
    if (active) {
        Ascii_Activate();
    }
}

static void M_Teardown(void)
{
    Chain_Shutdown();
    Render_Shutdown();
    Anm_Shutdown();
    M_CloseFiles();
}

static void M_Draw(void)
{
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
}

static int32_t M_Sprite(const int32_t index)
{
    const float u = GfxRecorder_Quad(index)->vertices[0].uv.x;
    return (int32_t)(u * M_TEXTURE_WIDTH + 0.5f);
}

static float M_X(const int32_t index)
{
    return GfxRecorder_Quad(index)->vertices[0].position.x;
}

static float M_Y(const int32_t index)
{
    return GfxRecorder_Quad(index)->vertices[0].position.y;
}

static uint32_t M_Color(const int32_t index)
{
    const GFX_COLOR color = GfxRecorder_Quad(index)->vertices[0].color;
    return (uint32_t)color.alpha << 24 | (uint32_t)color.red << 16
        | (uint32_t)color.green << 8 | color.blue;
}

TEST(register_binds_without_running_a_script_and_waits_for_activation)
{
    M_SetupFiles("register");
    const uint32_t generated = g_Random->generated;
    const uint32_t effects = g_EffectRandom->generated;
    CHECK(Result_Log(Ascii_Register(), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(g_Random->generated, generated);
    CHECK_EQ_INT(g_EffectRandom->generated, effects);
    CHECK(Anm_GetFile(ASCII_SLOT) != nullptr);
    CHECK(Anm_GetFile(0) == nullptr);
    CHECK(Anm_GetFile(3) == nullptr);
    CHECK(g_AsciiText->registered && !g_AsciiText->active);
    CHECK(g_AsciiText->glyph.script == nullptr);
    CHECK_EQ_INT(g_AsciiText->glyph.sprite, 0);
    CHECK_EQ_INT(g_AsciiText->glyph_advance, 9);
    Ascii_AddString((VEC3) { 100, 50, 0 }, "A");
    CHECK_EQ_INT(Chain_RunCalc(), CHAIN_RUN_CONTINUE);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 0);
    CHECK_EQ_INT(g_AsciiText->string_count, 2);
    CHECK_EQ_STR(g_AsciiText->strings[1].text, "0.1fps");
    CHECK_EQ_INT(g_AsciiText->update_count, 0);
    Ascii_Activate();
    Ascii_HideFrameRate(true);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 7);
    CHECK_EQ_INT(Chain_RunCalc(), CHAIN_RUN_CONTINUE);
    CHECK_EQ_INT(g_AsciiText->string_count, 0);
    CHECK_EQ_INT(g_AsciiText->update_count, 1);
    M_Teardown();
    CHECK(!g_AsciiText->registered && !g_AsciiText->active);
    CHECK(g_AsciiText->glyph.sprite_data == nullptr);
}

TEST(repeated_registration_removes_callbacks_and_frees_owned_slots)
{
    M_Setup("repeat-register", true);
    CHECK(Result_Ignore(Anm_Load(0, "ascii.anm")));
    Ascii_AddString((VEC3) { 100, 50, 0 }, "old");
    CHECK(Result_Log(Ascii_Register(), LOG_LEVEL_ERROR));
    CHECK(Anm_GetFile(0) == nullptr);
    CHECK_EQ_INT(g_AsciiText->string_count, 0);
    Ascii_HideFrameRate(true);
    Ascii_Activate();
    Ascii_SetLifetime(2);
    Ascii_AddString((VEC3) { 100, 50, 0 }, "A");
    CHECK_EQ_INT(Chain_RunCalc(), CHAIN_RUN_CONTINUE);
    CHECK_EQ_INT(g_AsciiText->strings[0].remaining_frames, 1);
    CHECK_EQ_INT(g_AsciiText->update_count, 1);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    CHECK(Result_Ignore(Anm_Load(0, "ascii.anm")));
    Chain_Shutdown();
    CHECK(Anm_GetFile(0) == nullptr);
    CHECK(Anm_GetFile(ASCII_SLOT) == nullptr);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 0);
    M_Teardown();
}

TEST(failed_registration_leaves_no_callbacks_and_allows_retry)
{
    M_SetupFiles("register-failure");
    CHECK(Result_Ignore(Anm_Load(0, "ascii.anm")));
    const char invalid[] = "invalid ANM";
    Th11Data_WriteFile(m_Directory, "ascii.anm", invalid, sizeof(invalid));
    CHECK(!Result_Ignore(Ascii_Register()));
    CHECK(!g_AsciiText->registered);
    CHECK(Anm_GetFile(0) == nullptr);
    CHECK(Anm_GetFile(ASCII_SLOT) == nullptr);
    CHECK_EQ_INT(Chain_RunCalc(), CHAIN_RUN_QUIT);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 0);
    M_WriteFile();
    CHECK(Result_Log(Ascii_Register(), LOG_LEVEL_ERROR));
    Ascii_HideFrameRate(true);
    Ascii_Activate();
    Ascii_AddString((VEC3) { 0 }, "A");
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    M_Teardown();
}

TEST(append_snapshots_settings_and_formats_without_overflow)
{
    M_Setup("snapshot", true);
    Ascii_SetColor(COLOR_ARGB(0x81, 0x23, 0x45, 0x67));
    Ascii_SetScale(2, 3);
    Ascii_SetInPlayArea(true);
    Ascii_SetShadow(true);
    Ascii_SetFont(ASCII_FONT_NUMBER);
    Ascii_SetOverlay(true);
    Ascii_SetLifetime(12);
    Ascii_AddFormat((VEC3) { 12, 34, 56 }, "%d%%%s", 42, "ok");
    Ascii_SetColor(COLOR_WHITE);
    Ascii_SetScale(1, 1);
    Ascii_SetInPlayArea(false);
    Ascii_SetShadow(false);
    Ascii_SetFont(ASCII_FONT_NORMAL);
    Ascii_SetOverlay(false);
    Ascii_SetLifetime(0);
    const ASCII_STRING *const string = &g_AsciiText->strings[0];
    CHECK_EQ_STR(string->text, "42%ok");
    CHECK(string->pos.x == 12 && string->pos.y == 34 && string->pos.z == 56);
    CHECK_EQ_INT(string->color, 0x81234567);
    CHECK(string->scale_x == 2 && string->scale_y == 3);
    CHECK(string->in_play_area && string->shadow && string->overlay);
    CHECK_EQ_INT(string->font, ASCII_FONT_NUMBER);
    CHECK_EQ_INT(string->remaining_frames, 12);
    char long_text[1024];
    memset(long_text, 'a', sizeof(long_text) - 1);
    long_text[sizeof(long_text) - 1] = '\0';
    Ascii_AddString((VEC3) { 0 }, long_text);
    Ascii_AddFormat((VEC3) { 0 }, "%s%s", long_text, long_text);
    CHECK_EQ_INT(strlen(g_AsciiText->strings[1].text), 255);
    CHECK_EQ_INT(strlen(g_AsciiText->strings[2].text), 255);
    M_Teardown();
}

TEST(full_queue_keeps_records_but_small_print_changes_its_last_font)
{
    M_Setup("full", true);
    for (int32_t i = 0; i < ASCII_STRING_COUNT; i++) {
        Ascii_AddFormat((VEC3) { (float)i, 0, 0 }, "%d", i);
    }
    Ascii_AddString((VEC3) { 0 }, "discard");
    Ascii_AddFormatSmall((VEC3) { 0 }, "%s", "also discard");
    CHECK_EQ_INT(g_AsciiText->string_count, 320);
    CHECK_EQ_STR(g_AsciiText->strings[0].text, "0");
    CHECK_EQ_STR(g_AsciiText->strings[319].text, "319");
    CHECK_EQ_INT(g_AsciiText->strings[318].font, ASCII_FONT_NORMAL);
    CHECK_EQ_INT(g_AsciiText->strings[319].font, ASCII_FONT_SMALL);
    M_Teardown();
}

TEST(lifetimes_decrement_before_stable_compaction_and_pause_holds_them)
{
    M_Setup("lifetimes", true);
    Ascii_AddString((VEC3) { 0 }, "zero");
    Ascii_SetLifetime(2);
    Ascii_AddString((VEC3) { 0 }, "two");
    Ascii_SetLifetime(-1);
    Ascii_AddString((VEC3) { 0 }, "negative");
    Ascii_SetLifetime(1);
    Ascii_AddString((VEC3) { 0 }, "one");
    Ascii_SetLifetime(INT32_MIN);
    Ascii_AddString((VEC3) { 0 }, "wrapped");
    const uint32_t identity = g_AsciiText->strings[1].presentation_generation;
    Chain_SetPaused(true);
    Chain_RunCalc();
    CHECK_EQ_INT(g_AsciiText->string_count, 5);
    CHECK_EQ_INT(g_AsciiText->update_count, 0);
    Chain_SetPaused(false);
    Chain_RunCalc();
    CHECK_EQ_INT(g_AsciiText->string_count, 3);
    CHECK_EQ_STR(g_AsciiText->strings[0].text, "two");
    CHECK_EQ_INT(g_AsciiText->strings[0].remaining_frames, 1);
    CHECK_EQ_INT(g_AsciiText->strings[0].presentation_generation, identity);
    CHECK_EQ_STR(g_AsciiText->strings[1].text, "one");
    CHECK_EQ_INT(g_AsciiText->strings[1].remaining_frames, 0);
    CHECK_EQ_STR(g_AsciiText->strings[2].text, "wrapped");
    CHECK_EQ_INT(g_AsciiText->strings[2].remaining_frames, INT32_MAX);
    Chain_RunCalc();
    CHECK_EQ_INT(g_AsciiText->string_count, 2);
    CHECK_EQ_INT(g_AsciiText->strings[0].remaining_frames, 0);
    Chain_RunCalc();
    CHECK_EQ_INT(g_AsciiText->string_count, 1);
    CHECK_EQ_STR(g_AsciiText->strings[0].text, "wrapped");
    M_Teardown();
}

TEST(normal_and_small_fonts_scale_advances_lines_and_sample_differently)
{
    M_Setup("normal-small", true);
    Ascii_SetScale(2, 3);
    Ascii_AddString((VEC3) { 100, 50, 0 }, "A B\nC");
    Ascii_AddFormatSmall((VEC3) { 200, 150, 0 }, "A B\nC");
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 6);
    CHECK_EQ_INT(M_Sprite(0), 'A' - 32);
    CHECK_EQ_INT(M_Sprite(3), 'A' + 0x42);
    CHECK(M_X(0) == 99.5f && M_X(1) == 135.5f && M_X(2) == 99.5f);
    CHECK(M_Y(2) == 91.5f);
    CHECK(M_X(3) == 199.5f && M_X(4) == 227.5f && M_X(5) == 199.5f);
    CHECK(M_Y(5) == 176.5f);
    for (int32_t i = 0; i < 6; i++) {
        const GFX_VERTEX *const vertices = GfxRecorder_Quad(i)->vertices;
        CHECK(vertices[1].position.x - vertices[0].position.x == 16);
        CHECK(vertices[2].position.y - vertices[0].position.y == 24);
    }
    CHECK(GfxRecorder_Quad(0)->state.filter == GFX_FILTER_NEAREST);
    CHECK(GfxRecorder_Quad(3)->state.filter == GFX_FILTER_LINEAR);
    CHECK_EQ_INT(g_AsciiText->glyph.draw_mode, ANM_DRAW_MODE_UNROTATED);
    CHECK(!g_AsciiText->glyph.point_filter);
    CHECK_EQ_INT(g_AsciiText->font, ASCII_FONT_NORMAL);
    M_Teardown();
}

TEST(number_font_maps_symbols_and_keeps_period_advance_across_whitespace)
{
    M_Setup("number", true);
    Ascii_SetScale(2, 2);
    Ascii_SetFont(ASCII_FONT_NUMBER);
    Ascii_AddString((VEC3) { 10, 20, 0 }, ". 1\n. /+-*%$");
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 9);
    CHECK_EQ_INT(M_Sprite(0), 242);
    CHECK_EQ_INT(M_Sprite(1), '1' + 0xb3);
    CHECK_EQ_INT(M_Sprite(2), 242);
    CHECK(M_X(0) == 9.5f && M_X(1) == 25.5f);
    CHECK(M_X(2) == 9.5f && M_Y(2) == 39.5f);
    CHECK(M_X(3) == 25.5f);
    for (int32_t i = 3; i < 9; i++) {
        CHECK_EQ_INT(M_Sprite(i), i == 8 ? 260 : 234 + i);
        CHECK(GfxRecorder_Quad(i)->state.filter == GFX_FILTER_LINEAR);
    }
    M_Teardown();
}

TEST(rate_font_maps_suffix_and_uses_twelve_pixel_advance)
{
    M_Setup("rate", true);
    Ascii_SetScale(1.5f, 2);
    Ascii_SetFont(ASCII_FONT_RATE);
    Ascii_AddString((VEC3) { 10, 20, 0 }, "1/.s\n0");
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 5);
    CHECK_EQ_INT(M_Sprite(0), '1' + 0xc3);
    CHECK_EQ_INT(M_Sprite(1), 253);
    CHECK_EQ_INT(M_Sprite(2), 254);
    CHECK_EQ_INT(M_Sprite(3), 255);
    CHECK(M_X(1) == 27.5f && M_X(2) == 45.5f && M_X(3) == 63.5f);
    CHECK(M_X(4) == 9.5f && M_Y(4) == 51.5f);
    CHECK(GfxRecorder_Quad(0)->state.filter == GFX_FILTER_LINEAR);
    M_Teardown();
}

TEST(shadows_use_half_alpha_black_before_the_unshifted_main_glyph)
{
    M_Setup("shadow", true);
    Ascii_SetShadow(true);
    Ascii_SetColor(COLOR_ARGB(0x81, 0xab, 0xcd, 0xef));
    Ascii_AddString((VEC3) { 100, 50, 0 }, "AB");
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 4);
    CHECK(M_X(0) == 101.5f && M_Y(0) == 51.5f);
    CHECK_EQ_INT(M_Color(0), 0x40000000);
    CHECK(M_X(1) == 99.5f && M_Y(1) == 49.5f);
    CHECK_EQ_INT(M_Color(1), 0x81abcdef);
    CHECK(M_X(2) == 110.5f && M_X(3) == 108.5f);
    for (int32_t i = 0; i < 4; i++) {
        CHECK(GfxRecorder_QuadId(i) != 0);
        for (int32_t j = 0; j < i; j++) {
            CHECK(GfxRecorder_QuadId(i) != GfxRecorder_QuadId(j));
        }
    }
    M_Teardown();
}

static CHAIN_STATUS M_AfterOverlay(void *const arg)
{
    m_AfterOverlay = Render_GetWorldView()->view;
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_AfterNormal(void *const arg)
{
    m_AfterNormal = Render_GetWorldView()->view;
    return CHAIN_CONTINUE;
}

TEST(overlay_precedes_normal_and_both_restore_the_actual_screen_camera)
{
    M_Setup("overlay-camera", true);
    RENDER_CAMERA screen = *Render_GetCamera(RENDER_STAGE_SCREEN);
    screen.position = (VEC3) { 111, 222, 333 };
    screen.direction = (VEC3) { 0, 0, -1 };
    Render_SetCamera(RENDER_STAGE_SCREEN, &screen);
    Render_SelectPerspective(RENDER_STAGE_SCREEN);
    const MAT4 expected_screen = Render_GetWorldView()->view;
    Render_Select(RENDER_STAGE_SCREEN);
    CHECK(
        memcmp(&expected_screen, &Render_GetWorldView()->view, sizeof(MAT4))
        != 0);
    Render_SelectPerspective(RENDER_STAGE_PLAY_AREA);
    Ascii_AddString((VEC3) { 100, 50, 0 }, "N");
    Ascii_SetOverlay(true);
    Ascii_SetInPlayArea(true);
    Ascii_AddString((VEC3) { 30, 40, 0 }, "O");
    CHAIN_ELEM after_overlay;
    CHAIN_ELEM after_normal;
    Chain_InitElem(&after_overlay, M_AfterOverlay, nullptr);
    CHECK(Result_Ignore(Chain_AddDraw(&after_overlay, 44)));
    Chain_InitElem(&after_normal, M_AfterNormal, nullptr);
    CHECK(Result_Ignore(Chain_AddDraw(&after_normal, 67)));
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 2);
    CHECK_EQ_INT(M_Sprite(0), 'O' - 32);
    CHECK_EQ_INT(M_Sprite(1), 'N' - 32);
    CHECK(GfxRecorder_Quad(0)->view.scissor_x == 32);
    CHECK(GfxRecorder_Quad(0)->view.scissor_width == 384);
    CHECK(GfxRecorder_Quad(1)->view.scissor_width == 640);
    CHECK(memcmp(&m_AfterOverlay, &expected_screen, sizeof(MAT4)) == 0);
    CHECK(memcmp(&m_AfterNormal, &expected_screen, sizeof(MAT4)) == 0);
    M_Teardown();
}

TEST(frame_rate_uses_source_bias_colors_and_inherits_other_settings)
{
    M_Setup("fps", false);
    Ascii_HideFrameRate(false);
    Ascii_SetScale(2, 3);
    Ascii_SetShadow(true);
    Ascii_SetOverlay(true);
    Ascii_SetInPlayArea(true);
    Ascii_SetLifetime(2);
    Ascii_SetFont(ASCII_FONT_RATE);
    Ascii_SetFrameRate(29.95f);
    M_Draw();
    CHECK_EQ_INT(g_AsciiText->string_count, 1);
    const ASCII_STRING *string = &g_AsciiText->strings[0];
    CHECK_EQ_STR(string->text, "30.0fps");
    CHECK_EQ_INT(string->font, ASCII_FONT_SMALL);
    CHECK_EQ_INT(string->color, 0xff5050ff);
    CHECK(string->pos.x == 588 && string->pos.y == 470);
    CHECK(string->scale_x == 2 && string->scale_y == 3);
    CHECK(string->shadow && string->overlay && string->in_play_area);
    CHECK_EQ_INT(string->remaining_frames, 2);
    CHECK_EQ_INT(g_AsciiText->font, ASCII_FONT_RATE);
    CHECK_EQ_INT(g_AsciiText->color, COLOR_WHITE);
    Ascii_SetFrameRate(30);
    M_Draw();
    CHECK_EQ_INT(g_AsciiText->strings[1].color, 0xffa0a0ff);
    Ascii_SetFrameRate(40);
    M_Draw();
    CHECK_EQ_INT(g_AsciiText->strings[2].color, COLOR_WHITE);
    Ascii_HideFrameRate(true);
    M_Draw();
    CHECK_EQ_INT(g_AsciiText->string_count, 3);
    M_Teardown();
}

TEST(presentation_ids_survive_compaction_and_never_blend_replacement_text)
{
    M_Setup("presentation", true);
    Ascii_AddString((VEC3) { 20, 40, 0 }, "old");
    Ascii_SetLifetime(2);
    Ascii_AddString((VEC3) { 100, 50, 0 }, "AB");
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 5);
    const uint64_t first = GfxRecorder_QuadId(3);
    const uint64_t second = GfxRecorder_QuadId(4);
    CHECK(first != second);
    Chain_RunCalc();
    Ascii_AddString((VEC3) { 300, 50, 0 }, "CD");
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 4);
    CHECK_EQ_INT(GfxRecorder_QuadId(0), first);
    CHECK_EQ_INT(GfxRecorder_QuadId(1), second);
    CHECK(GfxRecorder_QuadId(2) != first);
    CHECK(GfxRecorder_QuadId(3) != second);
    CHECK(GfxRecorder_Blend(0.5f, 0)[0].position.x == 99.5f);
    CHECK(GfxRecorder_Blend(0.5f, 1)[0].position.x == 108.5f);
    CHECK(GfxRecorder_Blend(0.5f, 2)[0].position.x == 299.5f);
    M_Teardown();
}

TEST(game_tick_presents_the_preceding_native_sample_and_ignores_host_fps)
{
    M_OpenFiles("game-rate");
    CHECK(Result_Log(Game_Init(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Ascii_Register(), LOG_LEVEL_ERROR));
    Ascii_Activate();
    FakeHost_Reset();
    g_FakeHost.tick_rate_measured = true;
    g_FakeHost.tick_rate = 12.5f;
    FrameTiming_Update(40);
    Gfx_BeginTick((GFX_COLOR) {});
    CHECK(Game_Tick(&(BUTTONS_SAMPLE) {
        .frame_microseconds = 2000000,
        .origin_microseconds = 1000000,
    }));
    Gfx_EndTick();
    CHECK(g_FakeHost.tick_rate_measured);
    CHECK(g_FrameTiming->fps == 40);
    CHECK(g_AsciiText->frame_rate == 40);
    CHECK_EQ_STR(g_AsciiText->strings[0].text, "0.1fps");
    CHECK_EQ_INT(M_Sprite(0), '0' + 0x42);
    Gfx_BeginTick((GFX_COLOR) {});
    CHECK(Game_Tick(&(BUTTONS_SAMPLE) {
        .frame_microseconds = 2000000,
        .origin_microseconds = 1000000,
    }));
    Gfx_EndTick();
    CHECK_EQ_STR(g_AsciiText->strings[0].text, "40.0fps");
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 7);
    CHECK_EQ_INT(M_Sprite(0), '4' + 0x42);
    CHECK_EQ_INT(M_Sprite(1), '0' + 0x42);
    CHECK_EQ_INT(M_Color(0), COLOR_WHITE);
    CHECK(M_X(0) == 587.5f && M_Y(0) == 469.5f);
    Ascii_HideFrameRate(true);
    Gfx_BeginTick((GFX_COLOR) {});
    CHECK(Game_Tick(&(BUTTONS_SAMPLE) {
        .frame_microseconds = 2000000,
        .origin_microseconds = 1000000,
    }));
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 0);
    CHECK(g_AsciiText->frame_rate == 40);
    Game_Shutdown();
    M_CloseFiles();
}
