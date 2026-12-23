#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th10/th10_anm_builder.h"
#include "tests/th10/th10_data.h"
#include "th10/anm.h"
#include "th10/data.h"
#include "th10/game_time.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/math/common.h"

#define M_SLOT 2

static const TH10_DATA_FILE m_Version = { "th10_0100a.ver", "0100a" };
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
    AnmBuilder_Instr(anm, script, 63, 0, 0, args, 0);
    AnmBuilder_End(anm, script);
    m_Directory = TestDir_Prepare(case_name);
    Th10Data_WriteArchive(m_Directory, &m_Version, 1);
    AnmBuilder_WriteFile(&builder, m_Directory, "test.anm");
    GfxRecorder_Start();
    CHECK(Result_Log(Th10Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Anm_Init(&g_HeapAllocator);
    CHECK(Result_Log(Anm_Load(M_SLOT, "test.anm"), LOG_LEVEL_ERROR));
    const ANM_CAMERA camera = {
        .view = Anm_GetScreenView((VIEWPORT) { 0, 0, 640, 480, 0.0f, 1.0f }, 1),
    };
    Anm_SetCamera(&camera);
    Anm_ResetColorModulation();
    Gfx_BeginTick((GFX_COLOR) {});
}

static void M_Teardown(void)
{
    Anm_Shutdown();
    Th10Data_Unmount();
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
    CHECK(GfxRecorder_Quad(0)->vertices[2].position.x == 148.0f);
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
