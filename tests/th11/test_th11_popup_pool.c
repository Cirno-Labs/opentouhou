#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th11/th11_anm_builder.h"
#include "tests/th11/th11_data.h"
#include "th11/anm.h"
#include "th11/ascii.h"
#include "th11/chain.h"
#include "th11/game_time.h"
#include "th11/popup_pool.h"
#include "th11/render.h"

#include "core/base/memory.h"

#include <limits.h>
#include <string.h>

#define M_TEXTURE_WIDTH 1024
#define M_SPRITE_COUNT 227

static const TH11_DATA_FILE m_Version = { "th11_0100a.ver", "0100a" };
static const uint8_t m_DecimalDigits[] = { 0, 9, 8, 7, 6, 5, 4, 3, 2, 1 };
static const uint8_t m_MaximumDigits[] = { 7, 4, 6, 3, 8, 4, 7, 4, 1, 2 };
static ANM_BUILDER m_Builder;
static char *m_Directory;
static VEC3 m_PlayerPos;
static int32_t m_ScheduleCount;
static int32_t m_DrawCounts[2];

static void M_BeginFiles(const int32_t sprite_count)
{
    m_Directory = TestDir_Prepare("popups");
    Th11Data_WriteArchive(m_Directory, &m_Version, 1);
    AnmBuilder_Init(&m_Builder);
    ANM_BUILDER_ANM *const anm =
        AnmBuilder_Add(&m_Builder, M_TEXTURE_WIDTH, 32, "@");
    for (int32_t i = 0; i < sprite_count; i++) {
        AnmBuilder_AddSprite(
            anm, i, (float)(i * 3), 0, (float)(8 + i % 3 * 2),
            i == 0xc4 ? 8.0f : (float)(12 + i % 3));
    }
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "ascii.anm");
    GfxRecorder_Start();
    CHECK(Result_Log(Th11Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    Render_Reset();
    Render_Select(RENDER_STAGE_PLAY_AREA);
    GameTime_Resume();
    memset(&m_PlayerPos, 0, sizeof(m_PlayerPos));
}

static void M_Begin(void)
{
    M_BeginFiles(M_SPRITE_COUNT);
    CHECK(Result_Log(Anm_Load(ASCII_SLOT, "ascii.anm"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(PopupPool_Register(&m_PlayerPos), LOG_LEVEL_ERROR));
}

static void M_End(void)
{
    PopupPool_Remove();
    Chain_Shutdown();
    Render_Shutdown();
    Anm_Shutdown();
    Th11Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

static void M_Tick(const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        CHECK_EQ_INT(Chain_RunCalc(), CHAIN_RUN_CONTINUE);
    }
}

static void M_Draw(void)
{
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
}

static int32_t M_Sprite(const int32_t index)
{
    return (int32_t)(GfxRecorder_Quad(index)->vertices[0].uv.x * M_TEXTURE_WIDTH
                         / 3.0f
                     + 0.5f);
}

static uint32_t M_Color(const int32_t index)
{
    const GFX_COLOR color = GfxRecorder_Quad(index)->vertices[0].color;
    return (uint32_t)color.alpha << 24 | (uint32_t)color.red << 16
        | (uint32_t)color.green << 8 | color.blue;
}

static float M_X(const int32_t index)
{
    return GfxRecorder_Quad(index)->vertices[0].position.x;
}

static float M_Y(const int32_t index)
{
    return GfxRecorder_Quad(index)->vertices[0].position.y;
}

TEST(registration_requires_position_and_a_complete_borrowed_glyph_file)
{
    M_BeginFiles(M_SPRITE_COUNT - 1);
    CHECK(!Result_Ignore(PopupPool_Register(&m_PlayerPos)));
    CHECK_EQ_INT(Chain_RunCalc(), CHAIN_RUN_QUIT);
    CHECK(Result_Log(Anm_Load(ASCII_SLOT, "ascii.anm"), LOG_LEVEL_ERROR));
    CHECK(!Result_Ignore(PopupPool_Register(&m_PlayerPos)));
    CHECK(!Result_Ignore(PopupPool_Register(nullptr)));
    CHECK_EQ_INT(Chain_RunCalc(), CHAIN_RUN_QUIT);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 0);
    CHECK(Anm_GetFile(ASCII_SLOT) != nullptr);
    M_End();
}

TEST(the_minimal_complete_file_registers_without_running_a_script)
{
    M_Begin();
    CHECK_EQ_INT(Anm_GetFile(ASCII_SLOT)->sprite_count, M_SPRITE_COUNT);
    CHECK_EQ_INT(g_PopupPool->next, 0);
    for (int32_t i = 0; i < POPUP_COUNT; i++) {
        CHECK(!g_PopupPool->popups[i].active);
    }
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 0);
    PopupPool_Remove();
    CHECK_EQ_INT(Chain_RunCalc(), CHAIN_RUN_QUIT);
    CHECK(Anm_GetFile(ASCII_SLOT) != nullptr);
    PopupPool_Remove();
    M_End();
}

TEST(values_store_decimal_digits_or_one_dash_and_start_at_zero)
{
    M_Begin();
    PopupPool_Show(1234567890, (VEC3) { 1, 200, 3 }, 0x12345678);
    const POPUP *const popup = &g_PopupPool->popups[0];
    CHECK(popup->active);
    CHECK_EQ_INT(popup->length, 10);
    CHECK(memcmp(popup->glyphs, m_DecimalDigits, sizeof(m_DecimalDigits)) == 0);
    CHECK_EQ_INT(popup->color, 0x12345678);
    CHECK(popup->pos.x == 1 && popup->pos.y == 200 && popup->pos.z == 3);
    CHECK_EQ_INT(popup->timer.previous, -1);
    CHECK_EQ_INT(popup->timer.current, 0);
    CHECK(popup->timer.elapsed == 0.0f);
    PopupPool_Show(0, (VEC3) {}, 0);
    CHECK_EQ_INT(g_PopupPool->popups[1].length, 1);
    CHECK_EQ_INT(g_PopupPool->popups[1].glyphs[0], 0);
    PopupPool_Show(INT_MIN, (VEC3) {}, 0);
    CHECK_EQ_INT(g_PopupPool->popups[2].length, 1);
    CHECK_EQ_INT(g_PopupPool->popups[2].glyphs[0], 10);
    PopupPool_Show(-1, (VEC3) {}, 0);
    CHECK_EQ_INT(g_PopupPool->popups[3].glyphs[0], 10);
    PopupPool_Show(INT_MAX, (VEC3) {}, 0);
    CHECK_EQ_INT(g_PopupPool->popups[4].length, 10);
    CHECK(
        memcmp(
            g_PopupPool->popups[4].glyphs, m_MaximumDigits,
            sizeof(m_MaximumDigits))
        == 0);
    M_End();
}

TEST(insertion_wraps_before_the_last_three_slots_and_keeps_stale_digits)
{
    M_Begin();
    PopupPool_Show(123, (VEC3) { 0, 200, 0 }, 1);
    for (int32_t i = 1; i < 10; i++) {
        PopupPool_Show(i, (VEC3) { (float)i, 200, 0 }, (uint32_t)i);
    }
    M_Tick(3);
    CHECK_EQ_INT(g_PopupPool->next, 10);
    PopupPool_Show(4, (VEC3) { 100, 300, 5 }, 0x12345678);
    CHECK_EQ_INT(g_PopupPool->next, 1);
    const POPUP *const popup = &g_PopupPool->popups[0];
    CHECK_EQ_INT(popup->length, 1);
    CHECK_EQ_INT(popup->glyphs[0], 4);
    CHECK_EQ_INT(popup->glyphs[1], 2);
    CHECK_EQ_INT(popup->glyphs[2], 1);
    CHECK_EQ_INT(popup->timer.current, 0);
    CHECK(popup->pos.x == 100 && popup->pos.y == 300 && popup->pos.z == 5);
    CHECK_EQ_INT(popup->color, 0x12345678);
    CHECK_EQ_INT(g_PopupPool->popups[1].timer.current, 3);
    for (int32_t i = 10; i < POPUP_COUNT; i++) {
        CHECK(!g_PopupPool->popups[i].active);
        CHECK_EQ_INT(g_PopupPool->popups[i].timer.current, 0);
    }
    M_End();
}

TEST(active_slots_rise_at_actual_speed_and_expire_only_above_sixty)
{
    M_Begin();
    PopupPool_Show(1, (VEC3) { 3, 100, 9 }, 0);
    M_Tick(60);
    const POPUP *const popup = &g_PopupPool->popups[0];
    CHECK(popup->active);
    CHECK_EQ_INT(popup->timer.current, 60);
    CHECK_EQ_INT(popup->timer.previous, 59);
    CHECK(popup->pos.x == 3 && popup->pos.y == 70.0f && popup->pos.z == 9);
    M_Tick(1);
    CHECK(!popup->active);
    CHECK_EQ_INT(popup->timer.current, 61);
    CHECK(popup->pos.y == 69.5f);
    M_Tick(1);
    CHECK_EQ_INT(popup->timer.current, 61);
    CHECK(popup->pos.y == 69.5f);
    CHECK_EQ_INT(g_PopupPool->popups[1].timer.current, 0);
    M_End();
}

TEST(fractional_speed_changes_motion_and_preserves_timer_fraction)
{
    M_Begin();
    PopupPool_Show(1, (VEC3) { 0, 100, 0 }, 0);
    GameTime_SlowDown(0.5f);
    M_Tick(1);
    const POPUP *const popup = &g_PopupPool->popups[0];
    CHECK_EQ_INT(popup->timer.current, 0);
    CHECK(popup->timer.elapsed == 0.5f);
    CHECK(popup->pos.y == 99.75f);
    M_Tick(1);
    CHECK(popup->timer.elapsed == 1.0f);
    CHECK(popup->pos.y == 99.5f);
    GameTime_SlowDown(1.005f);
    M_Tick(1);
    CHECK(popup->timer.elapsed == 2.0f);
    CHECK(popup->pos.y == (float)(99.5 - (double)1.005f * 0.5));
    GameTime_SlowDown(0.25f);
    M_Tick(1);
    CHECK(popup->timer.elapsed == 2.25f);
    CHECK_EQ_INT(popup->timer.current, 2);
    Chain_SetPaused(true);
    const float y = popup->pos.y;
    M_Tick(1);
    CHECK(popup->timer.elapsed == 2.25f && popup->pos.y == y);
    Chain_SetPaused(false);
    GameTime_SlowDown(0);
    M_Tick(1);
    CHECK(popup->timer.elapsed == 2.25f && popup->pos.y == y);
    M_End();
}

TEST(draw_uses_decimal_order_sprite_width_and_the_initial_glyph_height)
{
    M_Begin();
    PopupPool_Show(12, (VEC3) { 0, 100, 0 }, 0x01345678);
    M_Tick(1);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 2);
    CHECK_EQ_INT(M_Sprite(0), 0xc5);
    CHECK_EQ_INT(M_Sprite(1), 0xc6);
    CHECK(M_X(0) == 209.5f);
    CHECK(M_X(1) == 219.5f);
    CHECK(M_Y(0) == 110.5f && M_Y(1) == 110.5f);
    CHECK(GfxRecorder_Quad(0)->vertices[1].position.x - M_X(0) == 12.0f);
    CHECK(GfxRecorder_Quad(1)->vertices[1].position.x - M_X(1) == 8.0f);
    CHECK(GfxRecorder_Quad(0)->vertices[2].position.y - M_Y(0) == 8.0f);
    CHECK(GfxRecorder_Quad(1)->vertices[2].position.y - M_Y(1) == 8.0f);
    CHECK_EQ_INT(M_Color(0), 0x7b345678);
    CHECK_EQ_INT(M_Color(1), 0x7b345678);
    M_End();
}

TEST(initial_zero_elapsed_is_not_clamped_and_negative_speed_keeps_its_spacing)
{
    M_Begin();
    PopupPool_Show(1, (VEC3) { 0, 100, 0 }, 0);
    CHECK(g_PopupPool->popups[0].timer.elapsed == 0.0f);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 0);
    M_Tick(1);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    CHECK(M_X(0) == 213.5f);
    CHECK(Result_Log(PopupPool_Register(&m_PlayerPos), LOG_LEVEL_ERROR));
    PopupPool_Show(12, (VEC3) { 0, 100, 0 }, 0);
    GameTime_SlowDown(-1.0f);
    M_Tick(1);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 2);
    CHECK(M_X(0) == 225.5f);
    CHECK(M_X(1) == 219.5f);
    CHECK(M_X(0) > M_X(1));
    M_End();
}

TEST(spacing_uses_the_fractional_total_then_stops_spreading_at_eight)
{
    M_Begin();
    PopupPool_Show(11, (VEC3) { 0, 100, 0 }, 0);
    GameTime_SlowDown(0.25f);
    M_Tick(5);
    CHECK(g_PopupPool->popups[0].timer.elapsed == 1.25f);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 2);
    CHECK(M_X(0) == 210.5f);
    CHECK(M_X(1) == 217.5f);
    GameTime_Resume();
    M_Tick(7);
    CHECK_EQ_INT(g_PopupPool->popups[0].timer.current, 8);
    M_Draw();
    CHECK(M_X(0) == 209.5f);
    CHECK(M_X(1) == 217.5f);
    M_End();
}

TEST(distance_alpha_uses_exact_thresholds_and_the_live_player_position)
{
    M_Begin();
    PopupPool_Show(1, (VEC3) { 0, 100, 0 }, 0x01345678);
    M_Tick(2);
    m_PlayerPos.y = 99;
    m_PlayerPos.x = 64;
    M_Draw();
    CHECK_EQ_INT(M_Color(0), 0x30345678);
    m_PlayerPos.x = 64.01f;
    M_Draw();
    CHECK_EQ_INT(M_Color(0), 0x30345678);
    m_PlayerPos.x = 64.6f;
    M_Draw();
    CHECK_EQ_INT(M_Color(0), 0x31345678);
    m_PlayerPos.x = 96;
    M_Draw();
    CHECK_EQ_INT(M_Color(0), 0x72345678);
    m_PlayerPos.x = 128;
    M_Draw();
    CHECK_EQ_INT(M_Color(0), 0xd0345678);
    m_PlayerPos.x = 129;
    M_Draw();
    CHECK_EQ_INT(M_Color(0), 0xd0345678);
    m_PlayerPos.x = 0;
    m_PlayerPos.z = 100000;
    M_Draw();
    CHECK_EQ_INT(M_Color(0), 0x30345678);
    M_End();
}

TEST(glyphs_change_at_fifty_two_and_fifty_six_but_dash_never_changes)
{
    M_Begin();
    PopupPool_Show(9, (VEC3) { 0, 100, 0 }, 0);
    PopupPool_Show(-1, (VEC3) { 30, 100, 0 }, 0);
    M_Tick(51);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 2);
    CHECK_EQ_INT(M_Sprite(0), 0xcd);
    CHECK_EQ_INT(M_Sprite(1), 0xce);
    M_Tick(1);
    M_Draw();
    CHECK_EQ_INT(M_Sprite(0), 0xd8);
    CHECK_EQ_INT(M_Sprite(1), 0xce);
    M_Tick(3);
    M_Draw();
    CHECK_EQ_INT(M_Sprite(0), 0xd8);
    M_Tick(1);
    M_Draw();
    CHECK_EQ_INT(M_Sprite(0), 0xe2);
    CHECK_EQ_INT(M_Sprite(1), 0xce);
    M_Tick(4);
    M_Draw();
    CHECK_EQ_INT(g_PopupPool->popups[0].timer.current, 60);
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 2);
    M_Tick(1);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 0);
    M_End();
}

TEST(glyph_identities_are_distinct_stable_and_renewed_on_slot_replacement)
{
    M_Begin();
    PopupPool_Show(11, (VEC3) { 0, 100, 0 }, 0);
    PopupPool_Show(11, (VEC3) { 30, 100, 0 }, 0);
    M_Tick(2);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 4);
    uint64_t ids[4];
    for (int32_t i = 0; i < 4; i++) {
        ids[i] = GfxRecorder_QuadId(i);
        CHECK(ids[i] != 0);
        for (int32_t j = 0; j < i; j++) {
            CHECK(ids[i] != ids[j]);
        }
    }
    M_Tick(1);
    M_Draw();
    for (int32_t i = 0; i < 4; i++) {
        CHECK_EQ_INT(GfxRecorder_QuadId(i), ids[i]);
    }
    for (int32_t i = 2; i < 10; i++) {
        PopupPool_Show(1, (VEC3) { (float)(i * 20 - 100), 200, 0 }, 0);
    }
    PopupPool_Show(11, (VEC3) { 0, 100, 0 }, 0);
    M_Tick(2);
    M_Draw();
    CHECK(GfxRecorder_QuadId(0) != ids[0]);
    CHECK(GfxRecorder_QuadId(1) != ids[1]);
    CHECK_EQ_INT(GfxRecorder_QuadId(2), ids[2]);
    CHECK_EQ_INT(GfxRecorder_QuadId(3), ids[3]);
    M_End();
}

TEST(removal_and_reregistration_drop_callbacks_and_keep_the_borrowed_file)
{
    M_Begin();
    const ANM_FILE *const file = Anm_GetFile(ASCII_SLOT);
    PopupPool_Show(1, (VEC3) { 0, 100, 0 }, 0);
    M_Tick(2);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    PopupPool_Remove();
    CHECK_EQ_INT(Chain_RunCalc(), CHAIN_RUN_QUIT);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 0);
    CHECK(Anm_GetFile(ASCII_SLOT) == file);
    CHECK_EQ_INT(g_PopupPool->next, 0);
    PopupPool_Remove();
    CHECK(Result_Log(PopupPool_Register(&m_PlayerPos), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(g_PopupPool->next, 0);
    for (int32_t i = 0; i < POPUP_COUNT; i++) {
        CHECK(!g_PopupPool->popups[i].active);
    }
    PopupPool_Show(3, (VEC3) { 0, 100, 0 }, 0);
    M_Tick(2);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    CHECK(!Result_Ignore(PopupPool_Register(nullptr)));
    CHECK_EQ_INT(Chain_RunCalc(), CHAIN_RUN_QUIT);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 0);
    CHECK(Anm_GetFile(ASCII_SLOT) == file);
    M_End();
}

TEST(chain_shutdown_releases_the_owner_and_drawing_disables_fog)
{
    M_Begin();
    PopupPool_Show(1, (VEC3) { 0, 100, 0 }, 0);
    M_Tick(2);
    Render_SetFog(true);
    CHECK(Render_GetWorldView()->fog.enabled);
    M_Draw();
    CHECK(!Render_GetWorldView()->fog.enabled);
    Chain_Shutdown();
    CHECK_EQ_INT(Chain_RunCalc(), CHAIN_RUN_QUIT);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 0);
    CHECK_EQ_INT(g_PopupPool->next, 0);
    CHECK(Anm_GetFile(ASCII_SLOT) != nullptr);
    Chain_SetPaused(false);
    CHECK(Result_Log(PopupPool_Register(&m_PlayerPos), LOG_LEVEL_ERROR));
    PopupPool_Show(2, (VEC3) { 0, 100, 0 }, 0);
    M_Tick(2);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    M_End();
}

static CHAIN_STATUS M_BeforeCalc(void *const arg)
{
    CHECK_EQ_INT(g_PopupPool->popups[0].timer.current, 0);
    m_ScheduleCount++;
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_AfterCalc(void *const arg)
{
    CHECK_EQ_INT(g_PopupPool->popups[0].timer.current, 1);
    m_ScheduleCount++;
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_ObserveDraw(void *const arg)
{
    const int32_t index = *(const int32_t *)arg;
    Gfx_Flush();
    m_DrawCounts[index] = GfxRecorder_QuadCount();
    return CHAIN_CONTINUE;
}

TEST(callbacks_run_at_calculation_fifteen_and_drawing_forty_one)
{
    M_Begin();
    CHAIN_ELEM before_calc;
    CHAIN_ELEM after_calc;
    CHAIN_ELEM before_draw;
    CHAIN_ELEM after_draw;
    int32_t before = 0;
    int32_t after = 1;
    Chain_InitElem(&before_calc, M_BeforeCalc, nullptr);
    Chain_InitElem(&after_calc, M_AfterCalc, nullptr);
    Chain_InitElem(&before_draw, M_ObserveDraw, &before);
    Chain_InitElem(&after_draw, M_ObserveDraw, &after);
    CHECK(Result_Ignore(Chain_AddCalc(&before_calc, 14)));
    CHECK(Result_Ignore(Chain_AddCalc(&after_calc, 16)));
    CHECK(Result_Ignore(Chain_AddDraw(&before_draw, 40)));
    CHECK(Result_Ignore(Chain_AddDraw(&after_draw, 42)));
    PopupPool_Show(1, (VEC3) { 0, 100, 0 }, 0);
    m_ScheduleCount = 0;
    M_Tick(1);
    CHECK_EQ_INT(m_ScheduleCount, 2);
    M_Draw();
    CHECK_EQ_INT(m_DrawCounts[0], 0);
    CHECK_EQ_INT(m_DrawCounts[1], 1);
    Chain_Remove(&before_calc);
    Chain_Remove(&after_calc);
    M_Tick(1);
    M_Draw();
    CHECK_EQ_INT(m_DrawCounts[0], 0);
    CHECK_EQ_INT(m_DrawCounts[1], 1);
    Chain_Remove(&before_draw);
    Chain_Remove(&after_draw);
    M_End();
}

TEST(retail_ascii_draws_the_complete_numeric_popup_lifetime)
{
    READER probe;
    CHECK(Result_Log(Th11Data_OpenRetailArchive(&probe), LOG_LEVEL_ERROR));
    Reader_Close(&probe);
    GfxRecorder_Start();
    CHECK(Result_Log(Th11Data_MountRetail(), LOG_LEVEL_ERROR));
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    Render_Reset();
    Render_Select(RENDER_STAGE_PLAY_AREA);
    GameTime_Resume();
    memset(&m_PlayerPos, 0, sizeof(m_PlayerPos));
    m_PlayerPos.y = 400;
    CHECK(Result_Log(Anm_Load(ASCII_SLOT, "ascii.anm"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(PopupPool_Register(&m_PlayerPos), LOG_LEVEL_ERROR));
    PopupPool_Show(1234567890, (VEC3) { 0, 200, 0 }, 0xffffffff);
    PopupPool_Show(-1, (VEC3) { 0, 240, 0 }, 0xff80a0c0);
    int32_t samples = 0;
    for (int32_t frame = 0; frame < 61; frame++) {
        M_Tick(1);
        if (frame == 0 || frame == 7 || frame == 51 || frame == 55
            || frame == 59) {
            M_Draw();
            CHECK_EQ_INT(GfxRecorder_QuadCount(), 11);
            for (int32_t i = 0; i < GfxRecorder_QuadCount(); i++) {
                const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(i);
                CHECK(quad->texture != nullptr);
                CHECK(
                    quad->vertices[1].position.x
                    > quad->vertices[0].position.x);
                CHECK(
                    quad->vertices[2].position.y
                    > quad->vertices[0].position.y);
            }
            samples++;
        }
    }
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 0);
    CHECK_EQ_INT(samples, 5);
    PopupPool_Remove();
    Chain_Shutdown();
    Render_Shutdown();
    Anm_Shutdown();
    Th11Data_Unmount();
    GfxRecorder_Stop();
}
