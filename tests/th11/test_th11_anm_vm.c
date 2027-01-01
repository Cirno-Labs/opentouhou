#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th11/th11_anm_builder.h"
#include "tests/th11/th11_data.h"
#include "th11/anm.h"
#include "th11/data.h"
#include "th11/game_time.h"
#include "th11/random.h"

#include "core/archive.h"
#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/gfx/texture.h"
#include "core/host/null.h"
#include "core/io/reader.h"
#include "core/math/common.h"
#include "core/math/x87.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define M_SLOT 2
#define M_STOP 63
#define M_LABEL 64
#define M_RETURN 81

static const TH11_DATA_FILE m_Version = { "th11_0100a.ver", "0100a" };
static ANM_BUILDER m_Builder;
static ANM_BUILDER_ANM *m_Anm;
static char *m_Directory;

static const float m_ArithmeticResults[] = {
    11.0f, 11.0f, 7.0f, 7.0f, 18.0f, 18.0f, 4.0f, 4.5f, 1.0f, 1.0f,
};

static const int32_t m_InterpolationModes[] = {
    0, 1, 2, 3, 4, 5, 6, 9, 10, 11, 12, 13, 14, 15, 16,
};

static const float m_InterpolationHalf[] = {
    0.5f, 0.25f, 0.125f, 0.0625f, 0.75f, 0.875f, 0.9375f, 0.5f,
    0.5f, 0.5f,  0.5f,   0.5f,    0.5f,  0.0f,   1.0f,
};

static const int16_t m_AlphaOpcodes[] = { 58, 79 };

static const int16_t m_VectorOpcodes[] = { 48, 56, 59, 57, 78 };

static const uint32_t m_InverseCosineInputs[] = {
    0x3d09ed37,
    0x3f3793e7,
    0xbec77d14,
};

static const uint32_t m_InverseCosineExpected[] = {
    0x3fc4c03c,
    0x3f456af1,
    0x3ffc4a73,
};

static void M_Begin(void)
{
    AnmBuilder_Init(&m_Builder);
    m_Anm = AnmBuilder_Add(&m_Builder, 256, 128, "@");
    AnmBuilder_AddSprite(m_Anm, 0, 16.0f, 32.0f, 48.0f, 64.0f);
    AnmBuilder_AddSprite(m_Anm, 1, 0.0f, 0.0f, 8.0f, 8.0f);
}

static int32_t M_Instr(
    const int32_t script, const int16_t opcode, const int16_t time,
    const uint16_t mask, const uint32_t a, const uint32_t b, const uint32_t c,
    const uint32_t d, const uint32_t e)
{
    const uint32_t args[5] = { a, b, c, d, e };
    return AnmBuilder_Instr(m_Anm, script, opcode, time, mask, args, 5);
}

static uint32_t M_F(const float f)
{
    uint32_t u = 0;
    memcpy(&u, &f, sizeof(u));
    return u;
}

static RESULT M_Load(const char *const case_name)
{
    m_Directory = TestDir_Prepare(case_name);
    Th11Data_WriteArchive(m_Directory, &m_Version, 1);
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "test.anm");
    GfxRecorder_Start();
    CHECK(Result_Log(Th11Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Random_Seed(4);
    Anm_Init(&g_HeapAllocator);
    Random_SeedEffects(7);
    return Anm_Load(M_SLOT, "test.anm");
}

static void M_End(void)
{
    Anm_Shutdown();
    Th11Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

TEST(a_script_runs_its_first_frame_at_once_and_hides_at_its_end)
{
    M_Begin();
    const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(s, 3, 0, 0, 1, 0, 0, 0, 0);
    M_Instr(s, 48, 0, 0, M_F(10.0f), M_F(20.0f), 0, 0, 0);
    M_Instr(s, 1, 3, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s);
    CHECK(Result_Log(M_Load("first_frame"), LOG_LEVEL_ERROR));
    ANM_VM vm = {};
    Anm_StartScript(&vm, M_SLOT, 0);
    CHECK(vm.visible);
    CHECK_EQ_INT(vm.sprite, 1);
    CHECK(vm.sprite_width == 8.0f);
    CHECK(vm.pos.x == 10.0f && vm.pos.y == 20.0f);
    CHECK(!Anm_Step(&vm));
    CHECK(!Anm_Step(&vm));
    CHECK(Anm_Step(&vm));
    CHECK(!vm.visible);
    CHECK(Anm_Step(&vm));
    M_End();
}

TEST(a_script_change_takes_back_a_horizontal_flip_and_resets_the_look)
{
    M_Begin();
    const int32_t flipped = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(flipped, 3, 0, 0, 0, 0, 0, 0, 0);
    M_Instr(flipped, 52, 0, 0, 0, 0, 255, 0, 0);
    M_Instr(flipped, 66, 0, 0, 1, 0, 0, 0, 0);
    M_Instr(flipped, 61, 0, 0, 0, 0, 0, 0, 0);
    M_Instr(flipped, 63, 0, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, flipped);
    const int32_t plain = AnmBuilder_BeginScript(m_Anm, 1);
    M_Instr(plain, 3, 0, 0, 0, 0, 0, 0, 0);
    M_Instr(plain, 63, 0, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, plain);
    CHECK(Result_Log(M_Load("change_script"), LOG_LEVEL_ERROR));
    ANM_VM vm = {};
    Anm_StartScript(&vm, M_SLOT, 0);
    CHECK(vm.flip_x && vm.scale_x == -1.0f);
    CHECK_EQ_INT(vm.blend_mode, ANM_BLEND_ADD);
    CHECK_EQ_INT(vm.color, 0xff0000ff);
    vm.color = COLOR_ARGB(0x7f, 0x24, 0x68, 0xac);
    Anm_ChangeScript(&vm, M_SLOT, 1);
    CHECK(!vm.flip_x && vm.scale_x == 1.0f);
    CHECK_EQ_INT(vm.blend_mode, ANM_BLEND_ALPHA);
    CHECK_EQ_INT(vm.color, 0x7f2468ac);
    CHECK(vm.shown && vm.rotation_changed);
    M_End();
}

TEST(a_missing_script_clears_the_vm)
{
    M_Begin();
    CHECK(Result_Log(M_Load("missing"), LOG_LEVEL_ERROR));
    ANM_VM vm = {};
    vm.pos.x = 5.0f;
    Anm_StartScript(&vm, M_SLOT, 3);
    CHECK(vm.pos.x == 0.0f);
    CHECK(Anm_Step(&vm));
    M_End();
}

TEST(variables_and_a_destination_without_one_written_in_place)
{
    M_Begin();
    const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
    // int var 10000 = 5; += 10002 (0); 10008 = 10000 * 3.
    M_Instr(s, 6, 0, 1, 10000, 5, 0, 0, 0);
    M_Instr(s, 8, 0, 3, 10000, 10002, 0, 0, 0);
    M_Instr(s, 22, 0, 3, 10008, 10000, 3, 0, 0);
    // pos.x through 10013; float var 10005 = 1.5 * 2; a literal destination.
    M_Instr(s, 7, 0, 1, M_F(10013.0f), M_F(4.0f), 0, 0, 0);
    M_Instr(s, 23, 0, 1, M_F(10005.0f), M_F(1.5f), M_F(2.0f), 0, 0);
    M_Instr(s, 6, 0, 0, 77, 9, 0, 0, 0);
    M_Instr(s, 2, 0, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s);
    CHECK(Result_Log(M_Load("variables"), LOG_LEVEL_ERROR));
    ANM_VM vm = {};
    Anm_StartScript(&vm, M_SLOT, 0);
    CHECK_EQ_INT(vm.int_vars[0], 5);
    CHECK_EQ_INT(vm.int_vars[4], 15);
    CHECK(vm.pos.x == 4.0f);
    CHECK(vm.float_vars[1] == 3.0f);
    CHECK_EQ_INT(Anm_GetFile(M_SLOT)->scripts[0].instrs[5].args[0].i, 9);
    M_End();
}

TEST(a_loop_jumps_back_while_its_counter_stays_positive)
{
    M_Begin();
    const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(s, 6, 0, 1, 10001, 3, 0, 0, 0);
    const int32_t top = M_Instr(s, 8, 0, 1, 10002, 1, 0, 0, 0);
    M_Instr(s, 5, 1, 1, 10001, (uint32_t)top, 0, 0, 0);
    M_Instr(s, 2, 1, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s);
    CHECK(Result_Log(M_Load("loop"), LOG_LEVEL_ERROR));
    ANM_VM vm = {};
    Anm_StartScript(&vm, M_SLOT, 0);
    for (int32_t i = 0; i < 5; i++) {
        Anm_Step(&vm);
    }
    CHECK_EQ_INT(vm.int_vars[2], 3);
    CHECK_EQ_INT(vm.int_vars[1], 0);
    CHECK_EQ_INT(vm.pc, -1);
    M_End();
}

TEST(an_interrupt_runs_its_label_and_returns)
{
    M_Begin();
    const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(s, M_STOP, 0, 0, 0, 0, 0, 0, 0);
    M_Instr(s, 2, 0, 0, 0, 0, 0, 0, 0);
    M_Instr(s, M_LABEL, 5, 0, 4, 0, 0, 0, 0);
    M_Instr(s, 6, 5, 1, 10000, 7, 0, 0, 0);
    M_Instr(s, M_RETURN, 6, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s);
    CHECK(Result_Log(M_Load("interrupt"), LOG_LEVEL_ERROR));
    ANM_VM vm = {};
    Anm_StartScript(&vm, M_SLOT, 0);
    CHECK(vm.stopped);
    CHECK(!Anm_Step(&vm));
    CHECK_EQ_INT(vm.time.current, 0);
    vm.pending_interrupt = 4;
    CHECK(!Anm_Step(&vm));
    CHECK_EQ_INT(vm.int_vars[0], 7);
    CHECK(!vm.stopped);
    CHECK(vm.visible);
    CHECK_EQ_INT(vm.pc, 4);
    CHECK(!Anm_Step(&vm));
    CHECK(vm.stopped);
    CHECK_EQ_INT(vm.pc, 0);
    M_End();
}

TEST(alpha_eases_to_its_goal_and_stops)
{
    M_Begin();
    const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(s, 51, 0, 0, 0, 0, 0, 0, 0);
    M_Instr(s, 58, 0, 0, 10, 0, 200, 0, 0);
    M_Instr(s, 2, 20, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s);
    CHECK(Result_Log(M_Load("alpha"), LOG_LEVEL_ERROR));
    ANM_VM vm = {};
    Anm_StartScript(&vm, M_SLOT, 0);
    CHECK_EQ_INT(vm.color >> 24, 20);
    for (int32_t i = 1; i < 10; i++) {
        Anm_Step(&vm);
    }
    CHECK_EQ_INT(vm.color >> 24, 200);
    CHECK_EQ_INT(vm.alpha_interp.end_time, 0);
    M_End();
}

TEST(random_draws_take_the_game_generator_but_when_spawned)
{
    M_Begin();
    const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(s, 40, 0, 1, 10000, 1000, 0, 0, 0);
    M_Instr(s, 2, 0, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s);
    CHECK(Result_Log(M_Load("random"), LOG_LEVEL_ERROR));
    ANM_VM vm = {};
    const int32_t game = g_Random->generated;
    Anm_StartScript(&vm, M_SLOT, 0);
    CHECK(vm.game_random);
    CHECK_EQ_INT(g_EffectRandom->generated, 0);
    CHECK_EQ_INT(g_Random->generated, game + 2);
    const ANM_ID id = Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_SLOT, 0, 3);
    CHECK(!Anm_Find(id)->game_random);
    CHECK_EQ_INT(g_EffectRandom->generated, 2);
    CHECK_EQ_INT(g_Random->generated, game + 2);
    M_End();
}

TEST(random_draws_take_the_game_generator_when_spawned_at_a_position)
{
    M_Begin();
    const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(s, 40, 0, 1, 10000, 1000, 0, 0, 0);
    M_Instr(s, 2, 0, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s);
    CHECK(Result_Log(M_Load("random_at"), LOG_LEVEL_ERROR));
    const int32_t game = g_Random->generated;
    const int32_t effect = g_EffectRandom->generated;
    const VEC3 pos = { 40.0f, 10.0f, 0.0f };
    const ANM_ID id = Anm_SpawnAt(ANM_SPAWN_PRIMARY_BACK, M_SLOT, 0, 3, pos);
    CHECK(Anm_Find(id)->game_random);
    CHECK_EQ_INT(g_Random->generated, game + 2);
    CHECK_EQ_INT(g_EffectRandom->generated, effect);
    M_End();
}

TEST(a_random_source_of_1_draws_effect_values_and_0_game_ones)
{
    M_Begin();
    const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(s, 87, 0, 0, 1, 0, 0, 0, 0);
    M_Instr(s, 40, 0, 1, 10000, 1000, 0, 0, 0);
    M_Instr(s, 87, 0, 0, 0, 0, 0, 0, 0);
    M_Instr(s, 40, 0, 1, 10000, 1000, 0, 0, 0);
    M_Instr(s, 2, 0, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s);
    CHECK(Result_Log(M_Load("effect_random"), LOG_LEVEL_ERROR));
    const int32_t game = g_Random->generated;
    const int32_t effect = g_EffectRandom->generated;
    ANM_VM vm = {};
    Anm_StartScript(&vm, M_SLOT, 0);
    CHECK_EQ_INT(g_EffectRandom->generated, effect + 2);
    CHECK_EQ_INT(g_Random->generated, game + 2);
    CHECK(vm.game_random);
    M_End();
}

TEST(a_vm_spawned_at_a_position_eases_on_top_of_it)
{
    M_Begin();
    const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(s, 56, 0, 0, 10, 0, M_F(100.0f), M_F(50.0f), 0);
    M_Instr(s, 0, 100, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s);
    CHECK(Result_Log(M_Load("spawn_at"), LOG_LEVEL_ERROR));
    const VEC3 pos = { 40.0f, 10.0f, 0.0f };
    const ANM_ID id = Anm_SpawnAt(ANM_SPAWN_PRIMARY_BACK, M_SLOT, 0, 3, pos);
    ANM_VM *const vm = Anm_Find(id);
    // The place goes into the offset, and the first step eases the position
    // a tenth of the way from 0.
    CHECK(vm->pos_offset.x == 40.0f && vm->pos_offset.y == 10.0f);
    CHECK(vm->pos.x > 9.0f && vm->pos.x <= 10.0f);
    CHECK(vm->pos.y > 4.5f && vm->pos.y <= 5.0f);
    M_End();
}

TEST(a_ring_draws_from_the_game_generator_and_drifts)
{
    M_Begin();
    const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(s, 48, 0, 0, M_F(100.0f), M_F(50.0f), 0, 0, 0);
    M_Instr(s, 67, 0, 0, ANM_DRAW_MODE_RING, 0, 0, 0, 0);
    M_Instr(s, 2, 0, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s);
    CHECK(Result_Log(M_Load("ring"), LOG_LEVEL_ERROR));
    RANDOM_STATE expected = *g_Random;
    ANM_VM vm = {};
    Anm_StartScript(&vm, M_SLOT, 0);
    // 3 floats of 2 steps, then 2 floats of 2 steps per spoke.
    CHECK_EQ_INT(g_Random->generated, expected.generated + 130);
    CHECK_EQ_INT(g_EffectRandom->generated, 0);
    for (int32_t i = 0; i < 3; i++) {
        RandomState_F32Signed(&expected);
    }
    const float radius = RandomState_F32Signed(&expected) * 8.0f + 80.0f;
    const ANM_RING *const ring = vm.ring;
    CHECK(ring != nullptr);
    CHECK(ring->radii[0] == radius);
    float x = 0.0f;
    float y = 0.0f;
    X87_SinCosScale(-MATH_PI, radius, &x, &y);
    CHECK(ring->vertices[1].pos.x == x + 100.0f);
    CHECK(ring->vertices[0].pos.y == 50.0f);
    vm.on_update(&vm);
    CHECK(ring->radii[0] == radius + ring->drifts[0]);
    CHECK(ring->vertices[ANM_RING_SPOKES + 1].pos.x == ring->vertices[1].pos.x);
    CHECK_EQ_INT(ring->vertices[1].color >> 24, 0);
    CHECK_EQ_INT(ring->vertices[0].color, vm.color);
    Mem_Free(vm.ring);
    M_End();
}

TEST(the_stage_view_feeds_variables_and_the_scroll)
{
    M_Begin();
    const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(s, 7, 0, 3, M_F(10004.0f), M_F(10017.0f), 0, 0, 0);
    M_Instr(s, 7, 0, 3, M_F(10005.0f), M_F(10021.0f), 0, 0, 0);
    M_Instr(s, 74, 0, 0, 1, 0, 0, 0, 0);
    M_Instr(s, 0, 10, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s);
    CHECK(Result_Log(M_Load("stage_view"), LOG_LEVEL_ERROR));
    const ANM_STAGE_VIEW view = {
        .position = { 1.0f, 2.0f, 3.0f },
        .direction = { 0.0f, 0.0f, 1.0f },
        .scroll_step = { 0.5f, 0.0f, 0.0f },
    };
    Anm_SetStageView(&view);
    ANM_VM vm = {};
    Anm_StartScript(&vm, M_SLOT, 0);
    CHECK(vm.float_vars[0] == 2.0f);
    CHECK(vm.float_vars[1] == 1.0f);
    CHECK(vm.follow_scroll);
    const float before = vm.pos_offset.x;
    Anm_Step(&vm);
    CHECK(vm.pos_offset.x == before + 0.5f);
    Anm_SetStageView(&(ANM_STAGE_VIEW) {});
    M_End();
}

TEST(a_sprite_from_another_file_takes_that_file)
{
    M_Begin();
    const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(s, M_STOP, 0, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s);
    CHECK(Result_Log(M_Load("sprite_from"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Anm_Load(M_SLOT + 1, "test.anm"), LOG_LEVEL_ERROR));
    const ANM_ID id = Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_SLOT, 0, 0);
    ANM_VM *const vm = Anm_Find(id);
    CHECK(vm != nullptr);
    Anm_SetSpriteFrom(vm, M_SLOT + 2, 1);
    Anm_SetSpriteFrom(vm, M_SLOT + 1, 2);
    CHECK_EQ_INT(vm->file, M_SLOT);
    Anm_SetSpriteFrom(vm, M_SLOT + 1, 1);
    CHECK_EQ_INT(vm->file, M_SLOT + 1);
    CHECK_EQ_INT(vm->sprite, 1);
    CHECK(vm->sprite_data == &Anm_GetFile(M_SLOT + 1)->sprites[1]);
    M_End();
}

TEST(a_full_speed_vm_ignores_a_slowed_game)
{
    M_Begin();
    const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(s, 86, 0, 0, 1, 0, 0, 0, 0);
    M_Instr(s, 2, 10, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s);
    CHECK(Result_Log(M_Load("full_speed"), LOG_LEVEL_ERROR));
    GameTime_SlowDown(0.5f);
    ANM_VM fast = {};
    Anm_StartScript(&fast, M_SLOT, 0);
    Anm_Step(&fast);
    Anm_Step(&fast);
    CHECK_EQ_INT(fast.time.current, 2);
    M_End();
}

TEST(hermite_position_reads_the_tenth_operand_and_reaches_its_goal)
{
    M_Begin();
    const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
    const uint32_t args[10] = {
        4,         M_F(0.0f),  M_F(0.0f), M_F(8.0f), M_F(0.0f),
        M_F(0.0f), M_F(12.0f), M_F(0.0f), M_F(0.0f), M_F(16.0f),
    };
    AnmBuilder_Instr(m_Anm, s, 100, 0, 0, args, 10);
    M_Instr(s, 1, 10, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s);
    CHECK(Result_Log(M_Load("hermite"), LOG_LEVEL_ERROR));
    ANM_VM vm = {};
    Anm_StartScript(&vm, M_SLOT, 0);
    CHECK(vm.pos.z == 2.25f);
    CHECK(!Anm_Step(&vm));
    CHECK(vm.pos.z == 5.0f);
    CHECK(!Anm_Step(&vm));
    CHECK(!Anm_Step(&vm));
    CHECK(vm.pos.z == 12.0f);
    CHECK_EQ_INT(vm.pos_interp.end_time, 0);
    M_End();
}

TEST(uv_velocity_changes_after_scroll_and_survives_a_script_change)
{
    M_Begin();
    const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(s, 93, 0, 0, 4, 0, M_F(1.0f), 0, 0);
    M_Instr(s, 94, 0, 0, 4, 0, M_F(-1.0f), 0, 0);
    M_Instr(s, 1, 20, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s);
    const int32_t next = AnmBuilder_BeginScript(m_Anm, 1);
    M_Instr(next, 1, 20, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, next);
    CHECK(Result_Log(M_Load("uv_velocity"), LOG_LEVEL_ERROR));
    ANM_VM vm = {};
    Anm_StartScript(&vm, M_SLOT, 0);
    CHECK(vm.uv_scroll_x == 0.0f && vm.uv_scroll_y == 0.0f);
    CHECK(vm.uv_scroll_speed_x == 0.25f && vm.uv_scroll_speed_y == -0.25f);
    Anm_ChangeScript(&vm, M_SLOT, 1);
    CHECK(vm.uv_scroll_x == 0.25f && vm.uv_scroll_y == 0.75f);
    CHECK(vm.uv_scroll_speed_x == 0.5f && vm.uv_scroll_speed_y == -0.5f);
    CHECK(!Anm_Step(&vm));
    CHECK(vm.uv_scroll_x == 0.75f && vm.uv_scroll_y == 0.25f);
    CHECK(!Anm_Step(&vm));
    CHECK(vm.uv_scroll_speed_x == 1.0f && vm.uv_scroll_speed_y == -1.0f);
    M_End();
}

static int32_t M_TransformSprite(ANM_VM *const vm, const int32_t sprite)
{
    vm->int_vars[3] = sprite;
    return 1 - sprite;
}

TEST(random_sprite_uses_gameplay_even_for_an_effect_vm_and_transforms_the_index)
{
    M_Begin();
    const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(s, 102, 1, 0, 0, 2, 0, 0, 0);
    M_Instr(s, 1, 20, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s);
    CHECK(Result_Log(M_Load("random_sprite"), LOG_LEVEL_ERROR));
    RANDOM_STATE expected = *g_Random;
    const int32_t sprite = (int32_t)(RandomState_U32(&expected) % 2);
    const ANM_ID id = Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_SLOT, 0, 0);
    ANM_VM *const vm = Anm_Find(id);
    vm->transform_sprite = M_TransformSprite;
    CHECK(!vm->game_random);
    CHECK(!Anm_Step(vm));
    CHECK_EQ_INT(vm->int_vars[3], sprite);
    CHECK_EQ_INT(vm->sprite, 1 - sprite);
    CHECK_EQ_INT(g_Random->seed, expected.seed);
    CHECK_EQ_INT(g_Random->generated, expected.generated);
    CHECK_EQ_INT(g_EffectRandom->generated, 0);
    M_End();
}

TEST(random_integer_variable_uses_the_selected_stream_for_both_numeric_types)
{
    M_Begin();
    const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(s, 6, 0, 3, 10000, 10022, 0, 0, 0);
    M_Instr(s, 7, 0, 3, M_F(10004.0f), M_F(10022.0f), 0, 0, 0);
    M_Instr(s, 1, 20, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s);
    CHECK(Result_Log(M_Load("random_integer_variable"), LOG_LEVEL_ERROR));
    RANDOM_STATE expected = *g_EffectRandom;
    const int32_t integer = (int32_t)RandomState_U32(&expected);
    const float floating = (float)RandomState_U32(&expected);
    const ANM_ID id = Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_SLOT, 0, 0);
    const ANM_VM *const vm = Anm_Find(id);
    CHECK_EQ_INT(vm->int_vars[0], integer);
    CHECK(vm->float_vars[0] == floating);
    CHECK_EQ_INT(g_EffectRandom->generated, 4);
    CHECK_EQ_INT(g_Random->generated, 0);
    M_End();
}

TEST(dynamic_uv_uses_the_rotated_quad_before_position_interpolation)
{
    M_Begin();
    const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(s, 3, 0, 0, 1, 0, 0, 0, 0);
    M_Instr(s, 48, 0, 0, M_F(100.0f), M_F(100.0f), 0, 0, 0);
    M_Instr(s, 49, 0, 0, 0, 0, M_F(MATH_HALF_PI), 0, 0);
    M_Instr(s, 67, 0, 0, ANM_DRAW_MODE_ROTATED, 0, 0, 0, 0);
    M_Instr(s, 99, 0, 0, 1, 0, 0, 0, 0);
    M_Instr(s, 56, 0, 0, 4, 0, M_F(140.0f), M_F(100.0f), 0);
    M_Instr(s, 1, 20, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s);
    CHECK(Result_Log(M_Load("dynamic_uv"), LOG_LEVEL_ERROR));
    ANM_VM vm = {};
    Anm_StartScript(&vm, M_SLOT, 0);
    CHECK(vm.pos.x == 110.0f);
    CHECK(vm.uv[0].x == 104.0f / 640.0f);
    CHECK(vm.uv[0].y == 96.0f / 480.0f);
    CHECK(!Anm_Step(&vm));
    CHECK(vm.pos.x == 120.0f);
    CHECK(vm.uv[0].x == 114.0f / 640.0f);
    M_End();
}

TEST(arc_geometry_uses_both_colors_parent_offset_and_all_vertex_pairs)
{
    M_Begin();
    const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(s, 3, 0, 0, 1, 0, 0, 0, 0);
    M_Instr(s, 6, 0, 1, 10000, 3, 0, 0, 0);
    M_Instr(s, 6, 0, 1, 10001, 2, 0, 0, 0);
    M_Instr(s, 101, 0, 0, 3, 0, 0, 0, 0);
    M_Instr(s, 49, 0, 0, M_F(MATH_PI), 0, M_F(MATH_HALF_PI), 0, 0);
    M_Instr(s, 50, 0, 0, M_F(4.0f), M_F(10.0f), 0, 0, 0);
    M_Instr(s, 1, 20, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s);
    CHECK(Result_Log(M_Load("arc"), LOG_LEVEL_ERROR));
    const ANM_ID id = Anm_SpawnAt(
        ANM_SPAWN_PRIMARY_BACK, M_SLOT, 0, 0, (VEC3) { 50.0f, 60.0f, 1.0f });
    ANM_VM *const vm = Anm_Find(id);
    vm->origin = (VEC3) { 5.0f, 6.0f, 2.0f };
    vm->color2 = COLOR_ARGB(0x12, 0x34, 0x56, 0x78);
    vm->use_color2 = true;
    CHECK(!Anm_Step(vm));
    CHECK_EQ_INT(vm->draw_mode, ANM_DRAW_MODE_ARC);
    CHECK(vm->strip[0].pos.x == 67.0f && vm->strip[0].pos.y == 66.0f);
    CHECK(vm->strip[1].pos.x == 63.0f && vm->strip[1].pos.z == 3.0f);
    CHECK(vm->strip[4].pos.x == 43.0f);
    CHECK_EQ_INT(vm->strip[5].color, COLOR_ARGB(0x12, 0x34, 0x56, 0x78));
    CHECK(vm->strip[4].v == 2.0f);
    M_End();
}

TEST(arithmetic_instructions_keep_integer_and_float_destinations_separate)
{
    for (int16_t opcode = 8; opcode <= 27; opcode++) {
        const bool floating = opcode % 2 != 0;
        ANM_INSTR instrs[2] = {};
        instrs[0].opcode = opcode;
        instrs[0].param_mask = 1;
        if (floating) {
            instrs[0].args[0].f = 10004.0f;
            instrs[0].args[1].f = opcode >= 18 ? 9.0f : 2.0f;
            instrs[0].args[2].f = 2.0f;
        } else {
            instrs[0].args[0].i = 10000;
            instrs[0].args[1].i = opcode >= 18 ? 9 : 2;
            instrs[0].args[2].i = 2;
        }
        instrs[1].opcode = -1;
        instrs[1].time = 1;
        ANM_SCRIPT script = { .instrs = instrs, .count = 2 };
        ANM_VM vm = {};
        Anm_InitVm(&vm);
        vm.script = &script;
        vm.pc = 0;
        vm.int_vars[0] = 9;
        vm.float_vars[0] = 9.0f;
        CHECK(!Anm_Step(&vm));
        const float expected = m_ArithmeticResults[(opcode - 8) % 10];
        CHECK(
            floating //
                ? vm.float_vars[0] == expected
                : vm.int_vars[0] == (int32_t)expected);
        CHECK(floating ? vm.int_vars[0] == 9 : vm.float_vars[0] == 9.0f);
        CHECK(Anm_Step(&vm));
    }
}

TEST(conditional_jumps_cover_all_comparisons_and_numeric_types)
{
    for (int16_t opcode = 28; opcode <= 39; opcode++) {
        for (int32_t a = 0; a <= 2; a++) {
            const int32_t comparison = (opcode - 28) / 2;
            bool take = false;
            switch (comparison) {
            case 0:
                take = a == 1;
                break;
            case 1:
                take = a != 1;
                break;
            case 2:
                take = a < 1;
                break;
            case 3:
                take = a <= 1;
                break;
            case 4:
                take = a > 1;
                break;
            case 5:
                take = a >= 1;
                break;
            }
            ANM_INSTR instrs[3] = {};
            instrs[0].opcode = opcode;
            instrs[0].args[2].i = 2;
            if (opcode % 2 != 0) {
                instrs[0].args[0].f = (float)a;
                instrs[0].args[1].f = 1.0f;
            } else {
                instrs[0].args[0].i = a;
                instrs[0].args[1].i = 1;
            }
            instrs[1].opcode = 6;
            instrs[1].param_mask = 1;
            instrs[1].args[0].i = 10000;
            instrs[1].args[1].i = 11;
            instrs[2].opcode = -1;
            ANM_SCRIPT script = { .instrs = instrs, .count = 3 };
            ANM_VM vm = {};
            Anm_InitVm(&vm);
            vm.script = &script;
            vm.pc = 0;
            CHECK(Anm_Step(&vm));
            CHECK_EQ_INT(vm.int_vars[0], take ? 0 : 11);
        }
    }
}

TEST(interpolation_curves_and_special_modes_keep_their_end_behavior)
{
    for (size_t i = 0;
         i < sizeof(m_InterpolationModes) / sizeof(m_InterpolationModes[0]);
         i++) {
        CHECK(
            Anm_Ease(m_InterpolationModes[i], 2.0f, 4.0f)
            == m_InterpolationHalf[i]);
    }
    ANM_INTERP_FLOAT interp = {};
    const float start = 2.0f;
    const float goal = 3.0f;
    float out = 0.0f;
    Anm_StartInterp(&interp, 3, ANM_EASE_ADD, &start, &goal, 1);
    Anm_StepInterp(&interp, 1, &out, 1.0f);
    CHECK(out == 5.0f);
    Anm_StepInterp(&interp, 1, &out, 1.0f);
    CHECK(out == 8.0f);
    Anm_StepInterp(&interp, 1, &out, 1.0f);
    CHECK(out == 8.0f);
    CHECK_EQ_INT(interp.end_time, 0);
    Anm_StartInterp(&interp, 3, ANM_EASE_ACCELERATE, &start, &goal, 1);
    interp.velocity[0] = 1.0f;
    Anm_StepInterp(&interp, 1, &out, 1.0f);
    CHECK(out == 3.0f);
    Anm_StepInterp(&interp, 1, &out, 1.0f);
    CHECK(out == 7.0f);
    Anm_StepInterp(&interp, 1, &out, 1.0f);
    CHECK(out == 3.0f);
}

TEST(a_missing_script_switch_keeps_the_running_vm_and_its_storage)
{
    M_Begin();
    const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(s, 48, 0, 0, M_F(12.0f), M_F(34.0f), 0, 0, 0);
    M_Instr(s, 1, 20, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s);
    CHECK(Result_Log(M_Load("missing_switch"), LOG_LEVEL_ERROR));
    ANM_VM vm = {};
    Anm_StartScript(&vm, M_SLOT, 0);
    ANM_SCRIPT *const script = vm.script;
    const uint32_t generation = vm.presentation_generation;
    Anm_ChangeScript(&vm, M_SLOT, 99);
    CHECK(vm.script == script && vm.pos.x == 12.0f && vm.pos.y == 34.0f);
    CHECK_EQ_INT(vm.presentation_generation, generation);
    CHECK_EQ_INT(vm.time.current, 1);
    Anm_ChangeScript(&vm, M_SLOT + 1, 0);
    CHECK(vm.script == script);
    CHECK(!Anm_Step(&vm));
    CHECK_EQ_INT(vm.time.current, 2);
    M_End();
}

TEST(random_scale_operands_are_read_y_before_x)
{
    M_Begin();
    const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(s, 60, 0, 12, 1, 0, M_F(10011.0f), M_F(10011.0f), 0);
    M_Instr(s, 1, 20, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s);
    CHECK(Result_Log(M_Load("scale_order"), LOG_LEVEL_ERROR));
    RANDOM_STATE expected = *g_Random;
    const float y = RandomState_F32(&expected);
    const float x = RandomState_F32(&expected);
    ANM_VM vm = {};
    Anm_StartScript(&vm, M_SLOT, 0);
    CHECK(vm.scale_x == x && vm.scale_y == y);
    CHECK_EQ_INT(g_Random->seed, expected.seed);
    CHECK_EQ_INT(g_Random->generated, expected.generated);
    M_End();
}

TEST(random_alpha_targets_are_read_before_the_random_duration)
{
    for (size_t i = 0; i < sizeof(m_AlphaOpcodes) / sizeof(m_AlphaOpcodes[0]);
         i++) {
        M_Begin();
        const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
        M_Instr(s, m_AlphaOpcodes[i], 0, 5, 10022, 0, 10022, 0, 0);
        M_Instr(s, 1, 20, 0, 0, 0, 0, 0, 0);
        AnmBuilder_End(m_Anm, s);
        CHECK(Result_Log(M_Load("alpha_order"), LOG_LEVEL_ERROR));
        RANDOM_STATE expected = *g_Random;
        const int32_t alpha = (int32_t)(RandomState_U32(&expected) & 0xff);
        const int32_t duration = (int32_t)RandomState_U32(&expected);
        ANM_VM vm = {};
        Anm_StartScript(&vm, M_SLOT, 0);
        const ANM_INTERP_INT *const interp =
            i == 0 ? &vm.alpha_interp : &vm.alpha2_interp;
        CHECK_EQ_INT(interp->goal[0], alpha);
        CHECK_EQ_INT(interp->end_time, duration);
        CHECK_EQ_INT(g_Random->seed, expected.seed);
        CHECK_EQ_INT(g_Random->generated, expected.generated);
        M_End();
    }
}

TEST(random_position_rotation_and_color_operands_keep_their_source_order)
{
    for (size_t i = 0; i < sizeof(m_VectorOpcodes) / sizeof(m_VectorOpcodes[0]);
         i++) {
        M_Begin();
        const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
        const bool color = m_VectorOpcodes[i] == 57 || m_VectorOpcodes[i] == 78;
        if (m_VectorOpcodes[i] == 48) {
            M_Instr(
                s, 48, 0, 7, M_F(10011.0f), M_F(10011.0f), M_F(10011.0f), 0, 0);
        } else if (color) {
            M_Instr(s, m_VectorOpcodes[i], 0, 28, 1, 0, 10022, 10022, 10022);
        } else {
            M_Instr(
                s, m_VectorOpcodes[i], 0, 28, 1, 0, M_F(10011.0f),
                M_F(10011.0f), M_F(10011.0f));
        }
        M_Instr(s, 1, 20, 0, 0, 0, 0, 0, 0);
        AnmBuilder_End(m_Anm, s);
        CHECK(Result_Log(M_Load("vector_order"), LOG_LEVEL_ERROR));
        RANDOM_STATE expected = *g_Random;
        VEC3 vector;
        uint32_t expected_color = COLOR_WHITE;
        if (color) {
            const uint8_t blue = (uint8_t)RandomState_U32(&expected);
            const uint8_t green = (uint8_t)RandomState_U32(&expected);
            const uint8_t red = (uint8_t)RandomState_U32(&expected);
            expected_color = COLOR_ARGB(
                m_VectorOpcodes[i] == 57 ? 255 : 0, red, green, blue);
        } else {
            vector.z = RandomState_F32(&expected);
            vector.y = RandomState_F32(&expected);
            vector.x = RandomState_F32(&expected);
        }
        ANM_VM vm = {};
        Anm_StartScript(&vm, M_SLOT, 0);
        if (color) {
            CHECK_EQ_INT(
                m_VectorOpcodes[i] == 57 ? vm.color : vm.color2,
                expected_color);
        } else {
            const VEC3 actual = m_VectorOpcodes[i] == 59 ? vm.rotation : vm.pos;
            CHECK(
                actual.x == vector.x && actual.y == vector.y
                && actual.z == vector.z);
        }
        CHECK_EQ_INT(g_Random->seed, expected.seed);
        CHECK_EQ_INT(g_Random->generated, expected.generated);
        M_End();
    }
}

TEST(inverse_cosine_opcode_keeps_the_double_intermediate_result)
{
    for (size_t i = 0;
         i < sizeof(m_InverseCosineInputs) / sizeof(m_InverseCosineInputs[0]);
         i++) {
        ANM_INSTR instrs[2] = {};
        instrs[0].opcode = 45;
        instrs[0].param_mask = 1;
        instrs[0].args[0].f = 10004.0f;
        instrs[0].args[1].i = (int32_t)m_InverseCosineInputs[i];
        instrs[1].opcode = -1;
        instrs[1].time = 1;
        ANM_SCRIPT script = { .instrs = instrs, .count = 2 };
        ANM_VM vm = {};
        Anm_InitVm(&vm);
        vm.script = &script;
        vm.pc = 0;
        CHECK(!Anm_Step(&vm));
        CHECK_EQ_INT(M_F(vm.float_vars[0]), m_InverseCosineExpected[i]);
        CHECK(Anm_Step(&vm));
    }
}

static const int32_t m_PreciseEaseModes[] = {
    1, 2, 3, 4, 5, 6, 9, 10, 11, 12, 13, 14,
};

// Binary32 results of the StageEasing expressions at 1/10 and 7/10.
// clang-format off
static const uint32_t m_PreciseEaseBits[2][12] = {
    { 0x3c23d70b, 0x3a83126f, 0x38d1b718, 0x3e428f60, 0x3e8ac086, 0x3eb013ac,
      0x3ca3d70b, 0x3b83126f, 0x3a51b718, 0x3e3851ea, 0x3e79db22, 0x3e972474 },
    { 0x3efae147, 0x3eaf9db2, 0x3e75dcc6, 0x3f68f5c2, 0x3f791687, 0x3f7ded29,
      0x3f51eb85, 0x3f645a1c, 0x3f6f6944, 0x3f147ae1, 0x3f083127, 0x3f0346dc },
};
// clang-format on

TEST(easing_rounds_every_step_to_float)
{
    // In float, 1 - 1/2^26 rounds to 1, so the curve gives zero.
    CHECK_EQ_INT(M_F(Anm_Ease(ANM_EASE_OUT2, 1.0f, 67108864.0f)), 0);
    for (int32_t sample = 0; sample < 2; sample++) {
        for (size_t i = 0;
             i < sizeof(m_PreciseEaseModes) / sizeof(*m_PreciseEaseModes);
             i++) {
            CHECK_EQ_INT(
                M_F(Anm_Ease(
                    m_PreciseEaseModes[i], sample == 0 ? 1.0f : 7.0f, 10.0f)),
                m_PreciseEaseBits[sample][i]);
        }
    }
    // Reimu C's bomb radius, as retail draws it in the normal_reimu_c case.
    const float frame = 13.0f;
    const float frames = 60.0f;
    const float from = 16.0f;
    const float to = 128.0f;
    const float rate = Anm_Ease(ANM_EASE_OUT4, frame, frames);
    CHECK_EQ_INT(M_F(from + (to - from) * rate), 0x42aba8ec);
}

static const int32_t m_HermiteFrames[] = { 1, 3, 7, 9 };

static const uint32_t m_HermiteFloatBits[4][3] = {
    { 0x42ecae14, 0x4101a648, 0x4b00abea },
    { 0x42acf851, 0x416c3bbf, 0x4acfa31c },
    { 0xc10aa3d4, 0x40cf6743, 0x49e5e7ae },
    { 0xc21e3d70, 0x3f80ed74, 0x4878e261 },
};

static const uint32_t m_HermiteColors[] = {
    COLOR_ARGB(0x9f, 0x1b, 0x7d, 0xff),
    COLOR_ARGB(0x7c, 0x32, 0x6a, 0xee),
    COLOR_ARGB(0x35, 0xa7, 0x1c, 0x79),
    COLOR_ARGB(0x27, 0xd9, 0x03, 0x40),
};

TEST(hermite_scalar_pair_vector_and_color_match_the_table)
{
    const float start[3] = { 123.25f, -0.0001234f, 8675309.0f };
    const float goal[3] = { -43.75f, 0.008765f, 12345.25f };
    for (int32_t sample = 0; sample < 4; sample++) {
        for (int32_t count = 1; count <= 3; count++) {
            ANM_INTERP_FLOAT interp = {};
            Anm_StartInterp(&interp, 10, ANM_EASE_HERMITE, start, goal, count);
            interp.control[0] = -2.25f;
            interp.control[1] = 99.9f;
            interp.control[2] = -1534.7f;
            interp.velocity[0] = 5.75f;
            interp.velocity[1] = -1.23f;
            interp.velocity[2] = 456.78f;
            float out[3] = {};
            Anm_StepInterp(&interp, count, out, (float)m_HermiteFrames[sample]);
            for (int32_t i = 0; i < count; i++) {
                CHECK_EQ_INT(M_F(out[i]), m_HermiteFloatBits[sample][i]);
            }
        }
    }
    M_Begin();
    const int32_t script = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(script, M_STOP, 0, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, script);
    CHECK(Result_Log(M_Load("hermite_color_rounding"), LOG_LEVEL_ERROR));
    for (int32_t sample = 0; sample < 4; sample++) {
        ANM_VM vm = {};
        Anm_StartScript(&vm, M_SLOT, 0);
        vm.color_interp = (ANM_INTERP_INT) {
            .start = { 31, 123, 245 },
            .goal = { 233, 2, 47 },
            .control = { -123, 78, 190 },
            .velocity = { 99, 22, -155 },
            .end_time = 10,
            .mode = ANM_EASE_HERMITE,
        };
        vm.alpha_interp = (ANM_INTERP_INT) {
            .start = { 173 },
            .goal = { 42 },
            .control = { -111 },
            .velocity = { 67 },
            .end_time = 10,
            .mode = ANM_EASE_HERMITE,
        };
        GameTime_SlowDown((float)m_HermiteFrames[sample]);
        CHECK(!Anm_Step(&vm));
        CHECK_EQ_INT(vm.color, m_HermiteColors[sample]);
    }
    GameTime_Resume();
    M_End();
}

TEST(hermite_rounds_each_step_to_float)
{
    // A curve from x 160 to x 160 rounds one ulp left at step 2.
    const float start[3] = { 160.0f, 32.0f, 0.0f };
    const float goal[3] = { 160.0f, 100.0f, 0.0f };
    ANM_INTERP_FLOAT interp = {};
    Anm_StartInterp(&interp, 20, ANM_EASE_HERMITE, start, goal, 3);
    float out[3] = {};
    Anm_StepInterp(&interp, 3, out, 2.0f);
    CHECK_EQ_INT(M_F(out[0]), 0x431fffff);
}

TEST(full_reset_restores_white_while_script_switch_preserves_both_colors)
{
    M_Begin();
    const int32_t script = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(script, M_STOP, 0, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, script);
    CHECK(Result_Log(M_Load("tint_reset"), LOG_LEVEL_ERROR));
    ANM_VM vm = {};
    vm.color = COLOR_ARGB(0x7f, 0x24, 0x68, 0xac);
    vm.color2 = COLOR_ARGB(0x5a, 0x13, 0x57, 0x9b);
    Anm_InitVm(&vm);
    CHECK_EQ_INT(vm.color, COLOR_WHITE);
    CHECK_EQ_INT(vm.color2, 0);
    Anm_StartScript(&vm, M_SLOT, 0);
    vm.color = COLOR_ARGB(0x7f, 0x24, 0x68, 0xac);
    vm.color2 = COLOR_ARGB(0x5a, 0x13, 0x57, 0x9b);
    Anm_ChangeScript(&vm, M_SLOT, 0);
    CHECK_EQ_INT(vm.color, 0x7f2468ac);
    CHECK_EQ_INT(vm.color2, 0x5a13579b);
    Anm_StartScript(&vm, M_SLOT, 0);
    CHECK_EQ_INT(vm.color, COLOR_WHITE);
    CHECK_EQ_INT(vm.color2, 0);
    M_End();
}
