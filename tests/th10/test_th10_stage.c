#include "tests/chain_probe.h"
#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th10/th10_anm_builder.h"
#include "tests/th10/th10_data.h"
#include "th10/anm.h"
#include "th10/data.h"
#include "th10/game_time.h"
#include "th10/render.h"
#include "th10/stage.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/gfx.h"
#include "core/host/null.h"
#include "stg/chain.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define M_OBJECT_OFFSET 0x200
#define M_INSTANCES_OFFSET 0x300
#define M_SCRIPT_OFFSET 0x400

static const TH10_DATA_FILE m_Version = { "th10_0100a.ver", "0100a" };
static char *m_Directory;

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
    const int32_t shown = AnmBuilder_BeginScript(anm, 0);
    AnmBuilder_Instr(anm, shown, 3, 0, 0, args, 1);
    AnmBuilder_Instr(anm, shown, 63, 0, 0, args, 0);
    AnmBuilder_End(anm, shown);
    const int32_t ended = AnmBuilder_BeginScript(anm, 1);
    AnmBuilder_End(anm, ended);
    AnmBuilder_WriteFile(&builder, m_Directory, "stage.anm");
}

// Writes std as stage 1 and stage 2, then loads stage 1.
static RESULT M_SetupWith(const char *const case_name, const M_STD *const std)
{
    m_Directory = TestDir_Prepare(case_name);
    Th10Data_WriteArchive(m_Directory, &m_Version, 1);
    Th10Data_WriteFile(m_Directory, "stage01.std", std->bytes, std->size);
    Th10Data_WriteFile(m_Directory, "stage02.std", std->bytes, std->size);
    M_WriteAnm();
    GfxRecorder_Start();
    CHECK(Result_Log(Th10Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    Render_Reset();
    return Stage_Load(1);
}

static void M_Setup(
    const char *const case_name, const M_INSTR *const script,
    const int32_t count)
{
    M_STD std;
    M_BuildStd(&std, script, count);
    CHECK(Result_Log(M_SetupWith(case_name, &std), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Stage_Register(), LOG_LEVEL_ERROR));
}

static void M_Teardown(void)
{
    Stage_Remove();
    Chain_Shutdown();
    Anm_Shutdown();
    Th10Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

static void M_Run(const int32_t updates)
{
    for (int32_t i = 0; i < updates; i++) {
        Chain_RunCalc();
    }
}

static const M_INSTR m_Stop[] = {
    { 0, STAGE_OP_STOP, 0, {} },
};

TEST(loading_reads_the_objects_the_instances_and_the_script)
{
    // clang-format off
    const M_INSTR script[] = {
        { 0, STAGE_OP_FOV, 1, { { .f = 0.5f } } },
        { 5, STAGE_OP_JUMP, 2, { { .i = 0 }, { .i = 3 } } },
    };
    // clang-format on
    M_Setup("load", script, 2);
    CHECK_EQ_INT(g_Stage->data.slot, 5);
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
    CHECK_EQ_INT(ChainProbe_GetCalc()->next->priority, 12);
    CHECK_EQ_INT(ChainProbe_GetDraw()->next->priority, 7);
    CHECK_EQ_INT(ChainProbe_GetDraw()->next->next->priority, 10);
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
    M_Run(1);
    CHECK(g_Stage->camera.scroll_step.y == 0.0f);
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
    CHECK(Render_GetCamera(RENDER_STAGE_PLAY_AREA)->fog_far == 300.0f);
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
    CHECK(fabsf(g_Stage->camera.eye_offset.x - 100.0f) < 0.01f);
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
    ANM_VM *const vm = (ANM_VM *)&g_Stage->data.sprites[0];
    vm->draw_mode = ANM_DRAW_MODE_WORLD;
    M_Run(1);
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_ClearCount(), 2);
    CHECK_EQ_INT(GfxRecorder_LastClear()->flags, GFX_CLEAR_COLOR);
    // Quad 1's script ended, so only quad 0 draws, in the stage's fog.
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    CHECK(GfxRecorder_Quad(0)->view.fog.enabled);
    CHECK(GfxRecorder_Quad(0)->view.fog.end == 900.0f);
    M_Teardown();
}

// A screen shake moves the sprites of the play area by its offset, from
// the stage's draw on (0x00402850).
TEST(the_draws_move_the_play_area_sprites_by_the_shake)
{
    // clang-format off
    const M_INSTR script[] = {
        { 0, STAGE_OP_STOP, 0, {} },
    };
    // clang-format on
    M_Setup("shake", script, 1);
    M_Run(1);
    Render_SetShake((VEC2) { -6.0f, 4.0f });
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    const RENDER_CAMERA *const camera =
        Render_GetCamera(RENDER_STAGE_PLAY_AREA);
    CHECK(camera->origin.x == -6.0f);
    CHECK(camera->origin.y == 4.0f);
    M_Teardown();
}

TEST(a_quad_sits_at_its_place_plus_the_script_position)
{
    // clang-format off
    const M_INSTR script[] = {
        { 0, STAGE_OP_DIR, 3, { { .f = 0.0f }, { .f = 0.0f }, { .f = 1.0f } } },
        { 0, STAGE_OP_STOP, 0, {} },
    };
    // clang-format on
    M_Setup("place", script, 2);
    ANM_VM *const vm = (ANM_VM *)&g_Stage->data.sprites[0];
    vm->draw_mode = ANM_DRAW_MODE_WORLD;
    g_Stage->data.objects[0].quads[0].pos = (VEC3) { 10.0f, 20.0f, 30.0f };
    M_Run(1);
    // As a script's eased move leaves it.
    vm->pos = (VEC3) { 5.0f, 6.0f, 7.0f };
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    // The original writes the place into the offset and keeps the
    // script's position, which moves the quad from there.
    CHECK(vm->pos_offset.x == 10.0f && vm->pos_offset.z == 30.0f);
    CHECK(vm->pos.x == 5.0f && vm->pos.z == 7.0f);
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    CHECK(GfxRecorder_Quad(0)->has_world);
    CHECK(GfxRecorder_Quad(0)->world.m[3][0] == 15.0f);
    CHECK(GfxRecorder_Quad(0)->world.m[3][2] == 37.0f);
    M_Teardown();
}

// Loads and registers stage 1, then stage 2, and starts the fade from one
// to the other.
static void M_SetupFade(const char *const case_name)
{
    M_Setup(case_name, m_Stop, 1);
    CHECK(Result_Log(Stage_Load(2), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Stage_Register(), LOG_LEVEL_ERROR));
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
    ANM_VM *const vm = (ANM_VM *)&g_Stage->data.sprites[0];
    vm->draw_mode = ANM_DRAW_MODE_WORLD;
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
    CHECK_EQ_INT(g_Stage->data.slot, 4);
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
    CHECK(Anm_GetFile(5) != nullptr);
    M_RunFrames(1);
    Stage_FreeFaded();
    CHECK(Anm_GetFile(5) == nullptr);
    CHECK(Anm_GetFile(4) != nullptr);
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

TEST(every_retail_stage_loads_and_runs)
{
    const char *const dir = getenv("TH10_DATA");
    if (dir == nullptr || dir[0] == '\0') {
        TEST_SKIP("TH10_DATA names no folder of th10 1.00a");
    }
    GfxRecorder_Start();
    CHECK(Result_Log(NullHost_OpenFiles(dir, nullptr), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Data_Mount(), LOG_LEVEL_ERROR));
    for (int32_t stage = 1; stage < STAGE_COUNT; stage++) {
        Chain_Init();
        Anm_Init(&g_HeapAllocator);
        Render_Reset();
        GameTime_Resume();
        CHECK(Result_Log(Stage_Load(stage), LOG_LEVEL_ERROR));
        CHECK(Result_Log(Stage_Register(), LOG_LEVEL_ERROR));
        printf(
            "stage %d: %d objects, %d quads, %d instances, %d instructions\n",
            stage, g_Stage->data.object_count, g_Stage->data.sprite_count,
            g_Stage->data.instance_count, g_Stage->data.script_count);
        for (int32_t frame = 0; frame < 600; frame++) {
            Chain_RunCalc();
            if (frame % 60 == 0) {
                Gfx_BeginTick((GFX_COLOR) {});
                Chain_RunDraw();
                Gfx_EndTick();
            }
        }
        Stage_Remove();
        Chain_Shutdown();
        Anm_Shutdown();
    }
    GfxRecorder_Stop();
    NullHost_CloseFiles();
}
