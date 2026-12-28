#include "tests/chain_probe.h"
#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th095/th095_anm_builder.h"
#include "tests/th095/th095_data.h"
#include "th095/anm.h"
#include "th095/game_time.h"
#include "th095/render.h"
#include "th095/stage.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/gfx.h"
#include "core/math/common.h"
#include "stg/chain.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define M_OBJECT_OFFSET 0x200
#define M_INSTANCES_OFFSET 0x300
#define M_SCRIPT_OFFSET 0x400

static const TH095_DATA_FILE m_Version = { "th095_0102a.ver", "0102a" };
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

// Builds world01.std: object 0 on layer 3 with a quad at script 0 and one
// at script 1, placed once at the origin, and the script.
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

static uint32_t M_FloatBits(const float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

// Writes stage.anm: script 0 shows sprite 0 and holds, script 1 ends at
// once, as do the scripts up to 0x24; the photo area's masks, 0x25 to
// 0x27, show sprite 0 over the whole play area and hold.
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
    for (int32_t id = 1; id < 0x25; id++) {
        const int32_t ended = AnmBuilder_BeginScript(anm, id);
        AnmBuilder_End(anm, ended);
    }
    const uint32_t pos[3] = { M_FloatBits(320.0f), M_FloatBits(240.0f), 0 };
    const uint32_t scale[2] = { M_FloatBits(20.0f), M_FloatBits(20.0f) };
    for (int32_t id = 0x25; id <= 0x27; id++) {
        const int32_t mask = AnmBuilder_BeginScript(anm, id);
        AnmBuilder_Instr(anm, mask, 3, 0, 0, args, 1);
        AnmBuilder_Instr(anm, mask, 48, 0, 0, pos, 3);
        AnmBuilder_Instr(anm, mask, 50, 0, 0, scale, 2);
        AnmBuilder_Instr(anm, mask, 63, 0, 0, args, 0);
        AnmBuilder_End(anm, mask);
    }
    AnmBuilder_WriteFile(&builder, m_Directory, "stage.anm");
}

// Writes std as world 1 and loads it.
static RESULT M_SetupWith(const char *const case_name, const M_STD *const std)
{
    m_Directory = TestDir_Prepare(case_name);
    Th095Data_WriteArchive(m_Directory, &m_Version, 1);
    Th095Data_WriteFile(m_Directory, "world01.std", std->bytes, std->size);
    M_WriteAnm();
    GfxRecorder_Start();
    CHECK(Result_Log(Th095Data_Mount(m_Directory), LOG_LEVEL_ERROR));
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
    Th095Data_Unmount();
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
    CHECK_EQ_INT(g_Stage->data.object_count, 1);
    CHECK_EQ_INT(g_Stage->data.objects[0].layer, 3);
    CHECK_EQ_INT(g_Stage->data.objects[0].quad_count, 2);
    CHECK(g_Stage->data.objects[0].size.x == 100.0f);
    CHECK_EQ_INT(g_Stage->data.instance_count, 1);
    CHECK_EQ_INT(g_Stage->data.script_count, 2);
    CHECK_EQ_INT(g_Stage->data.script[1].args[0].i, 0);
    CHECK(g_Stage->camera.position.z == -600.0f);
    CHECK(g_Stage->camera.direction.y == 300.0f);
    CHECK(g_Stage->camera.fov == MATH_PI_RATIO(1, 6));
    M_Teardown();
    CHECK(g_Stage == nullptr);
}

TEST(registering_starts_the_quads_and_adds_the_elements)
{
    M_Setup("register", m_Stop, 1);
    CHECK_EQ_INT(g_Stage->data.objects[0].quads[1].sprite, 1);
    CHECK(g_Stage->data.sprites[0].sprite_data != nullptr);
    CHECK_EQ_INT(ChainProbe_GetCalc()->next->priority, 10);
    CHECK_EQ_INT(ChainProbe_GetDraw()->next->priority, 4);
    CHECK_EQ_INT(ChainProbe_GetDraw()->next->next->priority, 6);
    CHECK(ChainProbe_GetDraw()->next->next->next == nullptr);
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
    CHECK(g_Stage == nullptr);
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

TEST(a_world_past_the_last_fails_the_load)
{
    M_STD std;
    M_BuildStd(&std, m_Stop, 1);
    CHECK(Result_Log(M_SetupWith("world", &std), LOG_LEVEL_ERROR));
    CHECK(!Result_Ignore(Stage_Load(STAGE_WORLD_COUNT + 1)));
    CHECK(g_Stage == nullptr);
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

TEST(a_linear_move_reaches_its_goal_on_its_last_frame)
{
    // clang-format off
    const M_INSTR script[] = {
        { 0, STAGE_OP_DIR_EASE, 5, { { .i = 4 }, { .i = ANM_EASE_LINEAR }, { .f = 0.0f }, { .f = 0.0f }, { .f = 100.0f } } },
        { 0, STAGE_OP_STOP, 0, {} },
    };
    // clang-format on
    M_Setup("linear", script, 2);
    M_Run(2);
    // The move's first step comes in the update that starts it.
    CHECK(g_Stage->camera.direction.y == 150.0f);
    CHECK(g_Stage->camera.direction.z == 350.0f);
    M_Run(2);
    CHECK(g_Stage->camera.direction.z == 100.0f);
    CHECK_EQ_INT(g_Stage->moves.dir.frames, 0);
    M_Teardown();
}

TEST(an_ease_out_bends_the_time_of_a_move)
{
    // clang-format off
    const M_INSTR script[] = {
        { 0, STAGE_OP_POS_EASE, 5, { { .i = 4 }, { .i = ANM_EASE_OUT2 }, { .f = 0.0f }, { .f = 0.0f }, { .f = 400.0f } } },
        { 0, STAGE_OP_STOP, 0, {} },
    };
    // clang-format on
    M_Setup("ease_out", script, 2);
    M_Run(1);
    // 1 - (1 - 1/4)^2 of the way from -600 to 400.
    CHECK(g_Stage->camera.position.z == -162.5f);
    CHECK(Render_GetCamera(RENDER_STAGE_PLAY_AREA)->position.z == -162.5f);
    M_Teardown();
}

TEST(a_hermite_move_runs_along_its_tangents)
{
    // clang-format off
    const M_INSTR script[] = {
        { 0, STAGE_OP_POS_HERMITE, 11, {
            { .i = 2 }, { .i = ANM_EASE_LINEAR },
            { .f = 0.0f }, { .f = 0.0f }, { .f = 0.0f },
            { .f = 0.0f }, { .f = 100.0f }, { .f = 0.0f },
            { .f = 0.0f }, { .f = 800.0f }, { .f = 0.0f },
        } },
        { 0, STAGE_OP_STOP, 0, {} },
    };
    // clang-format on
    M_Setup("hermite", script, 2);
    M_Run(1);
    // Half of each end, and -1/8 of the end tangent.
    CHECK(g_Stage->camera.position.y == -50.0f);
    CHECK(g_Stage->camera.position.z == -300.0f);
    M_Run(1);
    CHECK(g_Stage->camera.position.y == 100.0f);
    M_Teardown();
}

TEST(a_fog_ease_blends_the_color_a_byte_at_a_time)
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
        { 0, STAGE_OP_MOTION, 1, { { .i = STAGE_MOTION_SWAY } } },
        { 0, STAGE_OP_STOP, 0, {} },
    };
    // clang-format on
    M_Setup("sway", script, 2);
    M_Run(1);
    CHECK(fabsf(g_Stage->camera.eye_offset.x) < 0.001f);
    M_Run(120);
    CHECK(fabsf(g_Stage->camera.eye_offset.x + 40.0f) < 0.01f);
    CHECK_EQ_INT(g_Stage->motion.time.current, 121);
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

TEST(the_draw_clears_the_depth_and_draws_the_quads_in_view)
{
    // clang-format off
    const M_INSTR script[] = {
        { 0, STAGE_OP_FOG, 3, { { .u = COLOR_ARGB(0xff, 0x40, 0x50, 0x60) }, { .f = 100.0f }, { .f = 900.0f } } },
        { 0, STAGE_OP_STOP, 0, {} },
    };
    // clang-format on
    M_Setup("draw", script, 2);
    ANM_VM *const vm = (ANM_VM *)&g_Stage->data.sprites[0];
    vm->draw_mode = ANM_DRAW_MODE_WORLD;
    M_Run(1);
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_ClearCount(), 1);
    CHECK_EQ_INT(GfxRecorder_LastClear()->flags, GFX_CLEAR_DEPTH);
    // Quad 1's script ended, so only quad 0 draws, in the stage's fog.
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    CHECK(GfxRecorder_Quad(0)->view.fog.enabled);
    CHECK(GfxRecorder_Quad(0)->view.fog.end == 900.0f);
    M_Teardown();
}

TEST(an_object_behind_the_eye_does_not_draw)
{
    // clang-format off
    const M_INSTR script[] = {
        { 0, STAGE_OP_POS, 3, { { .f = 0.0f }, { .f = 0.0f }, { .f = 800.0f } } },
        { 0, STAGE_OP_STOP, 0, {} },
    };
    // clang-format on
    M_Setup("behind", script, 2);
    M_Run(1);
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 0);
    M_Teardown();
}

// Updates the manager's list and returns the VM that runs script of the
// stage's ANM file, or nullptr.
static const ANM_VM *M_FindScript(const int32_t script)
{
    Anm_Update();
    for (int32_t layer = 0; layer < ANM_LAYER_COUNT; layer++) {
        const ANM_VM *vm = Anm_GetLayer(layer);
        for (; vm != nullptr; vm = vm->next_in_layer) {
            if (vm->file == STAGE_ANM_SLOT && vm->script_index == script) {
                return vm;
            }
        }
    }
    return nullptr;
}

static int32_t M_DrawQuads(void)
{
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    return GfxRecorder_QuadCount();
}

TEST(a_spell_background_hides_the_objects_after_60_draws)
{
    // clang-format off
    const M_INSTR script[] = {
        { 0, STAGE_OP_FOG, 3, { { .u = COLOR_ARGB(0xff, 0x40, 0x50, 0x60) }, { .f = 100.0f }, { .f = 900.0f } } },
        { 0, STAGE_OP_STOP, 0, {} },
    };
    // clang-format on
    M_Setup("spell", script, 2);
    ANM_VM *const vm = (ANM_VM *)&g_Stage->data.sprites[0];
    vm->draw_mode = ANM_DRAW_MODE_WORLD;
    M_Run(1);
    Stage_StartSpellBackground(STAGE_ANM_SLOT, (VEC3) { 224.0f, 16.0f, 0.0f });
    const ANM_VM *const base = M_FindScript(0);
    CHECK(base != nullptr && base->pos_offset.x == 224.0f);
    for (int32_t i = 1; i < 60; i++) {
        CHECK_EQ_INT(M_DrawQuads(), 1);
    }
    CHECK_EQ_INT(M_DrawQuads(), 0);
    CHECK_EQ_INT(M_DrawQuads(), 0);
    Stage_StopSpellBackground();
    CHECK(M_FindScript(0) == nullptr);
    CHECK_EQ_INT(M_DrawQuads(), 1);
    M_Teardown();
}

// The test's overlay, script 1, ends at once: the base shows the
// interrupt.
TEST(an_interrupt_reaches_the_spell_background)
{
    // clang-format off
    const M_INSTR script[] = {
        { 0, STAGE_OP_STOP, 0, {} },
    };
    // clang-format on
    M_Setup("spell_interrupt", script, 1);
    Stage_StartSpellBackground(STAGE_ANM_SLOT, (VEC3) {});
    const ANM_VM *const base = M_FindScript(0);
    CHECK(base != nullptr);
    Stage_InterruptSpellBackground(2);
    CHECK_EQ_INT(base->pending_interrupt, 2);
    Stage_StopSpellBackground();
    Stage_InterruptSpellBackground(3);
    M_Teardown();
}

// A photo transition runs the background's scripts at once: the base
// takes the interrupt in the call.
TEST(a_photo_transition_runs_the_spell_background_at_once)
{
    // clang-format off
    const M_INSTR script[] = {
        { 0, STAGE_OP_STOP, 0, {} },
    };
    // clang-format on
    M_Setup("photo_transition", script, 1);
    Stage_StartSpellBackground(STAGE_ANM_SLOT, (VEC3) {});
    const ANM_VM *const base = M_FindScript(0);
    CHECK(base != nullptr);
    CHECK(!Anm_IsPhotoTransition());
    Stage_SetPhotoTransition(true);
    CHECK(Anm_IsPhotoTransition());
    CHECK_EQ_INT(base->pending_interrupt, 0);
    Stage_SetPhotoTransition(false);
    CHECK(!Anm_IsPhotoTransition());
    Stage_StopSpellBackground();
    Stage_SetPhotoTransition(true);
    M_Teardown();
}

// The photo color scales the object's colors; the masks draw in the four
// bands around the photo area, for that draw only.
TEST(the_photo_area_dims_the_play_area_around_it)
{
    // clang-format off
    const M_INSTR script[] = {
        { 0, STAGE_OP_FOG, 3, { { .u = COLOR_ARGB(0xff, 0x40, 0x50, 0x60) }, { .f = 100.0f }, { .f = 900.0f } } },
        { 0, STAGE_OP_STOP, 0, {} },
    };
    // clang-format on
    M_Setup("photo", script, 2);
    ANM_VM *const vm = (ANM_VM *)&g_Stage->data.sprites[0];
    vm->draw_mode = ANM_DRAW_MODE_WORLD;
    M_Run(1);
    const VEC3 pos = { 0.0f, 224.0f, 0.0f };
    const VEC3 size = { 96.0f, 72.0f, 0.0f };
    Stage_SetPhotoArea(STAGE_ANM_SLOT, pos, size);
    Stage_SetPhotoColor(COLOR_ARGB(0x60, 0x40, 0x40, 0x40));
    CHECK_EQ_INT(M_DrawQuads(), 1 + 3 * 4);
    CHECK_EQ_INT(GfxRecorder_Quad(0)->vertices[0].color.alpha, 0xbf);
    const GFX_RECORDED_QUAD *const left = GfxRecorder_Quad(1 + 3 * 2);
    // The photo area spans x 272 to 368 and y 204 to 276 on the screen.
    CHECK(left->view.scissor_x == 128.0f && left->view.scissor_y == 204.0f);
    CHECK(left->view.scissor_width == 144.0f);
    CHECK(left->view.scissor_height == 72.0f);
    M_Run(1);
    CHECK_EQ_INT(M_DrawQuads(), 1);
    CHECK_EQ_INT(GfxRecorder_Quad(0)->vertices[0].color.alpha, 0xff);
    M_Teardown();
}

TEST(a_photo_area_a_hair_left_of_a_pixel_edge_starts_on_it)
{
    // clang-format off
    const M_INSTR script[] = {
        { 0, STAGE_OP_STOP, 0, {} },
    };
    // clang-format on
    M_Setup("photo_edge", script, 1);
    M_Run(1);
    const VEC3 pos = { -1e-6f, 224.0f, 0.0f };
    const VEC3 size = { 256.0f, 192.0f, 0.0f };
    Stage_SetPhotoArea(STAGE_ANM_SLOT, pos, size);
    // The left band's quads come before the right band's three.
    const int32_t quads = M_DrawQuads();
    const GFX_RECORDED_QUAD *const left = GfxRecorder_Quad(quads - 2 * 3);
    CHECK(left->view.scissor_x == 128.0f);
    CHECK(left->view.scissor_width == 64.0f);
    M_Teardown();
}

TEST(every_world_of_the_retail_data_loads_and_runs)
{
    const char *const dir = getenv("TH095_DATA");
    if (dir == nullptr || dir[0] == '\0') {
        TEST_SKIP("TH095_DATA names no folder of th095 1.02a");
    }
    GfxRecorder_Start();
    CHECK(Result_Log(Th095Data_Mount(dir), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    Render_Reset();
    for (int32_t world = 1; world <= STAGE_WORLD_COUNT; world++) {
        CHECK(Result_Log(Stage_Load(world), LOG_LEVEL_ERROR));
        CHECK(Result_Log(Stage_Register(), LOG_LEVEL_ERROR));
        M_Run(60);
        Stage_Remove();
    }
    Chain_Shutdown();
    Anm_Shutdown();
    Th095Data_Unmount();
    GfxRecorder_Stop();
}
