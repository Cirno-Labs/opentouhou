#include "tests/chain_probe.h"
#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th10/th10_anm_builder.h"
#include "tests/th10/th10_data.h"
#include "th10/anm.h"
#include "th10/game_time.h"
#include "th10/render.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/gfx.h"
#include "core/math/common.h"
#include "stg/chain.h"

#define M_SLOT 2

static const TH10_DATA_FILE m_Version = { "th10_0100a.ver", "0100a" };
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
    Th10Data_WriteArchive(m_Directory, &m_Version, 1);
    AnmBuilder_WriteFile(&builder, m_Directory, "test.anm");
    GfxRecorder_Start();
    CHECK(Result_Log(Th10Data_Mount(m_Directory), LOG_LEVEL_ERROR));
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
    Th10Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

static void M_RunFrame(void)
{
    Chain_RunCalc();
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
}

// Spawns script 0 at 100, 100 on layer.
static void M_Spawn(const int32_t spawn, const int32_t layer)
{
    const ANM_ID id = Anm_Spawn(spawn, M_SLOT, 0, layer);
    Anm_Find(id)->pos = (VEC3) { 100.0f, 100.0f, 0.0f };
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
    CHECK(play_area->viewport.x == 32.0f && play_area->viewport.y == 16.0f);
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

TEST(register_adds_the_elements_at_the_original_priorities)
{
    M_Setup("priorities");
    // clang-format off
    const int16_t draws[] = {
        1, 9, 11, 13, 15, 16, 17, 18, 19, 21,
        23, 24, 26, 28, 33, 36, 41, 42, 45, 0x32,
    };
    // clang-format on
    const CHAIN_ELEM *elem = ChainProbe_GetDraw()->next;
    for (size_t i = 0; i < sizeof(draws) / sizeof(draws[0]); i++) {
        CHECK(elem != nullptr);
        CHECK_EQ_INT(elem->priority, draws[i]);
        elem = elem->next;
    }
    CHECK(elem == nullptr);
    const CHAIN_ELEM *const calc = ChainProbe_GetCalc()->next;
    CHECK_EQ_INT(calc->priority, 8);
    CHECK_EQ_INT(calc->next->priority, 26);
    CHECK(calc->next->next == nullptr);
    M_Teardown();
}

TEST(a_frame_clears_first_and_drops_the_shake_at_its_end)
{
    M_Setup("frame");
    Render_SetShake((VEC2) { 3.0f, -2.0f });
    CHECK(Render_GetShake().x == 3.0f && Render_GetShake().y == -2.0f);
    Render_Select(RENDER_STAGE_PLAY_AREA);
    M_RunFrame();
    CHECK_EQ_INT(GfxRecorder_ClearCount(), 1);
    CHECK(GfxRecorder_LastClear()->flags == GFX_CLEAR_COLOR);
    CHECK(Render_GetShake().x == 0.0f && Render_GetShake().y == 0.0f);
    CHECK_EQ_INT(Render_GetDraw()->view.id, ANM_VIEW_SCREEN);
    M_Teardown();
}

TEST(layers_draw_through_the_stage_their_element_selects)
{
    M_Setup("layers");
    M_Spawn(ANM_SPAWN_PRIMARY_BACK, 2);
    M_Spawn(ANM_SPAWN_PRIMARY_BACK, 3);
    M_Spawn(ANM_SPAWN_PRIMARY_BACK, 14);
    M_Spawn(ANM_SPAWN_PRIMARY_BACK, 15);
    M_Spawn(ANM_SPAWN_SECONDARY_BACK, 0);
    M_RunFrame();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 5);
    // Layer 2 through the screen that the frame selected, 3 and 14 through
    // the play area, 15 and the secondary list through the screen again.
    CHECK(M_ScissorIs(0, 0.0f, 0.0f, 640.0f, 480.0f));
    CHECK(M_ScissorIs(1, 32.0f, 16.0f, 384.0f, 448.0f));
    CHECK(M_ScissorIs(2, 32.0f, 16.0f, 384.0f, 448.0f));
    CHECK(M_ScissorIs(3, 0.0f, 0.0f, 640.0f, 480.0f));
    CHECK(M_ScissorIs(4, 0.0f, 0.0f, 640.0f, 480.0f));
    M_Teardown();
}

// Layer 14 drops the shake that moves the play area's sprites before it
// draws, as the original does (0x00448740).
TEST(layer_14_draws_without_the_shake)
{
    M_Setup("unshaken");
    M_Spawn(ANM_SPAWN_PRIMARY_BACK, 13);
    M_Spawn(ANM_SPAWN_PRIMARY_BACK, 14);
    Render_GetCamera(RENDER_STAGE_PLAY_AREA)->origin = (VEC2) { 0.0f, 9.0f };
    Render_SetShake((VEC2) { 0.0f, 9.0f });
    M_RunFrame();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 2);
    const float shaken = GfxRecorder_Quad(0)->vertices[0].position.y;
    const float still = GfxRecorder_Quad(1)->vertices[0].position.y;
    CHECK(shaken - still == 9.0f);
    CHECK(Render_GetCamera(RENDER_STAGE_PLAY_AREA)->origin.y == 0.0f);
    M_Teardown();
}

TEST(world_quads_take_the_fog_of_their_camera_while_it_is_on)
{
    M_Setup("fog");
    RENDER_CAMERA *const camera = Render_GetCamera(RENDER_STAGE_PLAY_AREA);
    camera->direction = (VEC3) { 0.0f, 0.0f, -1.0f };
    camera->fog_near = 200.0f;
    camera->fog_far = 900.0f;
    camera->fog_color = COLOR_ARGB(0x00, 0x10, 0x20, 0x30);
    const ANM_ID id = Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_SLOT, 0, 3);
    Anm_Find(id)->draw_mode = ANM_DRAW_MODE_WORLD;
    Render_SetFog(true);
    M_RunFrame();
    const GFX_FOG *const fog = &GfxRecorder_Quad(0)->view.fog;
    CHECK(fog->enabled);
    CHECK_EQ_INT(fog->mode, GFX_FOG_PER_VERTEX);
    CHECK(fog->begin == 200.0f && fog->end == 900.0f);
    CHECK_EQ_INT(fog->color.red, 0x10);
    CHECK_EQ_INT(fog->color.blue, 0x30);
    Render_SetFog(false);
    M_RunFrame();
    CHECK(!GfxRecorder_Quad(0)->view.fog.enabled);
    M_Teardown();
}
