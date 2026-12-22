#include "tests/chain_probe.h"
#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th09/th09_anm_builder.h"
#include "tests/th09/th09_data.h"
#include "th09/anm.h"
#include "th09/game_time.h"
#include "th09/playfield.h"
#include "th09/session.h"
#include "th09/stage.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/math/mat4.h"
#include "core/math/vec.h"
#include "stg/chain.h"
#include "stg/sse.h"

#include <string.h>

#define M_HEADER_SIZE 0x490
#define M_MAX_INSTRS 16
#define M_SPRITE_POS ((VEC3) { 5.0f, 3.0f, 0.0f })

static char *m_Directory;

static float M_Bits(const int32_t value)
{
    float f = 0.0f;
    memcpy(&f, &value, 4);
    return f;
}

static void M_PutI16(uint8_t *const at, const int16_t value)
{
    memcpy(at, &value, 2);
}

static void M_PutVec3(uint8_t *const at, const VEC3 value)
{
    memcpy(at, &value, 12);
}

// A quad of the test object: a sprite pos, width wide, or a line from
// pos to end. Script 0 shows sprite 0; script 1 also projects it by hand.
typedef struct {
    STAGE_QUAD_TYPE type;
    int16_t script;
    VEC3 pos;
    VEC3 end;
    float width;
} M_QUAD;

// Writes at object an object on layer 0 of the quads given and returns
// its size.
static int32_t M_WriteObject(
    uint8_t *const object, const M_QUAD *const quads, const int32_t count)
{
    uint8_t *at = object + 0x1c;
    for (int32_t i = 0; i < count; i++) {
        const M_QUAD *const quad = &quads[i];
        const bool line = quad->type == STAGE_QUAD_LINE;
        M_PutI16(at, (int16_t)quad->type);
        M_PutI16(at + 2, line ? 36 : 28);
        M_PutI16(at + 4, quad->script);
        M_PutVec3(at + 8, quad->pos);
        if (line) {
            M_PutVec3(at + 20, quad->end);
        }
        memcpy(at + (line ? 32 : 20), &quad->width, 4);
        at += line ? 36 : 28;
    }
    M_PutI16(at, -1);
    M_PutI16(at + 2, 4);
    return (int32_t)(at + 4 - object);
}

// Writes world01.std, stage 0's, with the instructions given and, with
// quads, one object of them placed at the origin. Writes world01.anm
// with the two scripts that M_QUAD names.
static void M_WriteWorld(
    const STAGE_INSTR *const script, const int32_t count,
    const M_QUAD *const quads, const int32_t quad_count)
{
    static uint8_t bytes[M_HEADER_SIZE + 0x100 + 20 * M_MAX_INSTRS];
    memset(bytes, 0, sizeof(bytes));
    int32_t instances = M_HEADER_SIZE;
    if (quad_count > 0) {
        const int32_t object = M_HEADER_SIZE + 4;
        M_PutI16(bytes, 1);
        memcpy(&bytes[M_HEADER_SIZE], &object, 4);
        instances = object + M_WriteObject(&bytes[object], quads, quad_count);
        memset(&bytes[instances + 16], 0xff, 2);
    } else {
        memset(&bytes[instances], 0xff, 2);
    }
    const int32_t instrs = instances + (quad_count > 0 ? 32 : 16);
    memcpy(&bytes[4], &instances, 4);
    memcpy(&bytes[8], &instrs, 4);
    for (int32_t i = 0; i < count; i++) {
        uint8_t *const at = &bytes[instrs + 20 * i];
        memcpy(at, &script[i].frame, 4);
        memcpy(at + 4, &script[i].opcode, 2);
        memcpy(at + 8, &script[i].args, 12);
    }
    const size_t size = (size_t)instrs + 20 * (size_t)count;
    Th09Data_WriteFile(m_Directory, "world01.std", bytes, size);
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 16, 16, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 16.0f, 16.0f);
    for (int32_t i = 0; i < 2; i++) {
        const int32_t anm_script = AnmBuilder_BeginScript(anm, i);
        AnmBuilder_Instr(anm, anm_script, 3, 0, 0, (uint32_t[]) { 0 }, 1);
        if (i == 1) {
            const uint32_t mode[] = { 2 };
            AnmBuilder_Instr(anm, anm_script, 25, 0, 0, mode, 1);
        }
        // Stops shown: the end would hide the sprite.
        AnmBuilder_Instr(anm, anm_script, 20, 0, 0, nullptr, 0);
        AnmBuilder_End(anm, anm_script);
    }
    AnmBuilder_WriteFile(&builder, m_Directory, "world01.anm");
}

// Registers both sides on a script of count instructions, with an object
// of the quads given, or none.
static void M_SetupWith(
    const char *const case_name, const STAGE_INSTR *const script,
    const int32_t count, const M_QUAD *const quads, const int32_t quad_count)
{
    Playfield_Reset();
    GfxRecorder_Start();
    GameTime_Resume();
    Session_Reset();
    m_Directory = TestDir_Prepare(case_name);
    M_WriteWorld(script, count, quads, quad_count);
    Th09Data_OpenFiles(m_Directory);
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        CHECK(Result_Log(Stage_Register(side), LOG_LEVEL_ERROR));
    }
}

static void M_Setup(
    const char *const case_name, const STAGE_INSTR *const script,
    const int32_t count)
{
    M_SetupWith(case_name, script, count, nullptr, 0);
}

static void M_Teardown(void)
{
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        Stage_Remove(side);
    }
    Chain_Shutdown();
    Anm_Shutdown();
    Th09Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

static void M_Run(const int32_t ticks)
{
    for (int32_t i = 0; i < ticks; i++) {
        CHECK_EQ_INT((int32_t)Chain_RunCalc(), (int32_t)CHAIN_RUN_CONTINUE);
    }
}

static const STAGE_INSTR m_End = { .frame = -1 };

TEST(registering_chains_the_sides_in_side_order)
{
    M_Setup("register", &m_End, 1);
    const CHAIN_ELEM *calc = ChainProbe_GetCalc()->next;
    CHECK_EQ_INT(calc->priority, 8);
    CHECK(calc->arg == &g_Stages[SIDE_P1]);
    CHECK_EQ_INT(calc->next->priority, 9);
    CHECK(calc->next->arg == &g_Stages[SIDE_P2]);
    CHECK(calc->next->next == nullptr);
    const CHAIN_ELEM *draw = ChainProbe_GetDraw()->next;
    const int16_t draws[] = { 6, 7, 8, 9 };
    const STAGE *const owners[] = {
        &g_Stages[SIDE_P1],
        &g_Stages[SIDE_P2],
        &g_Stages[SIDE_P1],
        &g_Stages[SIDE_P2],
    };
    for (int32_t i = 0; i < 4; i++) {
        CHECK_EQ_INT(draw->priority, draws[i]);
        CHECK(draw->arg == owners[i]);
        draw = draw->next;
    }
    CHECK(draw == nullptr);
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        CHECK(g_Stages[side].fog.current.near == 200.0f);
        CHECK(g_Stages[side].camera.current.eye.z == 1000.0f);
        CHECK(g_Stages[side].draw_distance == 1822500.0f);
    }
    M_Teardown();
}

TEST(each_side_runs_the_script_on_its_own_camera)
{
    const STAGE_INSTR script[] = {
        { .frame = 0, .opcode = STAGE_OP_EYE, .args = { 1.0f, 2.0f, 3.0f } },
        { .frame = 0, .opcode = STAGE_OP_WAIT },
        {
            .frame = 0,
            .opcode = STAGE_OP_LABEL,
            .args = { M_Bits(7), 0.0f, 0.0f },
        },
        { .frame = 2, .opcode = STAGE_OP_EYE, .args = { 4.0f, 5.0f, 6.0f } },
        m_End,
    };
    M_Setup("labels", script, 5);
    M_Run(3);
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        CHECK(g_Stages[side].camera.current.eye.x == 1.0f);
        CHECK_EQ_INT(g_Stages[side].script.index, 1);
    }
    Stage_JumpToLabel(SIDE_P2, 7);
    M_Run(1);
    CHECK_EQ_INT(g_Stages[SIDE_P1].script.index, 1);
    CHECK_EQ_INT(g_Stages[SIDE_P2].script.index, 3);
    M_Run(2);
    CHECK(g_Stages[SIDE_P1].camera.current.eye.x == 1.0f);
    CHECK(g_Stages[SIDE_P2].camera.current.eye.x == 4.0f);
    M_Teardown();
}

TEST(a_jump_ends_the_update_run_of_the_script)
{
    const STAGE_INSTR script[] = {
        {
            .frame = 0,
            .opcode = STAGE_OP_JUMP,
            .args = { M_Bits(2), M_Bits(5), 0.0f },
        },
        { .frame = 0, .opcode = STAGE_OP_FOV, .args = { 9.0f, 0.0f, 0.0f } },
        { .frame = 5, .opcode = STAGE_OP_FOV, .args = { 1.0f, 0.0f, 0.0f } },
        m_End,
    };
    M_Setup("jump", script, 4);
    M_Run(1);
    const STAGE *const stage = &g_Stages[SIDE_P1];
    CHECK_EQ_INT(stage->script.index, 2);
    CHECK(stage->camera.current.fov != 1.0f);
    CHECK_EQ_INT(stage->script.time.current, 6);
    M_Run(1);
    CHECK(stage->camera.current.fov == 1.0f);
    M_Teardown();
}

TEST(the_circle_shake_tilts_from_the_sine_rounded_to_a_float)
{
    const STAGE_INSTR script[] = {
        {
            .frame = 0,
            .opcode = STAGE_OP_SHAKE,
            .args = { M_Bits(STAGE_SHAKE_CIRCLE), 0.0f, 0.0f },
        },
        m_End,
    };
    M_Setup("circle tilt", script, 2);
    M_Run(370);
    // At frame 369, rounding the product of the unrounded sine gives
    // 0x3db967a0.
    const STAGE_CAMERA *const camera = &g_Stages[SIDE_P2].camera.current;
    CHECK(camera->up.x == M_Bits(0x3db9679f));
    M_Teardown();
}

TEST(the_circle_shake_moves_the_eye_around)
{
    const STAGE_INSTR script[] = {
        {
            .frame = 0,
            .opcode = STAGE_OP_SHAKE,
            .args = { M_Bits(STAGE_SHAKE_CIRCLE), 0.0f, 0.0f },
        },
        m_End,
    };
    M_Setup("circle", script, 2);
    M_Run(1);
    const STAGE_CAMERA *const camera = &g_Stages[SIDE_P2].camera.current;
    CHECK(camera->offset.z < -29.99f);
    CHECK(camera->offset.x > -0.01f && camera->offset.x < 0.01f);
    CHECK_EQ_INT(g_Stages[SIDE_P2].camera.shake.time.current, 1);
    M_Teardown();
}

TEST(the_sway_steps_its_angle_by_one_folded_constant)
{
    const STAGE_INSTR script[] = {
        {
            .frame = 0,
            .opcode = STAGE_OP_SHAKE,
            .args = { M_Bits(STAGE_SHAKE_SWAY), 0.0f, 0.0f },
        },
        m_End,
    };
    M_Setup("sway", script, 2);
    M_Run(22);
    // At frame 21, t * pi * 2 / 480 - pi rounds an ulp off the original's
    // angle, which moved the eye by 10 ulps.
    const STAGE_CAMERA *const camera = &g_Stages[SIDE_P2].camera.current;
    CHECK(camera->offset.x == M_Bits((int32_t)0xc12db8c5));
    M_Teardown();
}

TEST(a_frozen_side_holds_and_a_lost_round_holds_both)
{
    const STAGE_INSTR script[] = {
        { .frame = 1, .opcode = STAGE_OP_FOV, .args = { 2.0f, 0.0f, 0.0f } },
        m_End,
    };
    M_Setup("frozen", script, 2);
    Session_SetFrozen(SIDE_P1, true);
    M_Run(3);
    CHECK_EQ_INT(g_Stages[SIDE_P1].frames, 0);
    CHECK_EQ_INT(
        (int32_t)g_Stages[SIDE_P1].tint,
        (int32_t)COLOR_ARGB(0x40, 0x30, 0x30, 0x30));
    CHECK_EQ_INT(g_Stages[SIDE_P2].frames, 3);
    CHECK(g_Stages[SIDE_P2].camera.current.fov == 2.0f);
    Session_SetFrozen(SIDE_P1, false);
    Session_SetHeld(SIDE_P1, true);
    M_Run(2);
    CHECK_EQ_INT(g_Stages[SIDE_P1].frames, 0);
    CHECK_EQ_INT(g_Stages[SIDE_P2].frames, 3);
    M_Teardown();
}

TEST(a_flash_tints_until_its_frames_run_out)
{
    M_Setup("flash", &m_End, 1);
    Stage_Flash(SIDE_P2, STAGE_FLASH_RED, 3);
    M_Run(2);
    CHECK_EQ_INT(
        (int32_t)g_Stages[SIDE_P2].tint,
        (int32_t)COLOR_ARGB(0x80, 0xf0, 0x00, 0x00));
    CHECK_EQ_INT((int32_t)g_Stages[SIDE_P1].tint, 0);
    M_Run(1);
    CHECK_EQ_INT((int32_t)g_Stages[SIDE_P2].flash.mode, STAGE_FLASH_NONE);
    M_Teardown();
}

TEST(a_spell_card_fades_in_over_60_updates_and_resets)
{
    M_Setup("spell", &m_End, 1);
    Stage_StartSpellCard(SIDE_P1, 0x400);
    M_Run(61);
    CHECK_EQ_INT(g_Stages[SIDE_P1].spell_card.state, 2);
    CHECK_EQ_INT(g_Stages[SIDE_P2].spell_card.state, 0);
    Stage_Reset(SIDE_P1);
    CHECK_EQ_INT(g_Stages[SIDE_P1].spell_card.state, 0);
    M_Teardown();
}

TEST(the_fixed_camera_has_sse_axes)
{
    M_Setup("fixed", &m_End, 1);
    M_Run(1);
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    const int32_t before = GfxRecorder_QuadCount();
    ANM_VM vm;
    Anm_ClearVm(&vm);
    Anm_ResetVm(&vm);
    Anm_SetSprite(&vm, 0x400);
    vm.pos = (VEC3) { 64.0f, 64.0f, 0.0f };
    Anm_SetLastCamera(-1);
    const ANM_DRAW draw = Anm_GetScreenDraw();
    Anm_Draw3D(&vm, &draw);
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), before + 1);
    const MAT4 *const view = &GfxRecorder_Quad(before)->view.view;
    // D3DX8's SSE LookAt normalizes the unit x axis to 1 - 2^-24.
    CHECK(view->m[0][0] == 0x1.fffffep-1f);
    CHECK(view->m[1][1] == -0x1.fffffep-1f);
    CHECK(view->m[2][2] == -1.0f);
    M_Teardown();
}

// Draws, in a tick of its own, quad 1 through view 1 with its camera at x,
// after starting the stage again when restart is set.
static void M_DrawCamera(const float x, const bool restart)
{
    Gfx_BeginTick((GFX_COLOR) {});
    if (restart) {
        Stage_Remove(SIDE_P1);
        CHECK(Result_Log(Stage_Register(SIDE_P1), LOG_LEVEL_ERROR));
    }
    GFX_VIEW view = GfxView_GetScreen();
    view.id = 1;
    view.view.m[3][0] = x;
    Gfx_SetView(&view);
    const GFX_STATE state = {};
    const GFX_VERTEX vertices[4] = {};
    Gfx_DrawQuad(&state, nullptr, vertices, 1);
    Gfx_EndTick();
}

TEST(a_stage_start_keeps_the_views_from_blending_for_a_tick)
{
    M_Setup("restart", &m_End, 1);
    M_DrawCamera(0.0f, false);
    M_DrawCamera(4.0f, true);
    CHECK(GfxRecorder_BlendView(0.5f, 0)->view.m[3][0] == 4.0f);
    M_DrawCamera(8.0f, false);
    CHECK(GfxRecorder_BlendView(0.5f, 0)->view.m[3][0] == 6.0f);
    M_Teardown();
}

static void M_Draw(void)
{
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
}

TEST(a_line_quad_end_past_the_fog_keeps_the_colors_of_the_stack)
{
    // The start lies 200 from the eye, the end 204: only the start lies
    // within the fog.
    const STAGE_INSTR script[] = {
        { 0, STAGE_OP_KEYFRAME, { 0.0f, 0.0f, 0.0f } },
        { 0, STAGE_OP_EYE, { 0.0f, 0.0f, -200.0f } },
        { 0, STAGE_OP_AT, { 0.0f, 0.0f, 1.0f } },
        { 0, STAGE_OP_UP, { 0.0f, 1.0f, 0.0f } },
        { 0, STAGE_OP_FOV, { 1.0f, 0.0f, 0.0f } },
        { 0, STAGE_OP_FOG, { M_Bits((int32_t)0xff808080), 100.0f, 202.0f } },
        { -1, STAGE_OP_KEYFRAME, { 0.0f, 0.0f, 0.0f } },
    };
    const M_QUAD line = {
        .type = STAGE_QUAD_LINE,
        .end = { 0.0f, 40.0f, 0.0f },
        .width = 20.0f,
    };
    M_SetupWith("line_fog", script, 7, &line, 1);
    // The camera's direction follows on the tick after the script's.
    M_Run(2);
    M_Draw();
    // One line quad per side.
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 2);
    // The end's vertices keep the colors that the original's stack holds
    // at the first draw, cleared: 0xf81203 at the strip's third vertex,
    // 0x800000 at its fourth. The quad holds them in corners 3 and 2.
    const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(0);
    CHECK(quad->vertices[0].color.alpha != 0);
    const GFX_COLOR third = quad->vertices[3].color;
    const GFX_COLOR fourth = quad->vertices[2].color;
    CHECK_EQ_INT(third.red, 0xf8);
    CHECK_EQ_INT(third.green, 0x12);
    CHECK_EQ_INT(third.blue, 0x03);
    CHECK_EQ_INT(third.alpha, 0);
    CHECK_EQ_INT(fourth.red, 0x80);
    CHECK_EQ_INT(fourth.green, 0);
    CHECK_EQ_INT(fourth.blue, 0);
    CHECK_EQ_INT(fourth.alpha, 0);
    M_Teardown();
}

// Returns the scale that a projected sprite at M_SPRITE_POS, width wide,
// takes in the stage camera's view and projection: the length on screen
// of the step to side, over width.
static float M_ProjectedScale(
    const MAT4 *const view, const MAT4 *const projection, const VEC3 side,
    const float width)
{
    const VIEWPORT *const viewport = &g_Playfield->viewports[SIDE_P1];
    MAT4 world = Mat4_Identity();
    world.m[3][0] = M_SPRITE_POS.x;
    world.m[3][1] = M_SPRITE_POS.y;
    world.m[3][2] = M_SPRITE_POS.z;
    const VEC3 center =
        Sse_Vec3Project((VEC3) {}, viewport, projection, view, &world);
    world.m[3][0] = side.x;
    world.m[3][1] = side.y;
    world.m[3][2] = side.z;
    const VEC3 edge =
        Sse_Vec3Project((VEC3) {}, viewport, projection, view, &world);
    return Vec3_Length(Vec3_Sub(edge, center)) / width;
}

TEST(a_projected_sprite_scales_its_width_before_the_axis)
{
    // The up vector tilts the view, so that no axis of it is exact.
    const VEC3 eye = { 0.0f, 0.0f, -200.0f };
    const VEC3 at = { 0.0f, 0.0f, 1.0f };
    const VEC3 up = { 0.6f, 0.8f, 0.0f };
    const STAGE_INSTR script[] = {
        { 0, STAGE_OP_KEYFRAME, { 0.0f, 0.0f, 0.0f } },
        { 0, STAGE_OP_EYE, eye },
        { 0, STAGE_OP_AT, at },
        { 0, STAGE_OP_UP, up },
        { 0, STAGE_OP_FOV, { 1.0f, 0.0f, 0.0f } },
        { -1, STAGE_OP_KEYFRAME, { 0.0f, 0.0f, 0.0f } },
    };
    // Widths of which some tell the two orders apart.
    const float widths[] = { 37.3f, 61.7f, 123.4f, 300.0f, 517.9f };
    M_QUAD quads[5] = {};
    for (int32_t i = 0; i < 5; i++) {
        quads[i] = (M_QUAD) {
            .type = STAGE_QUAD_SPRITE,
            .script = 1,
            .pos = M_SPRITE_POS,
            .width = widths[i],
        };
    }
    M_SetupWith("projected", script, 6, quads, 5);
    // The camera's direction follows on the tick after the script's.
    M_Run(2);
    M_Draw();
    // The stage camera, as the stage builds it.
    const MAT4 view = Sse_MatrixLookAtLH(eye, Vec3_Add(at, eye), up);
    const VIEWPORT *const viewport = &g_Playfield->viewports[SIDE_P1];
    const float aspect = viewport->width / viewport->height;
    const MAT4 projection = Mat4_PerspectiveFovLH(1.0f, aspect, 30.0f, 1800.0f);
    const VEC3 right =
        Sse_Vec3Normalize((VEC3) { view.m[0][0], view.m[0][1], view.m[0][2] });
    const VEC3 pos = M_SPRITE_POS;
    int32_t apart = 0;
    for (int32_t i = 0; i < 5; i++) {
        const float width = widths[i];
        const float scale = width / 16.0f;
        const float scaled = width * scale;
        const VEC3 side = Vec3_Add(pos, Vec3_Scale(right, scaled));
        const VEC3 other = {
            pos.x + right.x * width * scale,
            pos.y + right.y * width * scale,
            pos.z + right.z * width * scale,
        };
        const float expected =
            M_ProjectedScale(&view, &projection, side, width);
        CHECK(g_Stages[SIDE_P1].data.sprites[i].scale_x == expected);
        if (expected != M_ProjectedScale(&view, &projection, other, width)) {
            apart++;
        }
    }
    CHECK(apart > 0);
    M_Teardown();
}
