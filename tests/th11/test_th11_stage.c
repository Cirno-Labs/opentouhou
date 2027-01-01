#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th11/th11_anm_builder.h"
#include "tests/th11/th11_data.h"
#include "th11/anm.h"
#include "th11/chain.h"
#include "th11/data.h"
#include "th11/game_time.h"
#include "th11/random.h"
#include "th11/render.h"
#include "th11/stage.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/gfx.h"
#include "core/host.h"
#include "core/host/null.h"
#include "core/io/file.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "core/vfs.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define M_OBJECT_OFFSET 0x200
#define M_INSTANCES_OFFSET 0x300
#define M_SCRIPT_OFFSET 0x400

// One instruction of a test script, with its arguments.
typedef struct {
    int32_t time;
    int16_t opcode;
    int32_t arg_count;
    STAGE_ARG args[STAGE_ARG_COUNT];
} M_INSTR;

typedef struct {
    uint8_t bytes[0x800];
    size_t size;
} M_STD;

static const TH11_DATA_FILE m_Version = { "th11_0100a.ver", "0100a" };
static const int32_t m_SwayModes[] = {
    STAGE_SWAY_SLOW,
    STAGE_SWAY_SMALL,
    STAGE_SWAY_FIGURE_EIGHT,
};

static const int32_t m_SwayFrames[] = { 256, 128, 512 };
static const float m_SwayAmplitudes[] = { 50.0f, 15.0f, -70.0f };
static const float m_VectorHalfway[] = {
    8, 4, 2, 1, 12, 14, 15, 32, 8, 8, 8, 8, 8, 8, 8, 0, 16, 16,
};

static const M_INSTR m_Stop[] = {
    { 0, STAGE_OP_STOP, 0, {} },
};

static char *m_Directory;

static void M_Put(M_STD *const std, const size_t at, const void *data, size_t n)
{
    memcpy(&std->bytes[at], data, n);
    if (at + n > std->size) {
        std->size = at + n;
    }
}

static void M_PutI16(M_STD *const std, const size_t at, const int16_t v)
{
    M_Put(std, at, &v, 2);
}

static void M_PutI32(M_STD *const std, const size_t at, const int32_t v)
{
    M_Put(std, at, &v, 4);
}

static void M_PutF32(M_STD *const std, const size_t at, const float v)
{
    M_Put(std, at, &v, 4);
}

// Builds stage01.std: object 0 on layer 3 with a quad at script 0 and one
// at script 1, placed once at the origin, and the script; stops after it.
static void M_BuildStd(
    M_STD *const std, const M_INSTR *const script, const int32_t count)
{
    memset(std, 0, sizeof(*std));
    M_PutI16(std, 0, 1);
    M_PutI16(std, 2, 2);
    M_PutI32(std, 4, M_INSTANCES_OFFSET);
    M_PutI32(std, 8, M_SCRIPT_OFFSET);
    M_Put(std, 0x10, "stage.anm", 9);
    M_PutI32(std, 0x90, M_OBJECT_OFFSET);
    M_PutI16(std, M_OBJECT_OFFSET + 2, 3);
    M_PutF32(std, M_OBJECT_OFFSET + 0x10, 100.0f);
    M_PutF32(std, M_OBJECT_OFFSET + 0x14, 100.0f);
    M_PutF32(std, M_OBJECT_OFFSET + 0x18, 100.0f);
    for (int32_t i = 0; i < 2; i++) {
        const size_t quad = M_OBJECT_OFFSET + 0x1c + 0x1c * (size_t)i;
        M_PutI16(std, quad + 2, 0x1c);
        M_PutI16(std, quad + 4, (int16_t)i);
    }
    M_PutI16(std, M_OBJECT_OFFSET + 0x1c + 0x38, -1);
    M_PutI16(std, M_INSTANCES_OFFSET + 0x10, -1);
    size_t at = M_SCRIPT_OFFSET;
    for (int32_t i = 0; i < count; i++) {
        const M_INSTR *const instr = &script[i];
        const int16_t size = (int16_t)(8 + 4 * instr->arg_count);
        M_PutI32(std, at, instr->time);
        M_PutI16(std, at + 4, instr->opcode);
        M_PutI16(std, at + 6, size);
        M_Put(std, at + 8, instr->args, 4 * (size_t)instr->arg_count);
        at += (size_t)size;
    }
}

// Writes stage.anm: script 0 shows sprite 0 and holds, script 1 ends at
// once.
static void M_WriteAnm(void)
{
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 256, 256, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 32.0f, 64.0f);
    const uint32_t args[1] = { 0 };
    const uint32_t mode = ANM_DRAW_MODE_WORLD;
    const int32_t shown = AnmBuilder_BeginScript(anm, 0);
    AnmBuilder_Instr(anm, shown, 3, 0, 0, args, 1);
    AnmBuilder_Instr(anm, shown, 67, 0, 0, &mode, 1);
    AnmBuilder_Instr(anm, shown, 63, 0, 0, args, 0);
    AnmBuilder_End(anm, shown);
    const int32_t ended = AnmBuilder_BeginScript(anm, 1);
    AnmBuilder_End(anm, ended);
    for (int32_t i = 2; i < 81; i++) {
        const int32_t empty = AnmBuilder_BeginScript(anm, i);
        if (i == 2) {
            const uint32_t flat = ANM_DRAW_MODE_UNROTATED_NO_ROUND;
            const float coordinates[3] = { 100, 100, 0 };
            uint32_t position[3];
            memcpy(position, coordinates, sizeof(position));
            AnmBuilder_Instr(anm, empty, 3, 0, 0, args, 1);
            AnmBuilder_Instr(anm, empty, 67, 0, 0, &flat, 1);
            AnmBuilder_Instr(anm, empty, 48, 0, 0, position, 3);
            AnmBuilder_Instr(anm, empty, 63, 0, 0, nullptr, 0);
        }
        AnmBuilder_End(anm, empty);
    }
    const int32_t mesh = AnmBuilder_BeginScript(anm, 81);
    AnmBuilder_Instr(anm, mesh, 3, 0, 0, args, 1);
    AnmBuilder_Instr(anm, mesh, 63, 0, 0, nullptr, 0);
    AnmBuilder_End(anm, mesh);
    AnmBuilder_WriteFile(&builder, m_Directory, "stage.anm");
}

// Writes std as stage 1 and stage 2, then loads stage 1.
static RESULT M_SetupWith(const char *const case_name, const M_STD *const std)
{
    m_Directory = TestDir_Prepare(case_name);
    Th11Data_WriteArchive(m_Directory, &m_Version, 1);
    Th11Data_WriteFile(m_Directory, "stage01.std", std->bytes, std->size);
    Th11Data_WriteFile(m_Directory, "stage02.std", std->bytes, std->size);
    M_WriteAnm();
    GfxRecorder_Start();
    CHECK(Result_Log(Th11Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    Render_Reset();
    return Stage_Load(1);
}

// Registers the loaded stage and enables it, as its first calc does.
static void M_Register(void)
{
    CHECK(Result_Log(Stage_Register(), LOG_LEVEL_ERROR));
    Stage_SetEnabled(true);
}

static void M_Setup(
    const char *const case_name, const M_INSTR *const script,
    const int32_t count)
{
    M_STD std;
    M_BuildStd(&std, script, count);
    CHECK(Result_Log(M_SetupWith(case_name, &std), LOG_LEVEL_ERROR));
    M_Register();
}

static void M_Teardown(void)
{
    Stage_Remove();
    Chain_Shutdown();
    Render_Shutdown();
    Anm_Shutdown();
    Th11Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

static void M_Run(const int32_t updates)
{
    for (int32_t i = 0; i < updates; i++) {
        Chain_RunCalc();
    }
}

TEST(loading_reads_the_objects_the_instances_and_the_script)
{
    // clang-format off
    const M_INSTR script[] = {
        { 0, STAGE_OP_FOV, 1, { { .f = 0.5f } } },
        { 5, STAGE_OP_JUMP, 2, { { .i = 0 }, { .i = 3 } } },
    };
    // clang-format on
    M_Setup("load", script, 2);
    CHECK_EQ_INT(g_Stage->data.slot, 4);
    CHECK_EQ_INT(g_Stage->data.object_count, 1);
    CHECK_EQ_INT(g_Stage->data.objects[0].layer, 3);
    CHECK_EQ_INT(g_Stage->data.objects[0].quad_count, 2);
    CHECK(g_Stage->data.objects[0].size.x == 100.0f);
    CHECK_EQ_INT(g_Stage->data.instance_count, 1);
    CHECK_EQ_INT(g_Stage->data.script_count, 2);
    CHECK_EQ_INT(g_Stage->data.script[1].args[0].i, 0);
    CHECK(g_Stage->camera.position.z == -600.0f);
    CHECK(g_Stage->camera.direction.y == 300.0f);
    CHECK(g_Stage->draw_distance == 9610000.0f);
    M_Teardown();
}

TEST(registering_starts_the_quads_and_adds_the_elements)
{
    M_Setup("register", m_Stop, 1);
    CHECK_EQ_INT(g_Stage->data.objects[0].quads[1].sprite, 1);
    CHECK(g_Stage->data.sprites[0].sprite_data != nullptr);
    M_Run(1);
    CHECK_EQ_INT(g_Stage->frames, 1);
    CHECK_EQ_INT(g_Stage->data.sprites[0].font_width, 16);
    CHECK_EQ_INT(g_Stage->data.sprites[0].font_height, 16);
    M_Teardown();
}

TEST(an_object_animates_until_all_of_its_sprites_end)
{
    M_Setup("animating", m_Stop, 1);
    M_Run(3);
    CHECK(g_Stage->data.objects[0].animating);
    M_Teardown();
}

TEST(a_script_that_runs_past_its_end_fails_the_load)
{
    // clang-format off
    const M_INSTR script[] = {
        { 0, STAGE_OP_FOV, 1, { { .f = 0.5f } } },
    };
    // clang-format on
    M_STD std;
    M_BuildStd(&std, script, 1);
    CHECK(!Result_Ignore(M_SetupWith("past_end", &std)));
    M_Teardown();
}

TEST(a_jump_outside_the_instructions_fails_the_load)
{
    // clang-format off
    const M_INSTR script[] = {
        { 0, STAGE_OP_JUMP, 2, { { .i = 4 }, { .i = 0 } } },
    };
    // clang-format on
    M_STD std;
    M_BuildStd(&std, script, 1);
    CHECK(!Result_Ignore(M_SetupWith("bad_jump", &std)));
    M_Teardown();
}

TEST(stop_holds_the_script_clock_and_a_jump_sets_it)
{
    // clang-format off
    const M_INSTR script[] = {
        { 2, STAGE_OP_JUMP, 2, { { .i = 24 }, { .i = 10 } } },
        { 0, STAGE_OP_STOP, 0, {} },
        { 12, STAGE_OP_STOP, 0, {} },
    };
    // clang-format on
    M_Setup("stop", script, 3);
    M_Run(3);
    CHECK_EQ_INT(g_Stage->script.index, 2);
    CHECK_EQ_INT(g_Stage->script.time.current, 11);
    M_Run(5);
    CHECK_EQ_INT(g_Stage->script.time.current, 12);
    M_Teardown();
}

TEST(a_step_runs_the_stage_once_outside_the_calcs)
{
    const M_INSTR script[] = {
        { 100, STAGE_OP_STOP, 0, {} },
    };
    M_Setup("step", script, 1);
    M_Run(2);
    CHECK_EQ_INT(g_Stage->frames, 2);
    Stage_Step();
    CHECK_EQ_INT(g_Stage->frames, 3);
    CHECK_EQ_INT(g_Stage->script.time.current, 3);
    M_Teardown();
}

TEST(a_registered_stage_waits_until_it_is_enabled)
{
    // The game enables a next stage's elements only once the stage before
    // has shown its result, so its clock must not run while it is loaded.
    const int32_t stop_time = 100;
    const int32_t held_calcs = 3;
    const int32_t enabled_calcs = 2;
    const M_INSTR script[] = {
        { stop_time, STAGE_OP_STOP, 0, {} },
    };
    M_STD std;
    M_BuildStd(&std, script, 1);
    CHECK(Result_Log(M_SetupWith("held", &std), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Stage_Register(), LOG_LEVEL_ERROR));
    const int32_t time = g_Stage->script.time.current;
    M_Run(held_calcs);
    CHECK_EQ_INT(g_Stage->frames, 0);
    CHECK_EQ_INT(g_Stage->script.time.current, time);
    Stage_SetEnabled(true);
    M_Run(enabled_calcs);
    CHECK_EQ_INT(g_Stage->frames, enabled_calcs);
    M_Teardown();
}

TEST(a_position_sets_the_scroll_step_for_its_update)
{
    // clang-format off
    const M_INSTR script[] = {
        { 1, STAGE_OP_POS, 3, { { .f = 0.0f }, { .f = 10.0f }, { .f = -600.0f } } },
        { 1, STAGE_OP_STOP, 0, {} },
    };
    // clang-format on
    M_Setup("scroll", script, 2);
    M_Run(2);
    CHECK(g_Stage->camera.scroll_step.y == 10.0f);
    CHECK(Anm_GetStageView()->scroll_step.y == 10.0f);
    CHECK(Render_GetCamera(RENDER_STAGE_BACKGROUND)->scroll_step.y == 10.0f);
    CHECK(Render_GetCamera(RENDER_STAGE_PLAY_AREA)->scroll_step.y == 0.0f);
    M_Run(1);
    CHECK(g_Stage->camera.scroll_step.y == 0.0f);
    CHECK(Render_GetCamera(RENDER_STAGE_BACKGROUND)->scroll_step.y == 0.0f);
    M_Teardown();
}

TEST(an_eased_move_reaches_its_goal_on_its_last_frame)
{
    // clang-format off
    const M_INSTR script[] = {
        { 0, STAGE_OP_DIR_EASE, 5, { { .i = 4 }, { .i = ANM_EASE_LINEAR }, { .f = 0.0f }, { .f = 0.0f }, { .f = 100.0f } } },
        { 0, STAGE_OP_STOP, 0, {} },
    };
    // clang-format on
    M_Setup("ease", script, 2);
    M_Run(2);
    // The move's first step comes in the update that starts it.
    CHECK(g_Stage->camera.direction.y == 150.0f);
    CHECK(g_Stage->camera.direction.z == 350.0f);
    M_Run(2);
    CHECK(g_Stage->camera.direction.z == 100.0f);
    CHECK_EQ_INT(g_Stage->moves.dir.frames, 0);
    M_Teardown();
}

TEST(a_fog_ease_packs_the_truncated_channels)
{
    // clang-format off
    const M_INSTR script[] = {
        { 0, STAGE_OP_FOG, 3, { { .u = COLOR_ARGB(0xff, 0x00, 0x00, 0x00) }, { .f = 100.0f }, { .f = 200.0f } } },
        { 0, STAGE_OP_FOG_EASE, 5, { { .i = 4 }, { .i = ANM_EASE_LINEAR }, { .u = COLOR_ARGB(0xff, 0x03, 0x00, 0x00) }, { .f = 300.0f }, { .f = 400.0f } } },
        { 0, STAGE_OP_STOP, 0, {} },
    };
    // clang-format on
    M_Setup("fog", script, 3);
    M_Run(1);
    CHECK(g_Stage->fog.red == 0.75f);
    CHECK_EQ_INT(g_Stage->fog.color, COLOR_ARGB(0xff, 0x00, 0x00, 0x00));
    CHECK(g_Stage->fog.near == 150.0f);
    M_Run(1);
    CHECK_EQ_INT(g_Stage->fog.color, COLOR_ARGB(0xff, 0x01, 0x00, 0x00));
    CHECK(Render_GetCamera(RENDER_STAGE_BACKGROUND)->fog_far == 300.0f);
    M_Teardown();
}

TEST(the_sway_moves_the_eye_from_the_middle)
{
    // clang-format off
    const M_INSTR script[] = {
        { 0, STAGE_OP_SWAY, 1, { { .i = STAGE_SWAY_SINE } } },
        { 0, STAGE_OP_STOP, 0, {} },
    };
    // clang-format on
    M_Setup("sway", script, 2);
    M_Run(1);
    CHECK(fabsf(g_Stage->camera.eye_offset.x) < 0.001f);
    M_Run(128);
    CHECK(fabsf(g_Stage->camera.eye_offset.x - 50.0f) < 0.01f);
    CHECK_EQ_INT(g_Stage->sway.time.current, 129);
    M_Teardown();
}

TEST(a_backdrop_starts_at_its_script_and_a_negative_one_hides_it)
{
    // clang-format off
    const M_INSTR script[] = {
        { 0, STAGE_OP_BACKDROP, 2, { { .i = 2 }, { .i = 0 } } },
        { 1, STAGE_OP_BACKDROP, 2, { { .i = 2 }, { .i = -1 } } },
        { 1, STAGE_OP_STOP, 0, {} },
    };
    // clang-format on
    M_Setup("backdrop", script, 3);
    M_Run(1);
    CHECK(g_Stage->backdrops[2].sprite_data != nullptr);
    CHECK(g_Stage->backdrops[2].visible);
    M_Run(1);
    CHECK(!g_Stage->backdrops[2].visible);
    M_Teardown();
}

TEST(the_draws_clear_to_the_fog_and_draw_the_quads_in_view)
{
    // clang-format off
    const M_INSTR script[] = {
        { 0, STAGE_OP_DIR, 3, { { .f = 0.0f }, { .f = 0.0f }, { .f = 1.0f } } },
        { 0, STAGE_OP_FOG, 3, { { .u = COLOR_ARGB(0xff, 0x40, 0x50, 0x60) }, { .f = 100.0f }, { .f = 900.0f } } },
        { 0, STAGE_OP_STOP, 0, {} },
    };
    // clang-format on
    M_Setup("draw", script, 3);
    M_Run(1);
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_ClearCount(), 1);
    CHECK_EQ_INT(
        GfxRecorder_LastClear()->flags, GFX_CLEAR_COLOR | GFX_CLEAR_DEPTH);
    // Quad 1's script ended, so only quad 0 draws, in the stage's fog.
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    CHECK(GfxRecorder_Quad(0)->view.fog.enabled);
    CHECK(GfxRecorder_Quad(0)->view.fog.end == 900.0f);
    CHECK_EQ_INT(GfxRecorder_Quad(0)->view.fog.mode, GFX_FOG_PER_VERTEX);
    M_Teardown();
}

TEST(screen_shake_moves_unprojected_background_geometry_once)
{
    const M_INSTR script[] = {
        { 0, STAGE_OP_BACKDROP, 2, { { .i = 0 }, { .i = 2 } } },
        { 0, STAGE_OP_STOP, 0, {} },
    };
    M_Setup("shake", script, 2);
    M_Run(1);
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    CHECK(GfxRecorder_QuadCount() > 0);
    const VEC3 before = GfxRecorder_Quad(0)->vertices[0].position;
    const MAT4 view = GfxRecorder_Quad(0)->view.view;
    Render_SetShake((VEC2) { -6.0f, 4.0f });
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    const VEC3 after = GfxRecorder_Quad(0)->vertices[0].position;
    CHECK(after.x - before.x == -6.0f);
    CHECK(after.y - before.y == 4.0f);
    CHECK(memcmp(&view, &GfxRecorder_Quad(0)->view.view, sizeof(view)) == 0);
    M_Teardown();
}

TEST(a_quad_sits_at_its_place_plus_the_script_position)
{
    const M_INSTR script[] = {
        { 0, STAGE_OP_DIR, 3, { { .f = 0 }, { .f = 0 }, { .f = 1 } } },
        { 0, STAGE_OP_STOP, 0, {} },
    };
    M_STD std;
    M_BuildStd(&std, script, 2);
    M_PutF32(&std, M_OBJECT_OFFSET + 0x1c + 8, 10.0f);
    M_PutF32(&std, M_OBJECT_OFFSET + 0x1c + 12, 20.0f);
    M_PutF32(&std, M_OBJECT_OFFSET + 0x1c + 16, 30.0f);
    CHECK(Result_Log(M_SetupWith("place", &std), LOG_LEVEL_ERROR));
    M_Register();
    M_Run(1);
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    const ANM_VM *const vm = &g_Stage->data.sprites[0];
    CHECK(vm->pos_offset.x == 10.0f && vm->pos_offset.z == 30.0f);
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    CHECK(GfxRecorder_Quad(0)->has_world);
    CHECK(GfxRecorder_Quad(0)->world.m[3][0] == 10.0f);
    CHECK(GfxRecorder_Quad(0)->world.m[3][2] == 30.0f);
    M_Teardown();
}

// Loads and registers stage 1, then stage 2, and starts the fade from one
// to the other.
static void M_SetupFade(const char *const case_name)
{
    M_Setup(case_name, m_Stop, 1);
    CHECK(Result_Log(Stage_Load(2), LOG_LEVEL_ERROR));
    M_Register();
    Stage_BeginFade();
}

// Runs frames calcs, each with its draws.
static void M_RunFrames(const int32_t frames)
{
    for (int32_t i = 0; i < frames; i++) {
        Chain_RunCalc();
        Gfx_BeginTick((GFX_COLOR) {});
        Chain_RunDraw();
        Gfx_EndTick();
    }
}

// Returns whether quad 0 presents through the view of the last tick when
// blended halfway toward the tick before.
static bool M_ViewUnblended(void)
{
    const MAT4 halfway = GfxRecorder_BlendView(0.5f, 0)->view;
    const MAT4 last = GfxRecorder_BlendView(1.0f, 0)->view;
    return memcmp(&halfway, &last, sizeof(halfway)) == 0;
}

TEST(a_position_jump_keeps_the_views_from_blending_for_a_tick)
{
    // clang-format off
    const M_INSTR script[] = {
        { 0, STAGE_OP_DIR, 3, { { .f = 0.0f }, { .f = 0.0f }, { .f = 1.0f } } },
        { 1, STAGE_OP_DIR, 3, { { .f = 0.0f }, { .f = 0.1f }, { .f = 1.0f } } },
        { 2, STAGE_OP_POS, 3, { { .f = 0.0f }, { .f = 0.0f }, { .f = -500.0f } } },
        { 2, STAGE_OP_STOP, 0, {} },
    };
    // clang-format on
    M_Setup("jump", script, 4);
    M_RunFrames(1);
    // A turn blends.
    M_RunFrames(1);
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    CHECK(!M_ViewUnblended());
    // A jump does not.
    M_RunFrames(1);
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    CHECK(M_ViewUnblended());
    M_Teardown();
}

TEST(a_fade_holds_the_next_stage_for_60_frames)
{
    M_SetupFade("fade_start");
    CHECK_EQ_INT(g_Stage->data.slot, 3);
    CHECK_EQ_INT(g_Stage->fade.state, STAGE_FADE_IN);
    CHECK_EQ_INT(g_Stage->fade.timer.current, 60);
    M_RunFrames(1);
    // The next stage waits out its first update.
    CHECK_EQ_INT(g_Stage->frames, 0);
    CHECK_EQ_INT(g_Stage->fade.timer.current, 59);
    CHECK(g_Stage->objects_hidden);
    M_RunFrames(1);
    CHECK_EQ_INT(g_Stage->frames, 1);
    M_Teardown();
}

TEST(the_stage_before_ends_its_fade_after_30_draws_and_frees)
{
    M_SetupFade("fade_out");
    M_RunFrames(29);
    Stage_FreeFaded();
    CHECK(Anm_GetFile(4) != nullptr);
    M_RunFrames(1);
    Stage_FreeFaded();
    CHECK(Anm_GetFile(4) == nullptr);
    CHECK(Anm_GetFile(3) != nullptr);
    M_Teardown();
}

TEST(the_next_stage_shows_its_objects_once_its_timer_drops_below_30)
{
    M_SetupFade("fade_in");
    M_RunFrames(31);
    CHECK_EQ_INT(g_Stage->fade.state, STAGE_FADE_IN);
    CHECK_EQ_INT(g_Stage->fade.timer.current, 29);
    CHECK(g_Stage->objects_hidden);
    M_RunFrames(1);
    CHECK_EQ_INT(g_Stage->fade.state, STAGE_FADE_NONE);
    CHECK_EQ_INT(g_Stage->fade.timer.current, 0);
    CHECK(!g_Stage->objects_hidden);
    M_Teardown();
}

TEST(missing_instance_terminators_and_out_of_range_offsets_fail)
{
    M_STD std;
    M_BuildStd(&std, m_Stop, 1);
    M_PutI32(&std, 4, (int32_t)std.size - 2);
    M_PutI16(&std, std.size - 2, 0);
    CHECK(!Result_Ignore(M_SetupWith("missing-instance-end", &std)));
    M_Teardown();
    M_BuildStd(&std, m_Stop, 1);
    M_PutI32(&std, 4, INT32_MAX);
    CHECK(!Result_Ignore(M_SetupWith("instance-offset", &std)));
    M_Teardown();
    M_BuildStd(&std, m_Stop, 1);
    M_PutI32(&std, 0x90, INT32_MAX);
    CHECK(!Result_Ignore(M_SetupWith("object-offset", &std)));
    M_Teardown();
}

TEST(short_instructions_and_immediate_jump_cycles_fail)
{
    const M_INSTR short_script[] = {
        { 0, STAGE_OP_POS, 2, {} },
        { 0, STAGE_OP_STOP, 0, {} },
    };
    M_STD std;
    M_BuildStd(&std, short_script, 2);
    CHECK(!Result_Ignore(M_SetupWith("short-args", &std)));
    M_Teardown();
    const M_INSTR cycle[] = {
        { 0, STAGE_OP_JUMP, 2, {} },
    };
    M_BuildStd(&std, cycle, 1);
    CHECK(!Result_Ignore(M_SetupWith("immediate-cycle", &std)));
    M_Teardown();
}

TEST(a_marker_seeks_past_the_match_and_unknown_markers_do_nothing)
{
    const M_INSTR script[] = {
        { 0, STAGE_OP_STOP, 0, {} },
        { 5, STAGE_OP_MARKER, 1, { { .i = 12 } } },
        { 90, STAGE_OP_FOV, 1, { { .f = 0.75f } } },
        { 100, STAGE_OP_STOP, 0, {} },
    };
    M_Setup("marker", script, 4);
    Stage_SeekScript(13);
    CHECK_EQ_INT(g_Stage->script.index, 0);
    Stage_SeekScript(12);
    CHECK_EQ_INT(g_Stage->script.index, 2);
    CHECK_EQ_INT(g_Stage->script.time.current, 90);
    CHECK_EQ_INT(g_Stage->script.time.previous, 89);
    M_Run(1);
    CHECK(g_Stage->camera.fov == 0.75f);
    CHECK_EQ_INT(g_Stage->script.time.current, 91);
    M_Teardown();
}

TEST(the_sway_phase_rounds_each_step_to_float)
{
    // clang-format off
    const M_INSTR script[] = {
        { 0, STAGE_OP_SWAY, 1, { { .i = STAGE_SWAY_SINE } } },
        { 0, STAGE_OP_STOP, 0, {} },
    };
    // clang-format on
    M_Setup("sway-rounding", script, 2);
    M_Run(31);
    // At 31 frames one rounding in double gives another phase.
    const float elapsed = g_Stage->sway.time.elapsed;
    CHECK(elapsed == 31.0f);
    const float phase = elapsed * MATH_PI * 2.0f * (1.0f / 512) - MATH_PI;
    const double pi = MATH_PI;
    CHECK(phase != (float)(elapsed * pi * 2.0 / 512 - pi));
    M_Run(1);
    CHECK(g_Stage->camera.eye_offset.x == (float)(-50.0 * X87_Sin(phase)));
    M_Teardown();
}

TEST(the_slow_small_and_figure_eight_oscillators_keep_their_amplitudes)
{
    for (int32_t i = 0; i < 3; i++) {
        const M_INSTR script[] = {
            { 0, STAGE_OP_SWAY, 1, { { .i = m_SwayModes[i] } } },
            { 0, STAGE_OP_STOP, 0, {} },
        };
        M_Setup("oscillator-modes", script, 2);
        M_Run(m_SwayFrames[i] + 1);
        CHECK(
            fabsf(g_Stage->camera.eye_offset.x - m_SwayAmplitudes[i]) < 0.01f);
        CHECK(g_Stage->camera.up.x > 0);
        M_Teardown();
    }
}

TEST(disabling_an_oscillator_resets_all_eye_offsets_and_the_up_vector)
{
    const M_INSTR script[] = {
        { 0, STAGE_OP_SWAY, 1, { { .i = STAGE_SWAY_FIGURE_EIGHT } } },
        { 200, STAGE_OP_SWAY, 1, { { .i = STAGE_SWAY_NONE } } },
        { 200, STAGE_OP_STOP, 0, {} },
    };
    M_Setup("oscillator-reset", script, 3);
    M_Run(200);
    CHECK(fabsf(g_Stage->camera.eye_offset.x) > 1);
    CHECK(fabsf(g_Stage->camera.eye_offset.z) > 1);
    M_Run(1);
    CHECK(g_Stage->camera.eye_offset.x == 0);
    CHECK(g_Stage->camera.eye_offset.y == 0);
    CHECK(g_Stage->camera.eye_offset.z == 0);
    CHECK(
        g_Stage->camera.up.x == 0 && g_Stage->camera.up.y == 1
        && g_Stage->camera.up.z == 0);
    M_Teardown();
}

TEST(vector_easing_modes_and_special_modes_keep_their_source_steps)
{
    for (int32_t mode = 0; mode <= ANM_EASE_ACCELERATE; mode++) {
        const M_INSTR script[] = {
            {
                0,
                STAGE_OP_POS_EASE,
                5,
                {
                    { .i = 4 },
                    { .i = mode },
                    { .f = 16 },
                    { .f = 0 },
                    { .f = -600 },
                },
            },
            { 0, STAGE_OP_STOP, 0, {} },
        };
        M_Setup("vector-curves", script, 2);
        M_Run(2);
        CHECK(g_Stage->camera.position.x == m_VectorHalfway[mode]);
        M_Run(2);
        CHECK_EQ_INT(g_Stage->moves.pos.frames, 0);
        CHECK(
            g_Stage->camera.position.x
            == (mode == ANM_EASE_ADD ? 48.0f : 16.0f));
        M_Teardown();
    }
}

TEST(middle_plane_samples_keep_a_box_whose_corners_cross_both_clip_planes)
{
    const M_INSTR script[] = {
        { 0, STAGE_OP_DIR, 3, { { .f = 1 }, { .f = 0 }, { .f = 0 } } },
        { 0, STAGE_OP_STOP, 0, {} },
    };
    M_STD std;
    M_BuildStd(&std, script, 2);
    M_PutF32(&std, M_OBJECT_OFFSET + 4, 600);
    M_PutF32(&std, M_OBJECT_OFFSET + 12, -600);
    M_PutF32(&std, M_OBJECT_OFFSET + 16, 6000);
    M_PutF32(&std, M_OBJECT_OFFSET + 0x1c + 8, 600);
    M_PutF32(&std, M_OBJECT_OFFSET + 0x1c + 16, -600);
    CHECK(
        Result_Log(M_SetupWith("middle-culling-plane", &std), LOG_LEVEL_ERROR));
    M_Register();
    M_RunFrames(1);
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    CHECK_EQ_INT(g_Stage->draws.accepted_objects, 1);
    CHECK_EQ_INT(g_Stage->draws.rejected_objects, 0);
    M_Teardown();
}

TEST(repeated_instances_draw_distinct_positions_and_presentation_ids)
{
    const M_INSTR script[] = {
        { 0, STAGE_OP_DIR, 3, { { .f = 0 }, { .f = 0 }, { .f = 1 } } },
        { 0, STAGE_OP_STOP, 0, {} },
    };
    M_STD std;
    M_BuildStd(&std, script, 2);
    M_PutI16(&std, M_INSTANCES_OFFSET + 16, 0);
    M_PutF32(&std, M_INSTANCES_OFFSET + 20, 25);
    M_PutI16(&std, M_INSTANCES_OFFSET + 32, -1);
    CHECK(Result_Log(M_SetupWith("repeated-instances", &std), LOG_LEVEL_ERROR));
    M_Register();
    M_RunFrames(1);
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 2);
    CHECK(GfxRecorder_Quad(0)->world.m[3][0] == 0);
    CHECK(GfxRecorder_Quad(1)->world.m[3][0] == 25);
    CHECK(GfxRecorder_QuadId(0) != GfxRecorder_QuadId(1));
    CHECK_EQ_INT(g_Stage->draws.primitives, 4);
    CHECK_EQ_INT(g_Stage->draws.accepted_objects, 2);
    M_Teardown();
}

TEST(the_stage_keeps_the_screen_shake_of_its_camera)
{
    const M_INSTR script[] = {
        { 0, STAGE_OP_STOP, 0, {} },
    };
    M_Setup("camera-shake", script, 1);
    RENDER_CAMERA shaken = *Render_GetCamera(RENDER_STAGE_BACKGROUND);
    shaken.origin = (VEC2) { 5.0f, -3.0f };
    Render_SetCamera(RENDER_STAGE_BACKGROUND, &shaken);
    M_Run(1);
    const RENDER_CAMERA *const camera =
        Render_GetCamera(RENDER_STAGE_BACKGROUND);
    CHECK(camera->origin.x == 5.0f && camera->origin.y == -3.0f);
    M_Teardown();
}

TEST(background_camera_updates_preserve_the_primary_camera)
{
    const M_INSTR script[] = {
        { 0, STAGE_OP_POS, 3, { { .f = 9 }, { .f = 11 }, { .f = -500 } } },
        { 0, STAGE_OP_STOP, 0, {} },
    };
    M_Setup("camera-owner", script, 2);
    const RENDER_CAMERA primary = *Render_GetCamera(RENDER_STAGE_PLAY_AREA);
    M_Run(1);
    CHECK(
        memcmp(
            &primary, Render_GetCamera(RENDER_STAGE_PLAY_AREA), sizeof(primary))
        == 0);
    const RENDER_CAMERA *const background =
        Render_GetCamera(RENDER_STAGE_BACKGROUND);
    CHECK(background->position.x == 9 && background->position.z == -500);
    CHECK(background->viewport.x == 13 && background->viewport.width == 422);
    M_Teardown();
}

TEST(parse_failure_preserves_the_current_stage_and_its_callbacks)
{
    M_Setup("load-failure-preserve", m_Stop, 1);
    const STAGE *const before = g_Stage;
    const ANM_FILE *const file = Anm_GetFile(4);
    CHECK(!Result_Ignore(Stage_Load(7)));
    CHECK(g_Stage == before && Anm_GetFile(4) == file);
    M_Run(1);
    CHECK_EQ_INT(g_Stage->frames, 1);
    M_Teardown();
}

TEST(same_parity_retry_replaces_the_owner_without_leaving_old_callbacks)
{
    M_Setup("retry", m_Stop, 1);
    M_Run(5);
    CHECK(Result_Log(Stage_Load(1), LOG_LEVEL_ERROR));
    M_Register();
    M_Run(1);
    CHECK_EQ_INT(g_Stage->frames, 1);
    CHECK_EQ_INT(g_Stage->data.slot, 4);
    M_Teardown();
}

static void M_SetupMesh(const char *const name, const int32_t mode)
{
    const M_INSTR script[] = {
        { 0, STAGE_OP_MESH, 1, { { .i = mode } } },
        { 0, STAGE_OP_STOP, 0, {} },
    };
    M_STD std;
    M_BuildStd(&std, script, 2);
    CHECK(Result_Log(M_SetupWith(name, &std), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Anm_Load(0, "stage.anm"), LOG_LEVEL_ERROR));
    M_Register();
    // Any seed: the test counts draws, not their values.
    Random_Seed(123);
    Random_SeedEffects(123);
}

TEST(wave_mesh_keeps_its_edges_and_publishes_displaced_vertices_on_draw)
{
    M_SetupMesh("mesh-wave", 1);
    M_Run(1);
    const STAGE_MESH *const mesh = &g_Stage->mesh;
    CHECK_EQ_INT(mesh->grid.rows, 17);
    CHECK_EQ_INT(mesh->grid.columns, 25);
    CHECK(
        mesh->grid.vertices[0].pos.x == 32
        && mesh->grid.vertices[0].pos.y == 16);
    CHECK(
        mesh->grid.vertices[25].pos.x == 56
        && mesh->grid.vertices[25].pos.y == 16);
    CHECK(
        mesh->grid.vertices[1].pos.y > 34 && mesh->grid.vertices[1].pos.y < 35);
    const ANM_VM *const vm = Anm_Find(mesh->grid.ids[0]);
    CHECK(vm != nullptr && vm->on_draw != nullptr);
    CHECK(vm->strip[3].color == COLOR_WHITE);
    CHECK(mesh->grid.vertices[26].color == COLOR_ARGB(0xc0, 0xff, 0xff, 0xff));
    Anm_UpdatePrimary();
    Gfx_BeginTick((GFX_COLOR) {});
    Anm_DrawLayer(27, Render_GetDraw());
    Gfx_EndTick();
    CHECK(vm->strip[3].color == COLOR_ARGB(0xc0, 0xff, 0xff, 0xff));
    CHECK(vm->strip[3].pos.x == mesh->grid.vertices[26].pos.x);
    CHECK(vm->strip[3].pos.y == mesh->grid.vertices[26].pos.y);
    CHECK_EQ_INT(g_EffectRandom->generated, 0);
    M_Teardown();
}

TEST(
    radial_mesh_shrinks_to_its_minimum_and_consumes_one_random_value_per_update)
{
    M_SetupMesh("mesh-radial", 2);
    M_Run(1);
    CHECK(g_Stage->mesh.radius == 190);
    // The game draws the radial mesh's step from the gameplay RNG.
    CHECK_EQ_INT(g_Random->generated, 2);
    CHECK_EQ_INT(g_EffectRandom->generated, 0);
    CHECK_EQ_INT(g_Stage->mesh.grid.columns, 17);
    CHECK(g_Stage->mesh.grid.vertices[0].color >> 24 == 0);
    CHECK(g_Stage->mesh.grid.vertices[8 * 17 + 8].color >> 24 == 0x60);
    M_Run(45);
    CHECK(g_Stage->mesh.radius == 112);
    CHECK_EQ_INT(g_Random->generated, 92);
    M_Teardown();
}

TEST(mesh_rows_survive_pool_spill_and_are_detached_before_owner_cleanup)
{
    M_SetupMesh("mesh-lifetime", 1);
    for (int32_t i = 0; i < ANM_POOL_SIZE; i++) {
        Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, 0, 81, 27);
    }
    M_Run(1);
    const ANM_ID first = g_Stage->mesh.grid.ids[0];
    const ANM_VM *const vm = Anm_Find(first);
    CHECK(vm != nullptr && vm->strip != nullptr && vm->on_draw != nullptr);
    Stage_Remove();
    CHECK(Anm_Find(first)->on_draw == nullptr);
    Anm_UpdatePrimary();
    CHECK(Anm_Find(first) == nullptr);
    M_Teardown();
}

static void M_CountStd(void *const user, const char *const name)
{
    int32_t *const count = user;
    if (strstr(name, ".std") != nullptr) {
        printf("STD inventory: %s\n", name);
        (*count)++;
    }
}

TEST(retail_std_inventory_is_covered_by_the_seven_stage_cases)
{
    CHECK(Result_Log(Th11Data_MountRetail(), LOG_LEVEL_ERROR));
    int32_t count = 0;
    Vfs_List(Host_GetFiles(), "", M_CountStd, &count);
    CHECK_EQ_INT(count, 7);
    Th11Data_Unmount();
}

static void M_RunRetail(const int32_t number)
{
    CHECK(Result_Log(Th11Data_MountRetail(), LOG_LEVEL_ERROR));
    GfxRecorder_Start();
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    Render_Reset();
    GameTime_Resume();
    CHECK(Result_Log(Anm_Load(0, "text.anm"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Stage_Load(number), LOG_LEVEL_ERROR));
    M_Register();
    printf(
        "stage%02d.std: %s, %d objects, %d VMs, %d instances, %d "
        "instructions\n",
        number, g_Stage->data.anm_path, g_Stage->data.object_count,
        g_Stage->data.sprite_count, g_Stage->data.instance_count,
        g_Stage->data.script_count);
    for (int32_t frame = 0; frame < 60; frame++) {
        Chain_RunCalc();
        if (frame == 0 || frame == 59) {
            Gfx_BeginTick((GFX_COLOR) {});
            Chain_RunDraw();
            Gfx_EndTick();
        }
    }
    CHECK_EQ_INT(g_Stage->frames, 60);
    Stage_Remove();
    Chain_Shutdown();
    Render_Shutdown();
    Anm_Shutdown();
    Th11Data_Unmount();
    GfxRecorder_Stop();
}

TEST(retail_stage_one_loads_and_runs)
{
    M_RunRetail(1);
}

TEST(retail_stage_two_loads_and_runs)
{
    M_RunRetail(2);
}

TEST(retail_stage_three_loads_and_runs)
{
    M_RunRetail(3);
}

TEST(retail_stage_four_loads_and_runs)
{
    M_RunRetail(4);
}

TEST(retail_stage_five_loads_and_runs)
{
    M_RunRetail(5);
}

TEST(retail_stage_six_loads_and_runs)
{
    M_RunRetail(6);
}

TEST(retail_extra_stage_loads_and_runs)
{
    M_RunRetail(7);
}

static CHAIN_STATUS M_DrawProbe(void *const arg)
{
    ANM_VM *const vm = arg;
    Render_Select(RENDER_STAGE_SCREEN);
    const ANM_DRAW draw = Anm_GetScreenDraw();
    Anm_DrawSprite(vm, &draw);
    return CHAIN_CONTINUE;
}

TEST(hidden_backgrounds_restore_depth_state_before_the_next_draw_priority)
{
    M_Setup("hidden-depth-tail", m_Stop, 1);
    ANM_VM vm = {};
    Anm_StartScript(&vm, 4, 0);
    CHAIN_ELEM probe;
    Chain_InitElem(&probe, M_DrawProbe, &vm);
    CHECK(Result_Log(Chain_AddDraw(&probe, 3), LOG_LEVEL_ERROR));
    Stage_HideObjects(true);
    M_RunFrames(1);
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    CHECK(!GfxRecorder_Quad(0)->state.depth_write);
    Anm_InitVm(&vm);
    M_Teardown();
}

TEST(visible_backgrounds_enable_depth_writes_again_each_frame)
{
    const M_INSTR script[] = {
        { 0, STAGE_OP_DIR, 3, { { .f = 0 }, { .f = 0 }, { .f = 1 } } },
        { 0, STAGE_OP_STOP, 0, {} },
    };
    M_Setup("depth-every-frame", script, 2);
    M_RunFrames(2);
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    CHECK(GfxRecorder_Quad(0)->state.depth_write);
    M_Teardown();
}

static void M_RemoveFixtureAnimation(void)
{
    char *const path = Str_Format("%s/stage.anm", m_Directory);
    CHECK(Result_Ignore(File_Remove(path)));
    Mem_Free(path);
}

TEST(failed_alternate_slot_animation_loading_preserves_the_unaffected_owner)
{
    M_Setup("alternate-anm-failure", m_Stop, 1);
    const STAGE *const before = g_Stage;
    M_RemoveFixtureAnimation();
    CHECK(!Result_Ignore(Stage_Load(2)));
    CHECK(g_Stage == before && Anm_GetFile(4) != nullptr);
    CHECK(Anm_GetFile(3) == nullptr);
    M_Run(1);
    CHECK_EQ_INT(g_Stage->frames, 1);
    M_Teardown();
}

TEST(failed_same_slot_animation_loading_retires_old_callbacks_and_storage)
{
    M_Setup("same-anm-failure", m_Stop, 1);
    M_RemoveFixtureAnimation();
    CHECK(!Result_Ignore(Stage_Load(1)));
    CHECK(Anm_GetFile(4) == nullptr);
    CHECK(!Result_Ignore(Stage_Register()));
    CHECK_EQ_INT(Chain_RunCalc(), CHAIN_RUN_QUIT);
    Stage_Remove();
    M_Teardown();
}

TEST(stage_camera_snapshots_keep_viewports_and_fractional_fog_channels)
{
    M_Setup("camera-snapshot", m_Stop, 1);
    RENDER_CAMERA background = *Render_GetCamera(RENDER_STAGE_BACKGROUND);
    background.viewport = (VIEWPORT) { 32, 16, 384, 448, 0, 1 };
    background.fog_channels[0] = 3.5f;
    background.fog_channels[1] = 4.25f;
    background.fog_channels[2] = 5.75f;
    background.fog_color = COLOR_ARGB(255, 5, 4, 3);
    Render_SetCamera(RENDER_STAGE_BACKGROUND, &background);
    CHECK(Result_Log(Stage_Load(2), LOG_LEVEL_ERROR));
    M_Register();
    background.viewport.width = 640;
    background.fog_channels[0] = 255;
    Render_SetCamera(RENDER_STAGE_BACKGROUND, &background);
    Stage_Step();
    CHECK(g_Stage->camera.viewport.width == 384);
    const RENDER_CAMERA *const published =
        Render_GetCamera(RENDER_STAGE_BACKGROUND);
    CHECK(published->viewport.x == 32 && published->viewport.width == 384);
    CHECK(published->fog_channels[0] == 3.5f);
    CHECK(published->fog_channels[1] == 4.25f);
    CHECK(published->fog_channels[2] == 5.75f);
    CHECK_EQ_INT(published->fog_color, COLOR_ARGB(255, 5, 4, 3));
    M_Teardown();
}

TEST(failed_retry_does_not_publish_a_faded_stage_as_current)
{
    M_Setup("failed-retry-with-faded", m_Stop, 1);
    CHECK(Result_Log(Stage_Load(2), LOG_LEVEL_ERROR));
    M_Register();
    CHECK(Result_Log(Stage_Load(1), LOG_LEVEL_ERROR));
    M_Register();
    M_RemoveFixtureAnimation();
    CHECK(!Result_Ignore(Stage_Load(1)));
    CHECK_EQ_INT(g_Stage->data.sprite_count, 0);
    CHECK(Anm_GetFile(4) == nullptr);
    CHECK(Anm_GetFile(3) != nullptr);
    CHECK(!Result_Ignore(Stage_Register()));
    M_Teardown();
}
