#include "tests/chain_probe.h"
#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th095/th095_anm_builder.h"
#include "tests/th095/th095_data.h"
#include "th095/anm.h"
#include "th095/game_time.h"
#include "th095/render.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/gfx.h"
#include "core/math/common.h"
#include "stg/chain.h"

#include <math.h>

#define M_SLOT 2

static const TH095_DATA_FILE m_Version = { "th095_0102a.ver", "0102a" };
static char *m_Directory;

// Loads an ANM file whose script 0 shows a 48 by 64 sprite, and adds the
// elements.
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
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    CHECK(Result_Log(Anm_Load(M_SLOT, "test.anm"), LOG_LEVEL_ERROR));
    Render_Reset();
    CHECK(Result_Log(Render_Register(), LOG_LEVEL_ERROR));
}

static void M_Teardown(void)
{
    Chain_Shutdown();
    Anm_Shutdown();
    Th095Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

static void M_RunFrame(void)
{
    Render_BeginCalc();
    Chain_RunCalc();
    Gfx_BeginTick((GFX_COLOR) {});
    Render_BeginDraw();
    Chain_RunDraw();
    Gfx_EndTick();
}

// Spawns script 0 at 200, 100 on layer.
static void M_Spawn(const int32_t layer)
{
    ANM_VM *const vm = Anm_Find(Anm_Spawn(M_SLOT, 0));
    vm->pos = (VEC3) { 200.0f, 100.0f, 0.0f };
    vm->layer = layer;
}

static bool M_ScissorIs(
    const int32_t quad, const float x, const float y, const float width,
    const float height)
{
    const GFX_PASS_VIEW *const view = &GfxRecorder_Quad(quad)->view;
    return view->scissor_x == x && view->scissor_y == y
        && view->scissor_width == width && view->scissor_height == height;
}

TEST(reset_sets_both_cameras_to_their_start_up_values)
{
    Render_Reset();
    const RENDER_CAMERA *const play_area =
        Render_GetCamera(RENDER_STAGE_PLAY_AREA);
    const RENDER_CAMERA *const screen = Render_GetCamera(RENDER_STAGE_SCREEN);
    CHECK(play_area->position.z == 1000.0f);
    CHECK(play_area->up.y == 1.0f);
    CHECK(play_area->fov == MATH_PI_RATIO(1, 6));
    CHECK(play_area->viewport.x == 128.0f && play_area->viewport.y == 16.0f);
    CHECK(play_area->viewport.width == 384.0f);
    CHECK(play_area->viewport.height == 448.0f);
    CHECK(screen->position.z == 1000.0f);
    CHECK(screen->viewport.x == 0.0f && screen->viewport.width == 640.0f);
    CHECK(screen->viewport.height == 480.0f);
    CHECK_EQ_INT(Render_GetDraw()->view.id, ANM_VIEW_SCREEN);
    Render_Select(RENDER_STAGE_PLAY_AREA);
    CHECK_EQ_INT(Render_GetDraw()->view.id, ANM_VIEW_PLAY_AREA);
    Render_Reset();
    CHECK_EQ_INT(Render_GetDraw()->view.id, ANM_VIEW_SCREEN);
}

TEST(select_flat_looks_at_the_stage_viewport_from_its_lens)
{
    M_Setup("flat");
    Render_SelectFlat(RENDER_STAGE_PLAY_AREA);
    CHECK_EQ_INT(Render_GetDraw()->view.id, ANM_VIEW_PLAY_AREA);
    const GFX_VIEW *const view = Render_GetWorldView();
    CHECK(view->viewport.x == 128.0f && view->viewport.width == 384.0f);
    const float distance = 224.0f / tanf(MATH_PI_RATIO(1, 10) / 2.0f);
    CHECK(fabsf(view->view.m[3][2] - distance) < 0.01f);
    M_Teardown();
}

TEST(register_adds_the_elements_at_the_original_priorities)
{
    M_Setup("priorities");
    const int16_t draws[] = { 0, 5, 7, 8, 9, 12, 15, 17, 24, 25 };
    const CHAIN_ELEM *elem = ChainProbe_GetDraw()->next;
    for (size_t i = 0; i < sizeof(draws) / sizeof(draws[0]); i++) {
        CHECK(elem != nullptr);
        CHECK_EQ_INT(elem->priority, draws[i]);
        elem = elem->next;
    }
    CHECK(elem == nullptr);
    const CHAIN_ELEM *const calc = ChainProbe_GetCalc()->next;
    CHECK_EQ_INT(calc->priority, 9);
    CHECK(calc->next == nullptr);
    M_Teardown();
}

TEST(a_frame_clears_unless_the_clear_color_is_zero)
{
    M_Setup("frame");
    Render_Select(RENDER_STAGE_PLAY_AREA);
    M_RunFrame();
    CHECK_EQ_INT(GfxRecorder_ClearCount(), 1);
    CHECK(GfxRecorder_LastClear()->flags == GFX_CLEAR_COLOR);
    CHECK_EQ_INT(Render_GetDraw()->view.id, ANM_VIEW_SCREEN);
    Render_SetClearColor(0);
    CHECK(Render_GetClearColor() == 0);
    M_RunFrame();
    CHECK_EQ_INT(GfxRecorder_ClearCount(), 0);
    M_Teardown();
}

TEST(layers_draw_through_the_stage_selected_before_them)
{
    M_Setup("layers");
    M_Spawn(2);
    M_Spawn(7);
    M_RunFrame();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 2);
    CHECK(M_ScissorIs(0, 0.0f, 0.0f, 640.0f, 480.0f));
    CHECK(M_ScissorIs(1, 0.0f, 0.0f, 640.0f, 480.0f));
    Render_Select(RENDER_STAGE_PLAY_AREA);
    Gfx_BeginTick((GFX_COLOR) {});
    Anm_DrawLayer(2, Render_GetDraw());
    Gfx_EndTick();
    CHECK(M_ScissorIs(0, 128.0f, 16.0f, 384.0f, 448.0f));
    M_Teardown();
}

// Layer 6 drops the play area's shake and the one ANM draws with, as the
// original does (0x00444A60); the screen keeps its own.
TEST(layer_6_draws_without_the_shake)
{
    M_Setup("unshaken");
    M_Spawn(5);
    M_Spawn(6);
    M_Spawn(7);
    Render_GetCamera(RENDER_STAGE_SCREEN)->origin = (VEC2) { 0.0f, 9.0f };
    Render_GetCamera(RENDER_STAGE_PLAY_AREA)->origin = (VEC2) { 0.0f, 5.0f };
    M_RunFrame();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 3);
    const float shaken = GfxRecorder_Quad(0)->vertices[0].position.y;
    const float still = GfxRecorder_Quad(1)->vertices[0].position.y;
    CHECK(shaken - still == 9.0f);
    CHECK(GfxRecorder_Quad(2)->vertices[0].position.y == shaken);
    CHECK(Render_GetCamera(RENDER_STAGE_PLAY_AREA)->origin.y == 0.0f);
    CHECK(Render_GetCamera(RENDER_STAGE_SCREEN)->origin.y == 9.0f);
    M_Teardown();
}

TEST(world_quads_take_the_fog_of_their_camera_while_it_is_on)
{
    M_Setup("fog");
    RENDER_CAMERA *const camera = Render_GetCamera(RENDER_STAGE_SCREEN);
    camera->direction = (VEC3) { 0.0f, 0.0f, -1.0f };
    camera->fog_near = 200.0f;
    camera->fog_far = 900.0f;
    camera->fog_color = COLOR_ARGB(0x00, 0x10, 0x20, 0x30);
    M_Spawn(3);
    M_RunFrame();
    Anm_GetLayer(3)->draw_mode = ANM_DRAW_MODE_WORLD;
    Gfx_BeginTick((GFX_COLOR) {});
    Render_SetFog(true);
    Render_Select(RENDER_STAGE_SCREEN);
    Anm_DrawLayer(3, Render_GetDraw());
    Gfx_EndTick();
    const GFX_FOG *const fog = &GfxRecorder_Quad(0)->view.fog;
    CHECK(fog->enabled);
    CHECK_EQ_INT(fog->mode, GFX_FOG_PER_VERTEX);
    CHECK(fog->begin == 200.0f && fog->end == 900.0f);
    CHECK_EQ_INT(fog->color.red, 0x10);
    CHECK_EQ_INT(fog->color.blue, 0x30);
    M_RunFrame();
    CHECK(!GfxRecorder_Quad(0)->view.fog.enabled);
    M_Teardown();
}
