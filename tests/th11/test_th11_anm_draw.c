#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th11/th11_anm_builder.h"
#include "tests/th11/th11_data.h"
#include "th11/anm.h"
#include "th11/data.h"
#include "th11/game_time.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/math/common.h"

#define M_SLOT 2

static const TH11_DATA_FILE m_Version = { "th11_0100a.ver", "0100a" };
static char *m_Directory;
static int32_t m_DrawCallbacks;

// Loads an ANM file whose sprite 0 is 48 by 64 pixels of a 256 by 128
// texture, and whose script 0 shows it.
static void M_Setup(const char *const case_name)
{
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 256, 128, "@");
    AnmBuilder_AddSprite(anm, 0, 16.0f, 32.0f, 48.0f, 64.0f);
    const int32_t script = AnmBuilder_BeginScript(anm, 0);
    const uint32_t args[1] = { 0 };
    AnmBuilder_Instr(anm, script, 3, 0, 0, args, 1);
    const uint32_t alpha[1] = { 255 };
    const uint32_t color[3] = { 255, 255, 255 };
    AnmBuilder_Instr(anm, script, 51, 0, 0, alpha, 1);
    AnmBuilder_Instr(anm, script, 52, 0, 0, color, 3);
    AnmBuilder_Instr(anm, script, 63, 0, 0, args, 0);
    AnmBuilder_End(anm, script);
    const int32_t ring_script = AnmBuilder_BeginScript(anm, 1);
    const uint32_t ring_mode = ANM_DRAW_MODE_RING;
    AnmBuilder_Instr(anm, ring_script, 3, 0, 0, args, 1);
    AnmBuilder_Instr(anm, ring_script, 51, 0, 0, alpha, 1);
    AnmBuilder_Instr(anm, ring_script, 52, 0, 0, color, 3);
    AnmBuilder_Instr(anm, ring_script, 67, 0, 0, &ring_mode, 1);
    AnmBuilder_Instr(anm, ring_script, 63, 0, 0, nullptr, 0);
    AnmBuilder_End(anm, ring_script);
    m_Directory = TestDir_Prepare(case_name);
    Th11Data_WriteArchive(m_Directory, &m_Version, 1);
    AnmBuilder_WriteFile(&builder, m_Directory, "test.anm");
    GfxRecorder_Start();
    CHECK(Result_Log(Th11Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Anm_Init(&g_HeapAllocator);
    CHECK(Result_Log(Anm_Load(M_SLOT, "test.anm"), LOG_LEVEL_ERROR));
    const ANM_CAMERA camera = {
        .view = Anm_GetScreenView((VIEWPORT) { 0, 0, 640, 480, 0.0f, 1.0f }, 1),
    };
    Anm_SetCamera(&camera);
    Anm_ResetDrawState();
    Anm_SetDepthWrite(true);
    Gfx_BeginTick((GFX_COLOR) {});
}

static void M_Teardown(void)
{
    Anm_Shutdown();
    Th11Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

static ANM_VM M_Vm(const ANM_DRAW_MODE mode)
{
    ANM_VM vm = {};
    Anm_StartScript(&vm, M_SLOT, 0);
    vm.draw_mode = (uint8_t)mode;
    return vm;
}

TEST(unrotated_sprites_round_after_the_camera_origin)
{
    M_Setup("round");
    const ANM_CAMERA camera = {
        .view = Anm_GetScreenView((VIEWPORT) { 0, 0, 640, 480, 0.0f, 1.0f }, 1),
        .origin = { 32.0f, 16.0f },
    };
    Anm_SetCamera(&camera);
    const ANM_DRAW draw = Anm_GetScreenDraw();
    ANM_VM vm = M_Vm(ANM_DRAW_MODE_UNROTATED);
    vm.pos = (VEC3) { 100.25f, 50.75f, 0.0f };
    Anm_DrawSprite(&vm, &draw);
    vm.draw_mode = ANM_DRAW_MODE_UNROTATED_NO_ROUND;
    Anm_DrawSprite(&vm, &draw);
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 2);
    const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(0);
    CHECK(quad->vertices[0].position.x == 107.5f);
    CHECK(quad->vertices[0].position.y == 33.5f);
    CHECK(quad->vertices[2].position.x == 155.5f);
    CHECK(quad->vertices[2].position.y == 97.5f);
    CHECK(quad->vertices[0].uv.x == 16.0f / 256.0f);
    CHECK(GfxRecorder_Quad(1)->vertices[0].position.x == 108.25f);
    M_Teardown();
}

TEST(rotated_sprites_turn_about_their_anchor)
{
    M_Setup("rotated");
    const ANM_DRAW draw = Anm_GetScreenDraw();
    ANM_VM vm = M_Vm(ANM_DRAW_MODE_ROTATED);
    vm.pos = (VEC3) { 100.0f, 100.0f, 0.0f };
    vm.anchor_x = ANM_ANCHOR_START;
    vm.anchor_y = ANM_ANCHOR_START;
    Anm_DrawSprite(&vm, &draw);
    vm.rotation.z = MATH_PI;
    vm.draw_mode = ANM_DRAW_MODE_ROTATED_ALT;
    Anm_DrawSprite(&vm, &draw);
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 2);
    CHECK(GfxRecorder_Quad(0)->vertices[2].position.x == 147.5f);
    const VEC3 far = GfxRecorder_Quad(1)->vertices[2].position;
    CHECK(far.x > 51.99f && far.x < 52.01f);
    CHECK(far.y > 35.99f && far.y < 36.01f);
    M_Teardown();
}

TEST(sprites_outside_the_viewport_or_transparent_are_skipped)
{
    M_Setup("skipped");
    const ANM_DRAW draw = Anm_GetScreenDraw();
    ANM_VM vm = M_Vm(ANM_DRAW_MODE_UNROTATED_NO_ROUND);
    vm.pos = (VEC3) { -25.0f, 50.0f, 0.0f };
    Anm_DrawSprite(&vm, &draw);
    vm.pos.x = -23.0f;
    Anm_DrawSprite(&vm, &draw);
    vm.color &= 0x00ffffffu;
    Anm_DrawSprite(&vm, &draw);
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    M_Teardown();
}

TEST(point_filter_and_color2_change_the_draw)
{
    M_Setup("state");
    const ANM_DRAW draw = Anm_GetScreenDraw();
    ANM_VM vm = M_Vm(ANM_DRAW_MODE_UNROTATED_NO_ROUND);
    vm.pos = (VEC3) { 100.0f, 100.0f, 0.0f };
    vm.color = COLOR_ARGB(0x80, 0x40, 0x20, 0x10);
    Anm_SetColorModulation(COLOR_ARGB(0x80, 0xff, 0x40, 0x80));
    Anm_DrawSprite(&vm, &draw);
    Anm_ResetColorModulation();
    vm.point_filter = true;
    vm.color2 = COLOR_ARGB(0x11, 0x22, 0x33, 0x44);
    vm.use_color2 = true;
    Anm_DrawSprite(&vm, &draw);
    Gfx_EndTick();
    const GFX_RECORDED_QUAD *const modulated = GfxRecorder_Quad(0);
    CHECK_EQ_INT(modulated->state.filter, GFX_FILTER_LINEAR);
    CHECK_EQ_INT(modulated->vertices[0].color.red, 0x7f);
    CHECK_EQ_INT(modulated->vertices[0].color.green, 0x10);
    const GFX_RECORDED_QUAD *const second = GfxRecorder_Quad(1);
    CHECK_EQ_INT(second->state.filter, GFX_FILTER_NEAREST);
    CHECK_EQ_INT(second->vertices[0].color.blue, 0x44);
    M_Teardown();
}

TEST(projected_sprites_fade_with_distance)
{
    M_Setup("fade");
    ANM_CAMERA camera = {
        .view = GfxView_GetScreen(),
        .right = { 1.0f, 0.0f, 0.0f },
        .position = { 0.0f, 0.0f, -149.5f },
        .fog_start = 100.0f,
    };
    const ANM_STAGE_VIEW stage = { .position = { 0.0f, 0.0f, -149.5f } };
    Anm_SetStageView(&stage);
    camera.view.view = Mat4_Identity();
    camera.view.projection = Mat4_Identity();
    camera.view.viewport = (VIEWPORT) { 0, 0, 640, 480, 0.0f, 1.0f };
    Anm_SetCamera(&camera);
    Anm_SetDistanceFade(100.0f, 200.0f, COLOR_ARGB(0, 0, 0, 0));
    const ANM_DRAW draw = Anm_GetScreenDraw();
    ANM_VM vm = M_Vm(ANM_DRAW_MODE_PROJECTED_FADED);
    vm.pos = (VEC3) { 0.0f, 0.0f, 0.5f };
    Anm_DrawSprite(&vm, &draw);
    vm.pos.z = 1.5f;
    Anm_DrawSprite(&vm, &draw);
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(0);
    CHECK_EQ_INT(quad->vertices[0].color.alpha, 127);
    CHECK_EQ_INT(quad->vertices[0].color.red, 128);
    const float width =
        quad->vertices[1].position.x - quad->vertices[0].position.x;
    CHECK(width > 48.0f * 160.0f - 0.5f && width < 48.0f * 160.0f + 0.5f);
    M_Teardown();
}

static void M_CountDraw([[maybe_unused]] ANM_VM *const vm)
{
    m_DrawCallbacks++;
}

TEST(layers_draw_their_vms_after_the_callback)
{
    M_Setup("layer");
    m_DrawCallbacks = 0;
    ANM_ID a = Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_SLOT, 0, 3);
    ANM_ID b = Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_SLOT, 0, 3);
    Anm_Find(a)->pos = (VEC3) { 100.0f, 100.0f, 0.0f };
    Anm_Find(a)->on_draw = M_CountDraw;
    Anm_Find(b)->pos = (VEC3) { 200.0f, 100.0f, 0.0f };
    Anm_UpdatePrimary();
    Anm_Remove(&b);
    const ANM_DRAW draw = Anm_GetScreenDraw();
    Anm_DrawLayer(3, &draw);
    Anm_DrawLayer(4, &draw);
    Gfx_EndTick();
    CHECK_EQ_INT(m_DrawCallbacks, 1);
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    M_Teardown();
}

TEST(a_rect_fills_the_screen_view_alpha_blended)
{
    M_Setup("rect");
    Anm_DrawRect((GFX_RECT) { 32, 16, 384, 448 }, 0x80123456);
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(0);
    CHECK(quad->vertices[0].position.x == 32.0f);
    CHECK(quad->vertices[0].position.y == 16.0f);
    CHECK(quad->vertices[2].position.x == 416.0f);
    CHECK(quad->vertices[2].position.y == 464.0f);
    CHECK_EQ_INT(quad->vertices[0].color.red, 0x12);
    CHECK_EQ_INT(quad->vertices[0].color.green, 0x34);
    CHECK_EQ_INT(quad->vertices[0].color.blue, 0x56);
    CHECK_EQ_INT(quad->vertices[3].color.alpha, 0x80);
    CHECK(quad->texture == nullptr);
    CHECK(quad->state.blend == GFX_BLEND_ALPHA);
    M_Teardown();
}

TEST(a_box_keeps_its_edges_between_pixels)
{
    M_Setup("box");
    Anm_DrawBox((VEC2) { 41.0f, 23.0f }, (VEC2) { 143.6f, 25.0f }, 0xff000000);
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(0);
    CHECK(quad->vertices[0].position.x == 41.0f);
    CHECK(quad->vertices[0].position.y == 23.0f);
    CHECK(quad->vertices[2].position.x == 143.6f);
    CHECK(quad->vertices[2].position.y == 25.0f);
    CHECK_EQ_INT(quad->vertices[0].color.alpha, 0xff);
    M_Teardown();
}

TEST(screen_geometry_uses_each_uv_corner_and_the_true_z_sum)
{
    M_Setup("uv-and-z");
    const ANM_DRAW draw = Anm_GetScreenDraw();
    ANM_VM vm = M_Vm(ANM_DRAW_MODE_UNROTATED_NO_ROUND);
    vm.pos = (VEC3) { 100, 100, 10 };
    vm.origin = (VEC3) { 0, 100, 4 };
    vm.pos_offset.z = 2;
    vm.uv[0] = (VEC2) { 0.125f, 0.25f };
    vm.uv[1] = (VEC2) { 0.375f, 0.5f };
    vm.uv[2] = (VEC2) { 0.625f, 0.75f };
    vm.uv[3] = (VEC2) { 0.875f, 1.0f };
    vm.uv_scroll_y = 0.125f;
    Anm_DrawSprite(&vm, &draw);
    Gfx_EndTick();
    const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(0);
    CHECK(quad->vertices[0].position.z == 16);
    CHECK(quad->vertices[1].uv.y == 0.625f);
    CHECK(quad->vertices[2].uv.x == 0.875f);
    CHECK(quad->vertices[2].uv.y == 1.125f);
    CHECK(quad->vertices[3].uv.x == 0.625f);
    M_Teardown();
}

TEST(position_adds_offset_then_position_then_parent_origin)
{
    M_Setup("sum-order");
    const ANM_DRAW draw = Anm_GetScreenDraw();
    ANM_VM vm = M_Vm(ANM_DRAW_MODE_UNROTATED_NO_ROUND);
    vm.anchor_x = ANM_ANCHOR_START;
    vm.pos_offset.x = 0x1p24f;
    vm.pos.x = -0x1p24f;
    vm.origin = (VEC3) { 1, 100, 0 };
    Anm_DrawSprite(&vm, &draw);
    Gfx_EndTick();
    CHECK(GfxRecorder_Quad(0)->vertices[0].position.x == 1);
    M_Teardown();
}

TEST(fan_callbacks_do_not_submit_the_ring_twice)
{
    M_Setup("ring-callback");
    Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_SLOT, 1, 4);
    Anm_UpdatePrimary();
    const ANM_DRAW draw = Anm_GetScreenDraw();
    Anm_DrawLayer(4, &draw);
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 16);
    M_Teardown();
}

TEST(fan_depth_and_unknown_blend_inherit_across_frame_cache_resets)
{
    M_Setup("persistent-state");
    const ANM_DRAW draw = Anm_GetScreenDraw();
    ANM_VM fan = M_Vm(ANM_DRAW_MODE_FAN);
    fan.int_vars[0] = 3;
    fan.strip_capacity = 3;
    fan.strip = Mem_AllocZ(6 * sizeof(*fan.strip));
    for (int32_t i = 0; i < 6; i++) {
        fan.strip[i].pos = (VEC3) { 100 + (float)i, 100, 0 };
        fan.strip[i].color = COLOR_WHITE;
    }
    fan.blend_mode = ANM_BLEND_REPLACE;
    Anm_DrawSprite(&fan, &draw);
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 2);
    Anm_InitVm(&fan);
    Anm_ResetDrawState();
    Gfx_BeginTick((GFX_COLOR) {});
    ANM_VM plain = M_Vm(ANM_DRAW_MODE_UNROTATED_NO_ROUND);
    plain.pos = (VEC3) { 100, 100, 0 };
    plain.blend_mode = 7;
    Anm_DrawSprite(&plain, &draw);
    Gfx_EndTick();
    const GFX_RECORDED_QUAD *const inherited = GfxRecorder_Quad(0);
    CHECK(!inherited->state.depth_write);
    CHECK_EQ_INT(inherited->state.source_factor, GFX_BLEND_FACTOR_ONE);
    CHECK_EQ_INT(inherited->state.destination_factor, GFX_BLEND_FACTOR_ZERO);
    Anm_SetDepthWrite(true);
    Gfx_BeginTick((GFX_COLOR) {});
    Anm_DrawSprite(&plain, &draw);
    Gfx_EndTick();
    CHECK(GfxRecorder_Quad(0)->state.depth_write);
    M_Teardown();
}

TEST(
    primary_fractional_fog_channels_differ_between_billboards_and_projected_quads)
{
    M_Setup("fractional-fog");
    ANM_CAMERA camera = {
        .view = {
            .view = Mat4_Identity(),
            .projection = Mat4_Identity(),
            .viewport = { 0, 0, 640, 480, 0, 1 },
        },
        .right = { 1, 0, 0 },
        .position = { 0, 0, -1.25f },
        .fog_position = { 0, 0, -1.25f },
        .fog_start = 0.25f,
        .fog_color = { 10.75f, 20.5f, 30.25f },
    };
    Anm_SetCamera(&camera);
    Anm_SetDistanceFade(0, 2, COLOR_ARGB(255, 9, 8, 7));
    const ANM_DRAW draw = Anm_GetScreenDraw();
    ANM_VM vm = M_Vm(ANM_DRAW_MODE_PROJECTED_FADED);
    vm.pos.z = 0.5f;
    vm.color = COLOR_ARGB(200, 100, 100, 100);
    Anm_DrawSprite(&vm, &draw);
    vm.draw_mode = ANM_DRAW_MODE_PROJECTED_3D_FADED;
    vm.matrix.m[0][0] = 0;
    vm.matrix.m[1][1] = 0;
    Anm_DrawSprite(&vm, &draw);
    vm.pos.z = 10;
    Anm_DrawSprite(&vm, &draw);
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 3);
    const GFX_COLOR billboard = GfxRecorder_Quad(0)->vertices[0].color;
    CHECK_EQ_INT(billboard.red, 33);
    CHECK_EQ_INT(billboard.green, 40);
    CHECK_EQ_INT(billboard.blue, 48);
    CHECK_EQ_INT(billboard.alpha, 50);
    const GFX_COLOR projected = GfxRecorder_Quad(1)->vertices[0].color;
    CHECK_EQ_INT(projected.red, 34);
    CHECK_EQ_INT(projected.green, 41);
    CHECK_EQ_INT(projected.blue, 48);
    CHECK_EQ_INT(projected.alpha, 200);
    const GFX_COLOR clamped = GfxRecorder_Quad(2)->vertices[0].color;
    CHECK_EQ_INT(clamped.red, 9);
    CHECK_EQ_INT(clamped.green, 8);
    CHECK_EQ_INT(clamped.blue, 7);
    CHECK_EQ_INT(clamped.alpha, 200);
    M_Teardown();
}

TEST(world_uv_cache_keeps_a_v_only_scroll_until_u_changes)
{
    M_Setup("world-uv-cache");
    ANM_CAMERA camera = {
        .view = Anm_GetScreenView(
            (VIEWPORT) { 0, 0, 640, 480, 0, 1 }, ANM_VIEW_WORLD),
    };
    Anm_SetCamera(&camera);
    const ANM_DRAW draw = Anm_GetScreenDraw();
    ANM_VM vm = M_Vm(ANM_DRAW_MODE_WORLD);
    vm.pos = (VEC3) { 100, 100, 0 };
    Anm_DrawSprite(&vm, &draw);
    vm.uv_scroll_y = 0.25f;
    Anm_DrawSprite(&vm, &draw);
    vm.uv_scroll_x = 0.125f;
    Anm_DrawSprite(&vm, &draw);
    Gfx_EndTick();
    CHECK(GfxRecorder_Quad(0)->vertices[0].uv.y == 0.25f);
    CHECK(GfxRecorder_Quad(1)->vertices[0].uv.y == 0.25f);
    CHECK(GfxRecorder_Quad(2)->vertices[0].uv.y == 0.5f);
    M_Teardown();
}

TEST(solid_boxes_keep_source_blend_depth_and_invalidate_world_uv_cache)
{
    M_Setup("solid-box");
    ANM_VM vm = M_Vm(ANM_DRAW_MODE_WORLD);
    vm.pos = (VEC3) { 100, 100, 0 };
    vm.blend_mode = ANM_BLEND_REPLACE;
    ANM_DRAW draw = Anm_GetScreenDraw();
    draw.depth_test = GFX_DEPTH_LESS_EQUAL;
    Anm_DrawSprite(&vm, &draw);
    vm.uv_scroll_y = 0.25f;
    Anm_DrawSprite(&vm, &draw);
    Anm_SetColorModulation(COLOR_ARGB(64, 0, 0, 0));
    Anm_SetDepthWrite(false);
    draw.view = Anm_GetScreenView((VIEWPORT) { 32, 16, 384, 448, 0, 1 }, 7);
    Anm_DrawSolidBox((VEC2) { 5, 6 }, (VEC2) { 25, 36 }, COLOR_WHITE, &draw);
    Anm_ResetColorModulation();
    Anm_DrawSprite(&vm, &draw);
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 4);
    const GFX_RECORDED_QUAD *const solid = GfxRecorder_Quad(2);
    CHECK(solid->texture == nullptr);
    CHECK_EQ_INT(solid->state.source_factor, GFX_BLEND_FACTOR_ONE);
    CHECK_EQ_INT(
        solid->state.destination_factor, GFX_BLEND_FACTOR_INVERSE_SOURCE_ALPHA);
    CHECK_EQ_INT(solid->state.depth_test, GFX_DEPTH_LESS_EQUAL);
    CHECK(!solid->state.depth_write);
    CHECK_EQ_INT(solid->vertices[0].color.red, 255);
    CHECK_EQ_INT(solid->vertices[0].color.alpha, 255);
    CHECK(solid->vertices[0].position.x == 5);
    CHECK(solid->vertices[0].position.y == 6);
    CHECK(solid->view.scissor_x == 32);
    CHECK(solid->view.scissor_width == 384);
    CHECK(GfxRecorder_Quad(1)->vertices[0].uv.y == 0.25f);
    CHECK(GfxRecorder_Quad(3)->vertices[0].uv.y == 0.5f);
    Anm_SetDepthWrite(true);
    M_Teardown();
}

TEST(physical_viewport_changes_do_not_change_cpu_projection)
{
    M_Setup("physical-viewport");
    const VIEWPORT viewport = { 32, 16, 384, 448, 0, 1 };
    const ANM_CAMERA camera = {
        .view = Anm_GetScreenView(viewport, ANM_VIEW_WORLD),
        .right = { 1, 0, 0 },
    };
    Anm_SetCamera(&camera);
    ANM_DRAW draw = Anm_GetScreenDraw();
    draw.view = Anm_GetScreenView(viewport, ANM_VIEW_PLAY_AREA);
    ANM_VM vm = M_Vm(ANM_DRAW_MODE_PROJECTED);
    vm.pos = (VEC3) { 224, 240, 0.5f };
    Anm_DrawSprite(&vm, &draw);
    Anm_SetViewport((VIEWPORT) { 0, 0, 640, 480, 0, 1 });
    Anm_DrawSprite(&vm, &draw);
    vm.draw_mode = ANM_DRAW_MODE_WORLD;
    Anm_DrawSprite(&vm, &draw);
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 3);
    CHECK(
        GfxRecorder_Quad(0)->vertices[0].position.x
        == GfxRecorder_Quad(1)->vertices[0].position.x);
    CHECK(
        GfxRecorder_Quad(0)->vertices[0].position.y
        == GfxRecorder_Quad(1)->vertices[0].position.y);
    CHECK(GfxRecorder_Quad(0)->view.scissor_width == 384);
    CHECK(GfxRecorder_Quad(1)->view.scissor_width == 640);
    CHECK(GfxRecorder_Quad(2)->view.scissor_width == 640);
    CHECK(GfxRecorder_Quad(2)->has_world);
    Anm_SetCamera(&camera);
    vm.draw_mode = ANM_DRAW_MODE_PROJECTED;
    Gfx_BeginTick((GFX_COLOR) {});
    Anm_DrawSprite(&vm, &draw);
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    CHECK(GfxRecorder_Quad(0)->view.scissor_width == 384);
    M_Teardown();
}

TEST(strip_variants_submit_the_same_live_vertex_geometry)
{
    M_Setup("strip-variants");
    const ANM_DRAW draw = Anm_GetScreenDraw();
    ANM_VM vm = M_Vm(ANM_DRAW_MODE_STRIP);
    vm.int_vars[0] = 2;
    vm.strip_capacity = 2;
    vm.strip = Mem_AllocZ(4 * sizeof(*vm.strip));
    for (int32_t i = 0; i < 4; i++) {
        vm.strip[i].pos = (VEC3) { (float)i * 10, (float)i * 5, 0.125f };
        vm.strip[i].u = (float)i * 0.25f;
        vm.strip[i].color = COLOR_ARGB(255, i, 0, 0);
    }
    Anm_DrawSprite(&vm, &draw);
    vm.draw_mode = ANM_DRAW_MODE_STRIP_ALT;
    Anm_DrawSprite(&vm, &draw);
    vm.draw_mode = ANM_DRAW_MODE_ARC;
    Anm_DrawSprite(&vm, &draw);
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 3);
    for (int32_t i = 0; i < 3; i++) {
        const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(i);
        CHECK(quad->vertices[2].position.x == 30);
        CHECK(quad->vertices[2].uv.x == 0.75f);
        CHECK_EQ_INT(quad->vertices[3].color.red, 2);
    }
    Anm_InitVm(&vm);
    M_Teardown();
}

TEST(projected_world_and_faded_dispatches_submit_their_geometry)
{
    M_Setup("projected-dispatches");
    const ANM_CAMERA camera = {
        .view = {
            .view = Mat4_Identity(),
            .projection = Mat4_Identity(),
            .viewport = { 0, 0, 640, 480, 0, 1 },
            .id = ANM_VIEW_WORLD,
        },
        .right = { 1, 0, 0 },
        .position = { 0, 0, -149.5f },
        .fog_position = { 0, 0, -149.5f },
        .fog_start = 100,
    };
    Anm_SetCamera(&camera);
    Anm_SetDistanceFade(100, 200, COLOR_ARGB(255, 0, 0, 0));
    const ANM_DRAW draw = Anm_GetScreenDraw();
    for (int32_t mode = ANM_DRAW_MODE_PROJECTED; mode <= ANM_DRAW_MODE_WORLD;
         mode++) {
        ANM_VM vm = M_Vm((ANM_DRAW_MODE)mode);
        vm.pos.z = 0.5f;
        Anm_DrawSprite(&vm, &draw);
    }
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 5);
    CHECK_EQ_INT(GfxRecorder_Quad(2)->vertices[0].color.alpha, 127);
    CHECK_EQ_INT(GfxRecorder_Quad(3)->vertices[0].color.alpha, 255);
    CHECK(GfxRecorder_Quad(4)->has_world);
    M_Teardown();
}
