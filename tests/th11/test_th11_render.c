#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th11/th11_anm_builder.h"
#include "tests/th11/th11_data.h"
#include "th11/anm.h"
#include "th11/chain.h"
#include "th11/game_time.h"
#include "th11/playfield.h"
#include "th11/render.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/math/common.h"

#include <string.h>

#define M_SLOT 2

typedef enum {
    M_BACKBUFFER,
    M_PRIMARY,
    M_SECONDARY,
} M_TARGET;

typedef struct {
    GFX_RECORDED_EVENT_KIND kind;
    M_TARGET target;
    int32_t count;
} M_PIPELINE_EVENT;

static const TH11_DATA_FILE m_Version = { "th11_0100a.ver", "0100a" };

static const M_PIPELINE_EVENT m_Pipeline[] = {
    { GFX_RECORDED_EVENT_CLEAR, M_BACKBUFFER, 0 },
    { GFX_RECORDED_EVENT_BIND, M_PRIMARY, 0 },
    { GFX_RECORDED_EVENT_CLEAR, M_PRIMARY, 0 },
    { GFX_RECORDED_EVENT_DRAW, M_PRIMARY, 1 },
    { GFX_RECORDED_EVENT_BIND, M_SECONDARY, 0 },
    { GFX_RECORDED_EVENT_CLEAR, M_SECONDARY, 0 },
    { GFX_RECORDED_EVENT_DRAW, M_SECONDARY, 2 },
    { GFX_RECORDED_EVENT_DRAW, M_SECONDARY, 1 },
    { GFX_RECORDED_EVENT_BIND, M_PRIMARY, 0 },
    { GFX_RECORDED_EVENT_CLEAR, M_PRIMARY, 0 },
    { GFX_RECORDED_EVENT_DRAW, M_PRIMARY, 2 },
    { GFX_RECORDED_EVENT_DRAW, M_PRIMARY, 1 },
    { GFX_RECORDED_EVENT_BIND, M_BACKBUFFER, 0 },
    { GFX_RECORDED_EVENT_CLEAR, M_BACKBUFFER, 0 },
    { GFX_RECORDED_EVENT_DRAW, M_BACKBUFFER, 1 },
    { GFX_RECORDED_EVENT_DRAW, M_BACKBUFFER, 1 },
};

static ANM_BUILDER m_Builder;
static char *m_Directory;
static MAT4 m_SelectedView;

static void M_AddScript(
    ANM_BUILDER_ANM *const anm, const int32_t id, const uint32_t sprite)
{
    const int32_t script = AnmBuilder_BeginScript(anm, id);
    const uint32_t alpha = 255;
    const uint32_t color[3] = { 255, 255, 255 };
    const uint32_t mode = ANM_DRAW_MODE_UNROTATED_NO_ROUND;
    const uint32_t anchor = 1;
    AnmBuilder_Instr(anm, script, 3, 0, 0, &sprite, 1);
    AnmBuilder_Instr(anm, script, 51, 0, 0, &alpha, 1);
    AnmBuilder_Instr(anm, script, 52, 0, 0, color, 3);
    AnmBuilder_Instr(anm, script, 67, 0, 0, &mode, 1);
    AnmBuilder_Instr(anm, script, 65, 0, 0, &anchor, 1);
    AnmBuilder_Instr(anm, script, 63, 0, 0, nullptr, 0);
    AnmBuilder_End(anm, script);
}

static void M_Setup(const char *const name)
{
    AnmBuilder_Init(&m_Builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&m_Builder, 256, 128, "@");
    AnmBuilder_AddSprite(anm, 0, 16, 32, 48, 64);
    M_AddScript(anm, 0, 0);
    m_Directory = TestDir_Prepare(name);
    Th11Data_WriteArchive(m_Directory, &m_Version, 1);
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "test.anm");
    GfxRecorder_Start();
    CHECK(Result_Ignore(Th11Data_Mount(m_Directory)));
    GameTime_Resume();
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    CHECK(Result_Ignore(Anm_Load(M_SLOT, "test.anm")));
    Render_Reset();
    CHECK(Result_Ignore(Render_Register()));
}

static void M_Teardown(void)
{
    Chain_Shutdown();
    Render_Shutdown();
    Anm_Shutdown();
    Th11Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

static ANM_VM *M_Spawn(const ANM_SPAWN list, const int32_t layer)
{
    const ANM_ID id = Anm_Spawn(list, M_SLOT, 0, layer);
    ANM_VM *const vm = Anm_Find(id);
    vm->pos = (VEC3) { 100, 100, 0 };
    vm->color = COLOR_ARGB(255, layer, 0, 0);
    return vm;
}

static void M_RunFrame(void)
{
    CHECK_EQ_INT(Chain_RunCalc(), CHAIN_RUN_CONTINUE);
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
}

TEST(startup_and_runtime_camera_defaults_keep_distinct_viewports)
{
    M_Setup("camera-defaults");
    const VIEWPORT *const play =
        &Render_GetCamera(RENDER_STAGE_PLAY_AREA)->viewport;
    CHECK(memcmp(play, &g_Playfield->viewport, sizeof(*play)) == 0);
    CHECK(
        play->x == 32 && play->y == 16 && play->width == 384
        && play->height == 448);
    CHECK(Render_GetCamera(RENDER_STAGE_BACKGROUND)->viewport.x == 13);
    CHECK(Render_GetCamera(RENDER_STAGE_BACKGROUND)->viewport.y == 0);
    CHECK(Render_GetCamera(RENDER_STAGE_BACKGROUND)->viewport.height == 480);
    CHECK(Render_GetCamera(RENDER_STAGE_BACKGROUND)->viewport.width == 422);
    CHECK(Render_GetCamera(RENDER_STAGE_SCREEN)->position.z == 0);
    RENDER_CAMERA camera = *Render_GetCamera(RENDER_STAGE_BACKGROUND);
    camera.origin = (VEC2) { 17, 19 };
    camera.fog_near = 12.5f;
    camera.fog_channels[0] = 33.25f;
    Render_SetCamera(RENDER_STAGE_BACKGROUND, &camera);
    Render_ResetCameras();
    const RENDER_CAMERA *const reset =
        Render_GetCamera(RENDER_STAGE_BACKGROUND);
    CHECK(reset->viewport.width == 640 && reset->viewport.height == 480);
    CHECK(reset->origin.x == 17 && reset->origin.y == 19);
    CHECK(reset->fog_near == 12.5f && reset->fog_channels[0] == 33.25f);
    M_Teardown();
}

TEST(all_dense_layers_draw_in_source_order_through_three_cameras)
{
    M_Setup("dense-layers");
    for (int32_t layer = 0; layer < 25; layer++) {
        M_Spawn(ANM_SPAWN_PRIMARY_BACK, layer);
    }
    M_Spawn(ANM_SPAWN_SECONDARY_BACK, ANM_LAYER_SECONDARY);
    M_Spawn(ANM_SPAWN_SECONDARY_BACK, ANM_LAYER_SECONDARY_FRONT);
    M_RunFrame();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 27);
    for (int32_t layer = 0; layer < 25; layer++) {
        CHECK_EQ_INT(GfxRecorder_Quad(layer)->vertices[0].color.red, layer);
    }
    CHECK_EQ_INT(
        GfxRecorder_Quad(25)->vertices[0].color.red, ANM_LAYER_SECONDARY_FRONT);
    CHECK_EQ_INT(
        GfxRecorder_Quad(26)->vertices[0].color.red, ANM_LAYER_SECONDARY);
    CHECK(GfxRecorder_Quad(2)->view.scissor_width == 640);
    CHECK(GfxRecorder_Quad(3)->view.scissor_x == 13);
    CHECK(GfxRecorder_Quad(3)->view.scissor_width == 422);
    CHECK(GfxRecorder_Quad(20)->view.scissor_width == 640);
    CHECK(GfxRecorder_Quad(25)->view.scissor_x == 32);
    CHECK(GfxRecorder_Quad(25)->view.scissor_width == 384);
    CHECK(GfxRecorder_Quad(26)->view.scissor_width == 640);
    M_Teardown();
}

static CHAIN_STATUS M_SelectBefore40(void *const arg)
{
    RENDER_CAMERA camera = *Render_GetCamera(RENDER_STAGE_PLAY_AREA);
    camera.origin = (VEC2) { 17, 19 };
    camera.direction = (VEC3) { 0, 0, -1 };
    Render_SetCamera(RENDER_STAGE_PLAY_AREA, &camera);
    Render_SelectPerspective(RENDER_STAGE_PLAY_AREA);
    m_SelectedView = Render_GetWorldView()->view;
    camera.position.x = 9999;
    Render_SetCamera(RENDER_STAGE_PLAY_AREA, &camera);
    return CHAIN_CONTINUE;
}

TEST(priority40_clears_only_batch_offsets_without_reselecting_the_camera)
{
    M_Setup("offset-only");
    CHAIN_ELEM before;
    Chain_InitElem(&before, M_SelectBefore40, nullptr);
    CHECK(Result_Ignore(Chain_AddDraw(&before, 38)));
    M_Spawn(ANM_SPAWN_PRIMARY_BACK, 19);
    ANM_VM *const world = M_Spawn(ANM_SPAWN_PRIMARY_BACK, 19);
    world->draw_mode = ANM_DRAW_MODE_WORLD;
    M_RunFrame();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 2);
    CHECK(GfxRecorder_Quad(0)->vertices[0].position.x == 100);
    CHECK(GfxRecorder_Quad(0)->vertices[0].position.y == 68);
    CHECK(
        memcmp(&GfxRecorder_Quad(1)->view.view, &m_SelectedView, sizeof(MAT4))
        == 0);
    CHECK(Render_GetCamera(RENDER_STAGE_PLAY_AREA)->position.x == 9999);
    M_Teardown();
}

TEST(physical_fog_survives_a_false_cached_flag_and_camera_changes)
{
    M_Setup("fog-state");
    CHECK(Render_GetWorldView()->fog.enabled);
    CHECK(Render_GetWorldView()->fog.begin == 1000);
    Render_SetFog(false);
    CHECK(Render_GetWorldView()->fog.enabled);
    RENDER_CAMERA camera = *Render_GetCamera(RENDER_STAGE_BACKGROUND);
    camera.fog_near = 3;
    camera.fog_far = 7;
    Render_SetCamera(RENDER_STAGE_BACKGROUND, &camera);
    Render_Select(RENDER_STAGE_BACKGROUND);
    CHECK(Render_GetWorldView()->fog.begin == 1000);
    Render_SetFog(true);
    Render_SetFog(false);
    CHECK(!Render_GetWorldView()->fog.enabled);
    const MAT4 before = Render_GetWorldView()->view;
    camera.position.x = 900;
    Render_SetCamera(RENDER_STAGE_BACKGROUND, &camera);
    Render_SetFogParameters(100, 500, COLOR_ARGB(255, 11, 22, 33));
    CHECK(memcmp(&before, &Render_GetWorldView()->view, sizeof(MAT4)) == 0);
    CHECK(Render_GetWorldView()->fog.begin == 100);
    CHECK_EQ_INT(Render_GetWorldView()->fog.color.blue, 33);
    M_Teardown();
}

TEST(active_viewport_survives_fog_and_origin_refresh_until_camera_selection)
{
    M_Setup("viewport-refresh");
    RENDER_CAMERA camera = *Render_GetCamera(RENDER_STAGE_PLAY_AREA);
    camera.direction = (VEC3) { 0, 0, -1 };
    Render_SetCamera(RENDER_STAGE_PLAY_AREA, &camera);
    Render_SelectPerspective(RENDER_STAGE_PLAY_AREA);
    const MAT4 view = Render_GetWorldView()->view;
    const MAT4 projection = Render_GetWorldView()->projection;
    Render_SetViewport((VIEWPORT) { 0, 0, 640, 480, 0, 1 });
    Render_SetFog(true);
    Render_SetFogParameters(1, 5, COLOR_WHITE);
    Render_SetShake((VEC2) { 2, 3 });
    const ANM_ID id = Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_SLOT, 0, 0);
    ANM_VM *const vm = Anm_Find(id);
    vm->draw_mode = ANM_DRAW_MODE_WORLD;
    vm->pos = (VEC3) { 100, 100, 0 };
    Gfx_BeginTick((GFX_COLOR) {});
    Anm_DrawSprite(vm, Render_GetDraw());
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    CHECK(GfxRecorder_Quad(0)->view.scissor_width == 640);
    CHECK(Render_GetWorldView()->viewport.width == 640);
    CHECK(Render_GetCamera(RENDER_STAGE_PLAY_AREA)->viewport.width == 384);
    CHECK(memcmp(&Render_GetWorldView()->view, &view, sizeof(view)) == 0);
    CHECK(
        memcmp(
            &Render_GetWorldView()->projection, &projection, sizeof(projection))
        == 0);
    Render_SelectPerspective(RENDER_STAGE_PLAY_AREA);
    Gfx_BeginTick((GFX_COLOR) {});
    Anm_DrawSprite(vm, Render_GetDraw());
    Gfx_EndTick();
    CHECK(GfxRecorder_Quad(0)->view.scissor_width == 384);
    M_Teardown();
}

// Loads a text file whose pages 2 and 3 are render targets, so a frame
// draws through the primary and secondary targets.
static void M_LoadTextTargets(void)
{
    AnmBuilder_Init(&m_Builder);
    ANM_BUILDER_ANM *const base = AnmBuilder_Add(&m_Builder, 640, 480, "@");
    for (int32_t i = 0; i < 81; i++) {
        const int32_t script = AnmBuilder_BeginScript(base, i);
        AnmBuilder_End(base, script);
    }
    AnmBuilder_Add(&m_Builder, 640, 480, "@");
    ANM_BUILDER_ANM *const primary = AnmBuilder_Add(&m_Builder, 640, 480, "@R");
    AnmBuilder_AddSprite(primary, 0, 0, 0, 640, 480);
    M_AddScript(primary, 81, 0);
    ANM_BUILDER_ANM *const secondary =
        AnmBuilder_Add(&m_Builder, 640, 480, "@R");
    AnmBuilder_AddSprite(secondary, 1, 0, 0, 640, 480);
    M_AddScript(secondary, 82, 1);
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "text-test.anm");
    Th11Data_Unmount();
    CHECK(Result_Log(Th11Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Anm_Load(0, "text-test.anm"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Anm_Load(5, "test.anm"), LOG_LEVEL_ERROR));
}

TEST(composites_use_text_targets_and_survive_unrelated_front_release)
{
    M_Setup("text-lifetime");
    M_LoadTextTargets();
    M_Spawn(ANM_SPAWN_PRIMARY_BACK, 0);
    M_Spawn(ANM_SPAWN_PRIMARY_BACK, 5);
    M_Spawn(ANM_SPAWN_PRIMARY_BACK, 19);
    M_Spawn(ANM_SPAWN_PRIMARY_BACK, 20);
    M_Spawn(ANM_SPAWN_PRIMARY_BACK, 27);
    M_Spawn(ANM_SPAWN_PRIMARY_BACK, 28);
    M_RunFrame();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 9);
    CHECK_EQ_INT(GfxRecorder_EventCount(), 16);
    CHECK_EQ_INT(GfxRecorder_ClearCount(), 5);
    if (GfxRecorder_QuadCount() != 9 || GfxRecorder_EventCount() != 16) {
        M_Teardown();
        return;
    }
    void *const targets[] = {
        nullptr,
        GfxTexture_GetHandle(Anm_GetTexture(ANM_SLOT_TEXTURE(0, 2))),
        GfxTexture_GetHandle(Anm_GetTexture(ANM_SLOT_TEXTURE(0, 3))),
    };
    int32_t submitted = 0;
    for (int32_t i = 0; i < 16; i++) {
        const GFX_RECORDED_EVENT *const event = GfxRecorder_Event(i);
        CHECK_EQ_INT(event->kind, m_Pipeline[i].kind);
        CHECK(event->target == targets[m_Pipeline[i].target]);
        CHECK_EQ_INT(event->first_quad, submitted);
        if (event->kind == GFX_RECORDED_EVENT_DRAW) {
            CHECK_EQ_INT(event->quad_count, m_Pipeline[i].count);
            for (int32_t n = 0; n < event->quad_count; n++) {
                CHECK(GfxRecorder_Quad(submitted + n)->target == event->target);
            }
            submitted += event->quad_count;
        } else if (event->kind == GFX_RECORDED_EVENT_CLEAR) {
            CHECK_EQ_INT(event->flags, GFX_CLEAR_COLOR | GFX_CLEAR_DEPTH);
            const float width = event->target == nullptr ? 640.0f : 422.0f;
            CHECK(event->view.scissor_width == width);
        }
    }
    CHECK_EQ_INT(submitted, 9);
    CHECK_EQ_INT(GfxRecorder_Quad(2)->vertices[0].color.red, 27);
    CHECK_EQ_INT(GfxRecorder_Quad(5)->vertices[0].color.red, 28);
    CHECK(
        GfxRecorder_Quad(1)->texture == Anm_GetTexture(ANM_SLOT_TEXTURE(0, 2)));
    CHECK(
        GfxRecorder_Quad(4)->texture == Anm_GetTexture(ANM_SLOT_TEXTURE(0, 3)));
    CHECK(
        GfxRecorder_Quad(7)->texture == Anm_GetTexture(ANM_SLOT_TEXTURE(0, 2)));
    Anm_Free(5);
    M_RunFrame();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 9);
    Anm_Free(0);
    M_RunFrame();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 4);
    CHECK(Result_Log(Anm_Load(0, "text-test.anm"), LOG_LEVEL_ERROR));
    M_RunFrame();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 9);
    M_Teardown();
}

// Returns the red of the first quad drawn from texture, or -1 for none.
static int32_t M_RedOf(const GFX_TEXTURE *const texture)
{
    for (int32_t i = 0; i < GfxRecorder_QuadCount(); i++) {
        const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(i);
        if (quad->texture == texture) {
            return quad->vertices[0].color.red;
        }
    }
    return -1;
}

static const GFX_RECORDED_QUAD *M_FindQuad(const int32_t red)
{
    for (int32_t i = 0; i < GfxRecorder_QuadCount(); i++) {
        const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(i);
        if (quad->vertices[0].color.red == red) {
            return quad;
        }
    }
    return nullptr;
}

static bool M_HasScissor(
    const GFX_RECORDED_QUAD *const quad, const VIEWPORT *const viewport)
{
    return quad != nullptr && quad->view.scissor_x == viewport->x
        && quad->view.scissor_y == viewport->y
        && quad->view.scissor_width == viewport->width
        && quad->view.scissor_height == viewport->height;
}

TEST(binding_a_target_resets_the_viewport_until_a_camera_select)
{
    M_Setup("target-viewport");
    M_LoadTextTargets();
    M_Spawn(ANM_SPAWN_PRIMARY_BACK, 3);
    M_Spawn(ANM_SPAWN_PRIMARY_BACK, 4);
    M_Spawn(ANM_SPAWN_SECONDARY_BACK, ANM_LAYER_SECONDARY_FRONT);
    M_RunFrame();
    const VIEWPORT full = { 0.0f, 0.0f, 640.0f, 480.0f, 0.0f, 1.0f };
    // Layer 3 draws under the background camera, layer 4 after the
    // secondary target is bound, and the front layer under the play area.
    CHECK(M_HasScissor(
        M_FindQuad(3), &Render_GetCamera(RENDER_STAGE_BACKGROUND)->viewport));
    CHECK(M_HasScissor(M_FindQuad(4), &full));
    CHECK(M_HasScissor(
        M_FindQuad(ANM_LAYER_SECONDARY_FRONT),
        &Render_GetCamera(RENDER_STAGE_PLAY_AREA)->viewport));
    M_Teardown();
}

TEST(primary_composite_takes_interrupts_only_when_stepped)
{
    M_Setup("text-interrupt");
    AnmBuilder_Init(&m_Builder);
    ANM_BUILDER_ANM *const base = AnmBuilder_Add(&m_Builder, 640, 480, "@");
    for (int32_t i = 0; i < 81; i++) {
        const int32_t script = AnmBuilder_BeginScript(base, i);
        AnmBuilder_End(base, script);
    }
    AnmBuilder_Add(&m_Builder, 640, 480, "@");
    ANM_BUILDER_ANM *const primary = AnmBuilder_Add(&m_Builder, 640, 480, "@R");
    AnmBuilder_AddSprite(primary, 0, 0, 0, 640, 480);
    const int32_t script = AnmBuilder_BeginScript(primary, 81);
    const uint32_t sprite = 0;
    const uint32_t alpha = 255;
    const uint32_t white[3] = { 255, 255, 255 };
    const uint32_t mode = ANM_DRAW_MODE_UNROTATED_NO_ROUND;
    const uint32_t interrupt = 3;
    const uint32_t red[3] = { 3, 0, 0 };
    AnmBuilder_Instr(primary, script, 3, 0, 0, &sprite, 1);
    AnmBuilder_Instr(primary, script, 51, 0, 0, &alpha, 1);
    AnmBuilder_Instr(primary, script, 52, 0, 0, white, 3);
    AnmBuilder_Instr(primary, script, 67, 0, 0, &mode, 1);
    AnmBuilder_Instr(primary, script, 63, 0, 0, nullptr, 0);
    AnmBuilder_Instr(primary, script, 64, 0, 0, &interrupt, 1);
    AnmBuilder_Instr(primary, script, 52, 0, 0, red, 3);
    AnmBuilder_Instr(primary, script, 63, 0, 0, nullptr, 0);
    AnmBuilder_End(primary, script);
    ANM_BUILDER_ANM *const secondary =
        AnmBuilder_Add(&m_Builder, 640, 480, "@R");
    AnmBuilder_AddSprite(secondary, 1, 0, 0, 640, 480);
    M_AddScript(secondary, 82, 1);
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "text-test.anm");
    Th11Data_Unmount();
    CHECK(Result_Log(Th11Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Anm_Load(0, "text-test.anm"), LOG_LEVEL_ERROR));
    const GFX_TEXTURE *const target = Anm_GetTexture(ANM_SLOT_TEXTURE(0, 2));
    M_RunFrame();
    CHECK_EQ_INT(M_RedOf(target), 255);
    Render_InterruptPrimary(3);
    M_RunFrame();
    CHECK_EQ_INT(M_RedOf(target), 255);
    Render_StepPrimary();
    M_RunFrame();
    CHECK_EQ_INT(M_RedOf(target), 3);
    M_Teardown();
}

TEST(camera_snapshots_preserve_separate_motion_delta_and_position)
{
    Render_Reset();
    RENDER_CAMERA camera = *Render_GetCamera(RENDER_STAGE_PLAY_AREA);
    camera.position = (VEC3) { 11, 22, -333 };
    camera.scroll_step = (VEC3) { 1, 2, 3 };
    Render_SetCamera(RENDER_STAGE_PLAY_AREA, &camera);
    const RENDER_CAMERA *const stored =
        Render_GetCamera(RENDER_STAGE_PLAY_AREA);
    CHECK(stored->position.x == 11 && stored->position.z == -333);
    CHECK(stored->scroll_step.x == 1 && stored->scroll_step.z == 3);
    CHECK(Render_GetCamera(RENDER_STAGE_BACKGROUND)->scroll_step.x == 0);
    Render_Reset();
    CHECK(Render_GetCamera(RENDER_STAGE_PLAY_AREA)->scroll_step.x == 0);
}
