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
#include "stg/chain.h"

#include <string.h>

#define M_HEADER_SIZE 0x490
#define M_MAX_INSTRS 16

static char *m_Directory;

static float M_Bits(const int32_t value)
{
    float f = 0.0f;
    memcpy(&f, &value, 4);
    return f;
}

// Writes world01.std, stage 0's, with no objects and the instructions
// given, and world01.anm with one script.
static void M_WriteWorld(const STAGE_INSTR *const script, const int32_t count)
{
    static uint8_t bytes[M_HEADER_SIZE + 16 + 20 * M_MAX_INSTRS];
    memset(bytes, 0, sizeof(bytes));
    const int32_t instances = M_HEADER_SIZE;
    const int32_t instrs = M_HEADER_SIZE + 16;
    memcpy(&bytes[4], &instances, 4);
    memcpy(&bytes[8], &instrs, 4);
    memset(&bytes[instances], 0xff, 2);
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
    AnmBuilder_End(anm, AnmBuilder_BeginScript(anm, 0));
    AnmBuilder_WriteFile(&builder, m_Directory, "world01.anm");
}

// Registers both sides on a script of count instructions.
static void M_Setup(
    const char *const case_name, const STAGE_INSTR *const script,
    const int32_t count)
{
    Playfield_Reset();
    GfxRecorder_Start();
    GameTime_Resume();
    Session_Reset();
    m_Directory = TestDir_Prepare(case_name);
    M_WriteWorld(script, count);
    Th09Data_OpenFiles(m_Directory);
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        CHECK(Result_Log(Stage_Register(side), LOG_LEVEL_ERROR));
    }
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
