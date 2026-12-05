#include "tests/gfx_recorder.h"
#include "tests/scene_test.h"
#include "tests/test.h"
#include "tests/th06/fakes/fake.h"
#include "th06/anm.h"
#include "th06/ascii.h"
#include "th06/buttons.h"
#include "th06/game_time.h"
#include "th06/playfield.h"
#include "th06/scene.h"
#include "th06/session.h"
#include "th06/settings.h"

#include "core/base/color.h"
#include "core/base/utils.h"
#include "stg/chain.h"

#include <limits.h>
#include <string.h>

static int32_t m_LaterCalls;
static CHAIN_ELEM m_LaterElem;

// Makes every sprite of the fake anm sprite.
static void M_UseSprite(const ANM_SPRITE *const sprite)
{
    for (int32_t i = 0; i < ANM_SPRITE_COUNT; i++) {
        Anm_SetSpriteEntry(i, sprite);
    }
}

static void M_Setup(void)
{
    Chain_Shutdown();
    Ascii_Reset();
    Chain_Init();
    GameTime_Freeze(false);
    Playfield_Reset();
    Session_Reset();
    Playfield_Reset();
    Buttons_Clear();
    Ascii_EnableBackgroundCapture(false);
    fake_Anm = (FAKE_ANM) {};
    M_UseSprite(&(const ANM_SPRITE) { .slot = -1 });
    m_LaterCalls = 0;
}

static RESULT M_BeginScene(const SCENE scene, const SCENE from)
{
    return OK;
}

static void M_EndScene(const SCENE next)
{
}

static const SCENE_EDGE m_GameplayEdges[] = {
    { .on = SCENE_EVENT_PAUSE, .push = SCENE_PAUSE },
};

static const SCENE_EDGE m_PauseEdges[] = {
    { .on = SCENE_EVENT_RESUME_GAME, .pop = true },
};

static const SCENE_EDGES m_Edges[SCENE_COUNT] = {
    [SCENE_GAMEPLAY] = { m_GameplayEdges, ARRAY_SIZE(m_GameplayEdges) },
    [SCENE_PAUSE] = { m_PauseEdges, ARRAY_SIZE(m_PauseEdges) },
};

// Opens and closes the pause over gameplay, with no scene running.
static const SCENE_FLOW m_PauseFlow = {
    .edges = m_Edges,
    .scene_count = SCENE_COUNT,
    .first = SCENE_GAMEPLAY,
    .begin_scene = M_BeginScene,
    .end_scene = M_EndScene,
};

static void M_Register(void)
{
    CHECK(Result_Ignore(Ascii_Register()));
}

static CHAIN_STATUS M_AfterReplayDeath(void *const arg)
{
    CHECK(!g_Session->run.out_of_lives);
    CHECK_EQ_INT(g_Session->score.shown, 12345);
    m_LaterCalls++;
    return CHAIN_CONTINUE;
}

TEST(register_loads_the_fonts_and_capture_in_original_order)
{
    M_Setup();
    M_Register();
    CHECK_EQ_INT(fake_Anm.load_count, 3);
    for (int32_t i = 0; i < 3; i++) {
        CHECK_EQ_INT(fake_Anm.loads[i].slot, i + 1);
    }
    CHECK_EQ_STR(fake_Anm.loads[0].path, "data/ascii.anm");
    CHECK_EQ_STR(fake_Anm.loads[1].path, "data/asciis.anm");
    CHECK_EQ_STR(fake_Anm.loads[2].path, "data/capture.anm");
    CHECK_EQ_INT(fake_Anm.loads[0].first_sprite, 0);
    CHECK_EQ_INT(fake_Anm.loads[1].first_sprite, 0x77);
    CHECK_EQ_INT(fake_Anm.loads[2].first_sprite, 0x718);
    CHECK_EQ_INT(g_Chain->calc.next->priority, 1);
    CHECK_EQ_INT(g_Chain->draw.next->priority, 10);
    CHECK_EQ_INT(g_Chain->draw.next->next->priority, 15);
    CHECK_EQ_INT(g_AsciiText->digit.anchor, 0);
    CHECK_EQ_INT(g_AsciiText->digit.sprite, 0);
    CHECK_EQ_INT(g_AsciiText->glyph.sprite, 0x20);
    CHECK(g_AsciiText->digit.pos.z == 0.1f);
}

TEST(removal_releases_fonts_and_leaves_the_second_draw_callback)
{
    M_Setup();
    M_Register();
    Ascii_Remove();
    CHECK_EQ_INT(fake_Anm.release_count, 3);
    CHECK_EQ_INT(fake_Anm.releases[0], 1);
    CHECK_EQ_INT(fake_Anm.releases[1], 2);
    CHECK_EQ_INT(fake_Anm.releases[2], 3);
    CHECK(g_Chain->calc.next == nullptr);
    CHECK(g_Chain->draw.next != nullptr);
    CHECK_EQ_INT(g_Chain->draw.next->priority, 10);
    CHECK(g_Chain->draw.next->next == nullptr);
    Ascii_Remove();
    CHECK_EQ_INT(fake_Anm.release_count, 3);
}

TEST(failed_font_registration_keeps_cleanup_available)
{
    M_Setup();
    fake_Anm.fail_slot = 2;
    CHECK(!Result_Ignore(Ascii_Register()));
    CHECK_EQ_INT(fake_Anm.load_count, 2);
    CHECK(g_Chain->calc.next != nullptr);
    CHECK(g_Chain->draw.next == nullptr);
    Ascii_Remove();
    CHECK_EQ_INT(fake_Anm.release_count, 3);
}

TEST(strings_copy_utf8_and_capture_the_style_at_enqueue)
{
    M_Setup();
    M_Register();
    char text[] = "東方 text";
    Ascii_SetScale(2.0f, 3.0f);
    Ascii_SetInArena(true);
    Ascii_SetColor(COLOR_ARGB(0x12, 0x34, 0x56, 0x78));
    Ascii_SetHighlight(true);
    Ascii_AddString((VEC3) { 5.0f, 6.0f, 7.0f }, text);
    text[0] = 'x';
    Ascii_SetColor(0);
    Ascii_SetHighlight(false);
    CHECK_EQ_STR(g_AsciiText->strings[0].text, "東方 text");
    CHECK_EQ_INT(
        g_AsciiText->strings[0].color, COLOR_ARGB(0x12, 0x34, 0x56, 0x78));
    CHECK(g_AsciiText->strings[0].scale_x == 2.0f);
    CHECK(g_AsciiText->strings[0].scale_y == 3.0f);
    CHECK(g_AsciiText->strings[0].highlight);
    CHECK(g_AsciiText->strings[0].in_arena);
    CHECK(g_AsciiText->strings[0].pos.z == 7.0f);
}

TEST(string_queue_is_bounded_and_draw_clears_it)
{
    M_Setup();
    M_Register();
    for (int32_t i = 0; i < ASCII_STRING_COUNT + 4; i++) {
        Ascii_AddFormat((VEC3) {}, "line %d", i);
    }
    CHECK_EQ_INT(g_AsciiText->string_count, ASCII_STRING_COUNT);
    CHECK_EQ_STR(g_AsciiText->strings[255].text, "line 255");
    Chain_RunDraw();
    CHECK_EQ_INT(g_AsciiText->string_count, 0);
    CHECK(g_AsciiText->strings[0].text == nullptr);
    Ascii_AddFormat((VEC3) {}, "%080d", 3);
    CHECK_EQ_INT(strlen(g_AsciiText->strings[0].text), 80);
}

TEST(initialize_resets_contents_and_keeps_external_presentation_facts)
{
    M_Setup();
    M_Register();
    Ascii_EnableBackgroundCapture(true);
    Ascii_AddString((VEC3) {}, "queued");
    Ascii_AddPopup((VEC3) {}, 45, 0);
    Ascii_Reset();
    CHECK_EQ_INT(g_AsciiText->string_count, 0);
    CHECK_EQ_INT(g_AsciiText->next_popup, 0);
    CHECK(!g_AsciiText->popups[0].active);
    CHECK(g_AsciiText->capture_background);
    CHECK_EQ_INT(g_AsciiText->color, COLOR_WHITE);
    CHECK(g_AsciiText->scale_x == 1.0f && g_AsciiText->scale_y == 1.0f);
}

TEST(popups_keep_decimal_digits_and_wrap_the_two_pools_independently)
{
    M_Setup();
    Ascii_AddPopup((VEC3) {}, 1203, COLOR_ARGB(0xab, 0xcd, 0xef, 0x01));
    CHECK_EQ_INT(g_AsciiText->popups[0].digit_count, 4);
    CHECK_EQ_INT(g_AsciiText->popups[0].digits[0], 3);
    CHECK_EQ_INT(g_AsciiText->popups[0].digits[1], 0);
    CHECK_EQ_INT(g_AsciiText->popups[0].digits[2], 2);
    CHECK_EQ_INT(g_AsciiText->popups[0].digits[3], 1);
    Ascii_AddPopup((VEC3) {}, INT32_MIN, 0);
    CHECK_EQ_INT(g_AsciiText->popups[1].digit_count, 1);
    CHECK_EQ_INT(g_AsciiText->popups[1].digits[0], 10);
    Ascii_AddPopup((VEC3) {}, 0, 0);
    CHECK_EQ_INT(g_AsciiText->popups[2].digits[0], 0);
    Ascii_AddPopup((VEC3) {}, INT32_MAX, 0);
    CHECK_EQ_INT(g_AsciiText->popups[3].digit_count, 10);
    while (g_AsciiText->next_popup < ASCII_NORMAL_POPUP_COUNT) {
        Ascii_AddPopup((VEC3) {}, 0, 0);
    }
    Ascii_AddPopup((VEC3) {}, 9, 0);
    CHECK_EQ_INT(g_AsciiText->popups[0].digits[0], 9);
    CHECK_EQ_INT(g_AsciiText->next_popup, 1);
    for (int32_t i = 0; i < 4; i++) {
        Ascii_AddPopup2((VEC3) {}, i, 0);
    }
    CHECK_EQ_INT(g_AsciiText->popups[512].digits[0], 3);
    CHECK_EQ_INT(g_AsciiText->next_popup2, 1);
    CHECK_EQ_INT(g_AsciiText->next_popup, 1);
}

TEST(popups_move_for_61_calcs_and_freeze_in_both_menus)
{
    M_Setup();
    M_Register();
    Ascii_AddPopup((VEC3) { 4.0f, 50.0f, 0.0f }, 1, 0);
    for (int32_t i = 0; i < 60; i++) {
        Chain_RunCalc();
    }
    CHECK(g_AsciiText->popups[0].active);
    CHECK(g_AsciiText->popups[0].pos.y == 20.0f);
    Scene_Init(&m_PauseFlow, &g_HeapAllocator);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    Scene_Notify(SCENE_EVENT_PAUSE);
    Chain_RunCalc();
    CHECK_EQ_INT(g_AsciiText->popups[0].timer.current, 60);
    Scene_Notify(SCENE_EVENT_RESUME_GAME);
    Session_SetOutOfLives(true);
    Chain_RunCalc();
    CHECK_EQ_INT(g_AsciiText->popups[0].timer.current, 60);
    Session_SetOutOfLives(false);
    Chain_RunCalc();
    CHECK(!g_AsciiText->popups[0].active);
    CHECK(g_AsciiText->popups[0].pos.y == 19.5f);
}

TEST(draw_keeps_string_layout_and_popup_position_state)
{
    M_Setup();
    M_Register();
    Ascii_AddPopup(
        (VEC3) { 40.0f, 25.0f, 3.0f }, 123, COLOR_ARGB(0x55, 0x55, 0x55, 0x55));
    Ascii_SetScale(2.0f, 2.0f);
    Ascii_AddString((VEC3) { 10.0f, 20.0f, 0.0f }, "A \nB");
    Chain_RunDraw();
    CHECK(g_AsciiText->digit.pos.x == 52.0f);
    CHECK(g_AsciiText->digit.pos.y == 25.0f);
    CHECK(g_AsciiText->glyph.pos.x == 38.0f);
    CHECK(g_AsciiText->glyph.pos.y == 52.0f);
    CHECK_EQ_INT(g_AsciiText->glyph.sprite, 'B' - 0x15);
    CHECK_EQ_INT(g_AsciiText->glyph.anchor, 3);
    CHECK(g_Playfield->viewport.width == 640.0f);
}

TEST(game_over_routes_replay_death_before_later_gameplay_callbacks)
{
    M_Setup();
    M_Register();
    Session_SetReplay(true);
    Session_SetOutOfLives(true);
    SESSION session = *g_Session;
    session.score.value = 12345;
    session.score.shown = 9000;
    Session_Restore(&session);
    CHECK(Result_Ignore(Scene_Register()));
    SceneTest_SwitchTo(&g_SceneFlow, SCENE_GAMEPLAY);
    Chain_RunCalc();
    SceneTest_Push(&g_SceneFlow, SCENE_GAME_OVER);
    Chain_InitElem(&m_LaterElem, M_AfterReplayDeath, nullptr);
    CHECK(Result_Ignore(Chain_AddCalc(&m_LaterElem, 4)));
    Chain_RunCalc();
    CHECK(!g_Session->run.out_of_lives);
    CHECK_EQ_INT(g_Session->score.shown, 12345);
    CHECK_EQ_INT(m_LaterCalls, 1);
    Chain_RunCalc();
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_TITLE);
}

TEST(strings_record_the_atlas_glyphs_at_their_screen_positions)
{
    M_Setup();
    M_Register();
    GfxRecorder_Start();
    const ANM_SPRITE sprite = {
        .slot = 0,
        .width = 8.0f,
        .height = 16.0f,
        .u1 = 1.0f,
        .v1 = 1.0f,
    };
    CHECK(Result_Ignore(Anm_LoadEmptyTexture(0, 8, 16, ANM_TEXTURE_RGBA8)));
    M_UseSprite(&sprite);
    Ascii_AddString((VEC3) { 10.0f, 20.0f, 0.0f }, "AB");
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 2);
    CHECK(GfxRecorder_Quad(0)->vertices[0].position.x == 10.0f);
    CHECK(GfxRecorder_Quad(0)->vertices[0].position.y == 20.0f);
    CHECK(GfxRecorder_Quad(1)->vertices[0].position.x == 24.0f);
    CHECK_EQ_INT(g_AsciiText->string_count, 0);
    Anm_FreeTexture(0);
    Chain_Shutdown();
    GfxRecorder_Stop();
}

TEST(frame_rate_keeps_its_style_across_text_initialization)
{
    M_Setup();
    M_Register();
    GfxRecorder_Start();
    const ANM_SPRITE sprite = {
        .slot = 0,
        .width = 8.0f,
        .height = 16.0f,
        .u1 = 1.0f,
        .v1 = 1.0f,
    };
    CHECK(Result_Ignore(Anm_LoadEmptyTexture(0, 8, 16, ANM_TEXTURE_RGBA8)));
    M_UseSprite(&sprite);
    Ascii_SetFrameRate(59.5f);
    Ascii_Reset();
    Ascii_SetColor(COLOR_ARGB(0xff, 0x10, 0x20, 0x30));
    Ascii_SetScale(2.0f, g_AsciiText->scale_y);
    Ascii_SetHighlight(true);
    Ascii_SetInArena(true);
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 8);
    CHECK(GfxRecorder_Quad(0)->vertices[0].position.x == 512.0f);
    CHECK(GfxRecorder_Quad(0)->vertices[0].position.y == 464.0f);
    CHECK_EQ_INT(g_AsciiText->color, COLOR_ARGB(0xff, 0x10, 0x20, 0x30));
    CHECK(g_AsciiText->scale_x == 2.0f);
    CHECK(g_AsciiText->highlight && g_AsciiText->in_arena);
    SETTINGS settings = *g_Settings;
    settings.show_fps = false;
    Settings_Set(&settings);
    Ascii_AddString((VEC3) { 10.0f, 20.0f, 0.0f }, "A");
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    settings = *g_Settings;
    settings.show_fps = true;
    Settings_Set(&settings);
    Ascii_HideFrameRate(true);
    Ascii_Reset();
    CHECK(g_AsciiText->hide_frame_rate);
    Ascii_AddString((VEC3) { 10.0f, 20.0f, 0.0f }, "A");
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    CHECK(GfxRecorder_Quad(0)->vertices[0].position.x == 10.0f);
    Ascii_HideFrameRate(false);
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 8);
    settings = *g_Settings;
    settings.show_fps = false;
    Settings_Set(&settings);
    Anm_FreeTexture(0);
    Chain_Shutdown();
    GfxRecorder_Stop();
}

TEST(point_popup_digits_keep_their_lifetime_across_shared_vm_updates)
{
    M_Setup();
    M_Register();
    GfxRecorder_Start();
    const ANM_SPRITE sprite = { .slot = 0, .width = 8, .height = 8 };
    CHECK(IS_OK(Anm_LoadEmptyTexture(0, 256, 256, ANM_TEXTURE_RGBA8)));
    M_UseSprite(&sprite);
    Playfield_SetCameraOffset((VEC3) { 0.0f, 0.0f, 1.0f });
    Playfield_Update();
    Ascii_AddPopup((VEC3) { 20, 30, 0 }, 12, COLOR_WHITE);
    Ascii_AddPopup((VEC3) { 40, 30, 0 }, 12, COLOR_WHITE);
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 4);
    const VEC3 first = GfxRecorder_Quad(0)->vertices[0].position;
    const VEC3 second = GfxRecorder_Quad(2)->vertices[0].position;
    for (int32_t i = 0; i < 20; i++) {
        Chain_RunCalc();
    }
    Ascii_AddPopup2((VEC3) {}, 1, 0);
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    CHECK(GfxRecorder_Quad(0)->vertices[0].position.y != first.y);
    CHECK(GfxRecorder_Blend(0.0f, 0)[0].position.y == first.y);
    CHECK(GfxRecorder_Blend(0.0f, 2)[0].position.x == second.x);
    CHECK(GfxRecorder_Blend(0.0f, 2)[0].position.y == second.y);
    while (g_AsciiText->next_popup < ASCII_NORMAL_POPUP_COUNT) {
        Ascii_AddPopup((VEC3) {}, 0, 0);
    }
    Ascii_AddPopup((VEC3) { 20, 0, 0 }, 12, COLOR_WHITE);
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    const float moved = GfxRecorder_Quad(0)->vertices[0].position.y;
    CHECK(GfxRecorder_Blend(0.0f, 0)[0].position.y == moved);
    Anm_FreeTexture(0);
    Chain_Shutdown();
    GfxRecorder_Stop();
}
