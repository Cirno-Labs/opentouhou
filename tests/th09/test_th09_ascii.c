#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th09/th09_anm_builder.h"
#include "tests/th09/th09_data.h"
#include "th09/anm.h"
#include "th09/ascii.h"
#include "th09/game_time.h"
#include "th09/playfield.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "stg/chain.h"

#define M_SPRITE_COUNT 0x200

static char *m_Directory;

static void M_WriteAnm(const char *const name)
{
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 256, 256, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 8.0f, 8.0f);
    AnmBuilder_WriteFile(&builder, m_Directory, name);
}

// Gives sprite i u0 = i / 1024.
static void M_SetEntries(void)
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
}

static RESULT M_Start(const char *const case_name, const bool capture)
{
    Playfield_Reset();
    GfxRecorder_Start();
    GameTime_Resume();
    m_Directory = TestDir_Prepare(case_name);
    M_WriteAnm("ascii.anm");
    if (capture) {
        M_WriteAnm("capture.anm");
    }
    Th09Data_OpenFiles(m_Directory);
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    return Ascii_Register();
}

static void M_Setup(const char *const case_name)
{
    CHECK(Result_Log(M_Start(case_name, true), LOG_LEVEL_ERROR));
    M_SetEntries();
    Ascii_Reset();
    Gfx_BeginTick((GFX_COLOR) {});
}

static void M_Teardown(void)
{
    Chain_Shutdown();
    Anm_Shutdown();
    Th09Data_Unmount();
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
    CHECK(!Result_Log(M_Start("register_fails", false), LOG_LEVEL_INFO));
    M_Teardown();
}

TEST(reset_clears_the_strings_and_only_the_popups_of_p1)
{
    M_Setup("reset");
    Ascii_SetGlyphWidth(11);
    Ascii_AddString((VEC3) {}, "A");
    Ascii_AddPopup(SIDE_P1, (VEC3) {}, 1, COLOR_WHITE);
    Ascii_AddPopup(SIDE_P2, (VEC3) {}, 1, COLOR_WHITE);
    Ascii_Reset();
    CHECK_EQ_INT(g_AsciiText->glyph_width, 9);
    CHECK_EQ_INT(g_AsciiText->string_count, 0);
    CHECK_EQ_INT(g_AsciiText->next_popup, 0);
    CHECK(!g_AsciiText->popups[SIDE_P1][0].active);
    CHECK(g_AsciiText->popups[SIDE_P2][1].active);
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
    Ascii_AddFormat((VEC3) { 10.0f, 20.0f, 0.0f }, "%c", 'A');
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 5);
    CHECK_EQ_INT(M_Sprite(0), 'A' - 0x20);
    CHECK(M_X(0) == 100.0f && M_Y(0) == 50.0f);
    CHECK(M_X(1) == 122.0f);
    CHECK(M_X(2) == 166.0f);
    CHECK(M_X(3) == 100.0f && M_Y(3) == 57.0f);
    CHECK(M_Width(0) == 16.0f);
    CHECK_EQ_INT(M_Color(0), COLOR_ARGB(0x80, 0x10, 0x20, 0x30));
    CHECK(M_X(4) == 10.0f && M_Y(4) == 20.0f);
    CHECK_EQ_INT(g_AsciiText->string_count, 0);
    M_Teardown();
}

TEST(strings_stop_at_the_queue_size)
{
    M_Setup("string_count");
    for (int32_t i = 0; i < ASCII_STRING_COUNT + 4; i++) {
        Ascii_AddString((VEC3) {}, "A");
    }
    CHECK_EQ_INT(g_AsciiText->string_count, ASCII_STRING_COUNT);
    M_Teardown();
}

TEST(popups_rise_and_end_after_sixty_frames)
{
    M_Setup("popup_lifetime");
    Ascii_AddPopup(SIDE_P2, (VEC3) { 10.0f, 20.0f, 0.0f }, 105, COLOR_WHITE);
    const ASCII_POPUP *const popup = &g_AsciiText->popups[SIDE_P2][0];
    CHECK(popup->pos.x == 10.0f && popup->pos.y == 20.0f);
    CHECK_EQ_INT(popup->digit_count, 3);
    CHECK_EQ_INT(popup->digits[0], 5);
    CHECK_EQ_INT(popup->digits[2], 1);
    M_Run(60);
    CHECK(popup->active);
    CHECK(popup->pos.y > 7.99f && popup->pos.y < 8.01f);
    Chain_RunCalc();
    CHECK(!popup->active);
    M_Teardown();
}

TEST(popups_move_and_count_at_the_game_speed)
{
    M_Setup("popup_speed");
    Ascii_AddPopup(SIDE_P1, (VEC3) {}, -3, COLOR_WHITE);
    const ASCII_POPUP *const popup = &g_AsciiText->popups[SIDE_P1][0];
    CHECK_EQ_INT(popup->digits[0], 10);
    CHECK_EQ_INT(popup->digit_count, 1);
    GameTime_SlowDown(0.5f);
    M_Run(3);
    CHECK_EQ_INT(popup->timer.current, 1);
    CHECK(popup->pos.y > -0.31f && popup->pos.y < -0.29f);
    M_Teardown();
}

TEST(both_sides_share_the_popup_slot)
{
    M_Setup("popup_slots");
    Ascii_AddPopup(SIDE_P1, (VEC3) {}, 0, 0);
    Ascii_AddPopup(SIDE_P2, (VEC3) {}, 0, 0);
    CHECK(g_AsciiText->popups[SIDE_P1][0].active);
    CHECK(!g_AsciiText->popups[SIDE_P2][0].active);
    CHECK(g_AsciiText->popups[SIDE_P2][1].active);
    CHECK_EQ_INT(g_AsciiText->popups[SIDE_P2][1].digits[0], 0);
    while (g_AsciiText->next_popup < ASCII_POPUP_COUNT) {
        Ascii_AddPopup(SIDE_P1, (VEC3) {}, 1, 0);
    }
    Ascii_AddPopup(SIDE_P2, (VEC3) {}, 1, 0);
    CHECK_EQ_INT(g_AsciiText->next_popup, 1);
    CHECK(g_AsciiText->popups[SIDE_P2][0].active);
    M_Teardown();
}

TEST(popups_draw_in_the_play_area_of_their_side)
{
    M_Setup("popup_draw");
    Ascii_AddPopup(SIDE_P1, (VEC3) { 0.0f, 100.0f, 0.0f }, 42, COLOR_WHITE);
    Ascii_AddPopup(SIDE_P2, (VEC3) { 0.0f, 100.0f, 0.0f }, 7, COLOR_WHITE);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 3);
    CHECK_EQ_INT(M_Sprite(0), 0x61 + 4);
    CHECK_EQ_INT(M_Sprite(1), 0x61 + 2);
    CHECK(M_X(1) - M_X(0) == 8.0f);
    CHECK_EQ_INT(GfxRecorder_Quad(0)->state.depth_test, GFX_DEPTH_ALWAYS);
    CHECK_EQ_INT(M_Sprite(2), 0x61 + 7);
    // P2's play area lies 320 pixels right; one digit fewer starts 4 later.
    CHECK(M_X(2) - M_X(0) == 324.0f);
    CHECK(M_Y(2) == M_Y(0));
    CHECK_EQ_INT(M_Color(2), COLOR_ARGB(0xd0, 0xff, 0xff, 0xff));
    M_Teardown();
}
