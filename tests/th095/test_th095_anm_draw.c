#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th095/th095_anm_builder.h"
#include "tests/th095/th095_data.h"
#include "th095/anm.h"
#include "th095/game_time.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/math/common.h"

#include <string.h>

#define M_SLOT 2

static const TH095_DATA_FILE m_Version = { "th095_0102a.ver", "0102a" };
static char *m_Directory;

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
    Th095Data_WriteArchive(m_Directory, &m_Version, 1);
    AnmBuilder_WriteFile(&builder, m_Directory, "test.anm");
    GfxRecorder_Start();
    CHECK(Result_Log(Th095Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Anm_Init(&g_HeapAllocator);
    CHECK(Result_Log(Anm_Load(M_SLOT, "test.anm"), LOG_LEVEL_ERROR));
    const ANM_CAMERA camera = {
        .view = Anm_GetScreenView((VIEWPORT) { 0, 0, 640, 480, 0.0f, 1.0f }, 1),
    };
    Anm_SetCamera(&camera);
    Anm_ResetColorModulation();
    Anm_ResetDrawState();
    Gfx_BeginTick((GFX_COLOR) {});
}

static void M_Teardown(void)
{
    Anm_Shutdown();
    Th095Data_Unmount();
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
    CHECK(quad->state.alpha_ref == 4);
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
    vm.color2 = COLOR_WHITE;
    vm.use_color2 = true;
    vm.color &= 0x00ffffffu;
    Anm_DrawSprite(&vm, &draw);
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    M_Teardown();
}

TEST(modulation_and_color2_change_the_colors)
{
    M_Setup("state");
    const ANM_DRAW draw = Anm_GetScreenDraw();
    ANM_VM vm = M_Vm(ANM_DRAW_MODE_UNROTATED_NO_ROUND);
    vm.pos = (VEC3) { 100.0f, 100.0f, 0.0f };
    vm.color = COLOR_ARGB(0x80, 0x40, 0x20, 0x10);
    Anm_SetColorModulation(COLOR_ARGB(0x80, 0xff, 0x40, 0x80));
    Anm_DrawSprite(&vm, &draw);
    Anm_ResetColorModulation();
    vm.color2 = COLOR_ARGB(0x11, 0x22, 0x33, 0x44);
    vm.use_color2 = true;
    Anm_DrawSprite(&vm, &draw);
    Gfx_EndTick();
    const GFX_RECORDED_QUAD *const modulated = GfxRecorder_Quad(0);
    CHECK_EQ_INT(modulated->state.filter, GFX_FILTER_LINEAR);
    CHECK_EQ_INT(modulated->vertices[0].color.red, 0x7f);
    CHECK_EQ_INT(modulated->vertices[0].color.green, 0x10);
    CHECK_EQ_INT(GfxRecorder_Quad(1)->vertices[0].color.blue, 0x44);
    M_Teardown();
}

TEST(blend_modes_without_a_blend_keep_the_last_one)
{
    M_Setup("blend");
    const ANM_DRAW draw = Anm_GetScreenDraw();
    ANM_VM vm = M_Vm(ANM_DRAW_MODE_UNROTATED_NO_ROUND);
    vm.pos = (VEC3) { 100.0f, 100.0f, 0.0f };
    vm.blend_mode = ANM_BLEND_ADD;
    Anm_DrawSprite(&vm, &draw);
    vm.blend_mode = ANM_BLEND_ADD_WORLD;
    Anm_DrawSprite(&vm, &draw);
    vm.blend_mode = ANM_BLEND_ALPHA;
    Anm_DrawSprite(&vm, &draw);
    vm.blend_mode = ANM_BLEND_ADD_WORLD;
    Anm_DrawSprite(&vm, &draw);
    vm.blend_mode = ANM_BLEND_ADD;
    Anm_DrawSprite(&vm, &draw);
    Anm_ResetDrawState();
    vm.blend_mode = ANM_BLEND_KEEP;
    Anm_DrawSprite(&vm, &draw);
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 6);
    CHECK(GfxRecorder_Quad(0)->state.blend == GFX_BLEND_ADD);
    CHECK(GfxRecorder_Quad(1)->state.blend == GFX_BLEND_ADD);
    CHECK(GfxRecorder_Quad(2)->state.blend == GFX_BLEND_ALPHA);
    CHECK(GfxRecorder_Quad(3)->state.blend == GFX_BLEND_ALPHA);
    CHECK(GfxRecorder_Quad(4)->state.blend == GFX_BLEND_ADD);
    CHECK(GfxRecorder_Quad(5)->state.blend == GFX_BLEND_ALPHA);
    M_Teardown();
}

TEST(projected_sprites_fade_with_distance)
{
    M_Setup("fade");
    ANM_CAMERA camera = {
        .view = GfxView_GetScreen(),
        .right = { 1.0f, 0.0f, 0.0f },
    };
    Anm_SetFadeEye((VEC3) { 0.0f, 0.0f, -149.5f });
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
    CHECK(quad->vertices[0].position.z == 0.5f);
    const float width =
        quad->vertices[1].position.x - quad->vertices[0].position.x;
    CHECK(width > 48.0f * 160.0f - 0.5f && width < 48.0f * 160.0f + 0.5f);
    M_Teardown();
}

TEST(sprites_tilted_about_x_take_the_sse_sine_and_cosine)
{
    M_Setup("tilt");
    const ANM_DRAW draw = Anm_GetScreenDraw();
    ANM_VM vm = M_Vm(ANM_DRAW_MODE_PROJECTED_3D);
    vm.matrix = Mat4_Identity();
    vm.scale_x = 1.0f;
    vm.scale_y = 1.0f;
    // pi/4, whose cosine D3DX8 rounds an ulp below fsincos's.
    vm.rotation.x = MATH_QUARTER_PI;
    vm.rotation_changed = true;
    Anm_DrawSprite(&vm, &draw);
    Gfx_EndTick();
    uint32_t sine = 0;
    uint32_t cosine = 0;
    memcpy(&sine, &vm.draw_matrix.m[1][2], sizeof(sine));
    memcpy(&cosine, &vm.draw_matrix.m[1][1], sizeof(cosine));
    CHECK_EQ_INT(sine, 0x3f3504f3u);
    CHECK_EQ_INT(cosine, 0x3f3504f2u);
    M_Teardown();
}

TEST(layers_draw_their_vms_but_not_those_being_removed)
{
    M_Setup("layer");
    ANM_ID a = Anm_Spawn(M_SLOT, 0);
    ANM_ID b = Anm_Spawn(M_SLOT, 0);
    Anm_Find(a)->pos = (VEC3) { 100.0f, 100.0f, 0.0f };
    Anm_Find(a)->layer = 3;
    Anm_Find(b)->pos = (VEC3) { 200.0f, 100.0f, 0.0f };
    Anm_Find(b)->layer = 3;
    Anm_Update();
    Anm_Remove(&b);
    const ANM_DRAW draw = Anm_GetScreenDraw();
    Anm_DrawLayer(3, &draw);
    Anm_DrawLayer(4, &draw);
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    CHECK(GfxRecorder_Quad(0)->vertices[0].position.x == 75.5f);
    M_Teardown();
}
