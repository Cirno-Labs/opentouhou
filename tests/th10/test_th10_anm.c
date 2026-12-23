#include "tests/gfx_recorder.h"
#include "tests/random_reference.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th10/th10_anm_builder.h"
#include "tests/th10/th10_data.h"
#include "th10/anm.h"
#include "th10/data.h"
#include "th10/game_time.h"

#include "core/archive.h"
#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/gfx/texture.h"
#include "core/host/null.h"
#include "core/io/reader.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/random.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define M_SLOT 2
#define M_STOP 63
#define M_LABEL 64
#define M_RETURN 81

static const TH10_DATA_FILE m_Version = { "th10_0100a.ver", "0100a" };
static ANM_BUILDER m_Builder;
static ANM_BUILDER_ANM *m_Anm;
static char *m_Directory;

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
    Th10Data_WriteArchive(m_Directory, &m_Version, 1);
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "test.anm");
    GfxRecorder_Start();
    CHECK(Result_Log(Th10Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Random_Seed(4);
    Anm_Init(&g_HeapAllocator);
    Anm_EffectRandomSeed(7);
    return Anm_Load(M_SLOT, "test.anm");
}

static void M_End(void)
{
    Anm_Shutdown();
    Th10Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

TEST(load_numbers_sprites_and_scripts_per_file)
{
    M_Begin();
    AnmBuilder_End(m_Anm, AnmBuilder_BeginScript(m_Anm, 9));
    CHECK(Result_Log(M_Load("sprites"), LOG_LEVEL_ERROR));
    const ANM_FILE *const file = Anm_GetFile(M_SLOT);
    CHECK_EQ_INT(file->sprite_count, 2);
    CHECK_EQ_INT(file->script_count, 1);
    const ANM_SPRITE *const sprite = &file->sprites[0];
    CHECK(sprite->x0 == 16.0f);
    CHECK(sprite->y1 == 96.0f);
    CHECK(sprite->u1 == 64.0f / 256.0f);
    CHECK(sprite->v0 == 32.0f / 128.0f);
    CHECK_EQ_INT(sprite->texture, ANM_SLOT_TEXTURE(M_SLOT, 0));
    CHECK(Anm_GetFile(M_SLOT + 1) == nullptr);
    M_End();
}

TEST(a_stored_image_smaller_than_its_anm_fills_the_top_left_corner)
{
    M_Begin();
    static uint8_t pixels[64 * 32 * 4];
    memset(pixels, 0xff, sizeof(pixels));
    AnmBuilder_SetImage(
        m_Anm, ANM_TEXTURE_RGBA8, 64, 32, pixels, sizeof(pixels));
    CHECK(Result_Log(M_Load("image"), LOG_LEVEL_ERROR));
    const GFX_TEXTURE *const texture =
        Anm_GetTexture(ANM_SLOT_TEXTURE(M_SLOT, 0));
    CHECK_EQ_INT(GfxTexture_GetWidth(texture), 256);
    CHECK_EQ_INT(GfxTexture_GetHeight(texture), 128);
    const ANM_SPRITE *const sprite = &Anm_GetFile(M_SLOT)->sprites[0];
    CHECK(sprite->y1 == 96.0f);
    CHECK(sprite->v1 == 96.0f / 128.0f);
    M_End();
}

TEST(load_fails_on_a_version_other_than_4)
{
    M_Begin();
    m_Anm->version = 3;
    CHECK(!Result_Log(M_Load("version"), LOG_LEVEL_INFO));
    CHECK(Anm_GetFile(M_SLOT) == nullptr);
    M_End();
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
    CHECK(vm.color != COLOR_WHITE);
    Anm_ChangeScript(&vm, M_SLOT, 1);
    CHECK(!vm.flip_x && vm.scale_x == 1.0f);
    CHECK_EQ_INT(vm.blend_mode, ANM_BLEND_ALPHA);
    CHECK(vm.color == COLOR_WHITE);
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
    // The place goes into the offset, as the original's spawn writes it,
    // and the first step eases the position a tenth of the way from 0.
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
    RandomState_U16(&expected);
    const uint32_t word = RandomState_U16(&expected);
    const float roll = (float)((word << 16) | word);
    const float radius = (roll * (1.0f / 2147483648.0f) - 1.0f) * 8.0f + 80.0f;
    const ANM_RING *const ring = vm.ring;
    CHECK(ring != nullptr);
    CHECK(ring->radii[0] == radius);
    float x = 0.0f;
    float y = 0.0f;
    X87_SinCosScale(-MATH_PI, radius, &x, &y);
    CHECK(ring->vertices[1].pos.x == x + 100.0f);
    CHECK(ring->vertices[0].pos.y == 50.0f);
    vm.on_tick(&vm);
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

TEST(the_lists_step_their_vms_into_layers_and_remove_ended_ones)
{
    M_Begin();
    const int32_t s0 = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(s0, 1, 100, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s0);
    const int32_t s1 = AnmBuilder_BeginScript(m_Anm, 1);
    M_Instr(s1, 88, 0, 0, 0, 0, 0, 0, 0);
    M_Instr(s1, 1, 2, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s1);
    CHECK(Result_Log(M_Load("lists"), LOG_LEVEL_ERROR));
    const ANM_ID a = Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_SLOT, 0, 4);
    const ANM_ID b = Anm_Spawn(ANM_SPAWN_PRIMARY_FRONT, M_SLOT, 0, 4);
    ANM_ID parent = Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_SLOT, 1, 5);
    const ANM_ID ui = Anm_Spawn(ANM_SPAWN_SECONDARY_BACK, M_SLOT, 0, 0);
    CHECK(a != 0 && b == a + 1 && parent > b && ui > parent);
    Anm_UpdatePrimary();
    Anm_UpdateSecondary();
    CHECK(Anm_GetLayer(4) == Anm_Find(b));
    CHECK(Anm_GetLayer(4)->next_in_layer == Anm_Find(a));
    CHECK(Anm_GetLayer(5) != nullptr);
    CHECK(Anm_GetLayer(ANM_LAYER_SECONDARY) == Anm_Find(ui));
    ANM_VM *const child = Anm_Find(parent)->next_child;
    CHECK(child != nullptr && child->layer == 5);
    const ANM_ID child_id = child->id;
    Anm_Remove(&parent);
    CHECK_EQ_INT(parent, 0);
    Anm_UpdatePrimary();
    CHECK(Anm_Find(child_id) == nullptr);
    CHECK(Anm_GetLayer(5) == nullptr);
    M_End();
}

TEST(a_vm_lists_in_the_layer_that_its_step_moves_it_to)
{
    M_Begin();
    const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(s, 68, 1, 0, 6, 0, 0, 0, 0);
    M_Instr(s, 1, 100, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s);
    CHECK(Result_Log(M_Load("layer_move"), LOG_LEVEL_ERROR));
    const ANM_ID id = Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_SLOT, 0, 4);
    CHECK_EQ_INT(Anm_Find(id)->layer, 4);
    Anm_UpdatePrimary();
    CHECK_EQ_INT(Anm_Find(id)->layer, 6);
    CHECK(Anm_GetLayer(6) == Anm_Find(id));
    CHECK(Anm_GetLayer(4) == nullptr);
    M_End();
}

TEST(a_16_bit_effect_draw_steps_the_effect_generator_once)
{
    Anm_EffectRandomSeed(7);
    RANDOM_STATE expected = *g_EffectRandom;
    const int32_t game = g_Random->generated;
    CHECK_EQ_INT(Anm_EffectRandomU16(), RandomReference_U16(&expected));
    CHECK_EQ_INT(g_EffectRandom->seed, expected.seed);
    CHECK_EQ_INT(g_EffectRandom->generated, 1);
    CHECK_EQ_INT(g_Random->generated, game);
}

TEST(a_cached_load_keeps_the_file_in_its_slot)
{
    M_Begin();
    CHECK(Result_Log(M_Load("cached"), LOG_LEVEL_ERROR));
    const ANM_FILE *const file = Anm_GetFile(M_SLOT);
    CHECK(Result_Log(Anm_LoadCached(M_SLOT, "missing.anm"), LOG_LEVEL_ERROR));
    CHECK(Anm_GetFile(M_SLOT) == file);
    CHECK_EQ_INT(Anm_GetFile(M_SLOT)->sprite_count, 2);
    CHECK(
        !Result_Log(Anm_LoadCached(M_SLOT + 1, "missing.anm"), LOG_LEVEL_INFO));
    CHECK(Anm_GetFile(M_SLOT + 1) == nullptr);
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

TEST(an_interrupt_reaches_a_vm_and_its_children)
{
    M_Begin();
    const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(s, M_STOP, 0, 0, 0, 0, 0, 0, 0);
    M_Instr(s, M_LABEL, 0, 0, 4, 0, 0, 0, 0);
    M_Instr(s, 6, 0, 1, 10000, 7, 0, 0, 0);
    M_Instr(s, M_STOP, 0, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s);
    CHECK(Result_Log(M_Load("interrupt_tree"), LOG_LEVEL_ERROR));
    const ANM_ID parent = Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_SLOT, 0, 4);
    const ANM_ID child =
        Anm_SpawnChild(Anm_Find(parent), ANM_SPAWN_PRIMARY_BACK, 0);
    Anm_Interrupt(parent, 4);
    CHECK_EQ_INT(Anm_Find(parent)->pending_interrupt, 4);
    CHECK_EQ_INT(Anm_Find(child)->pending_interrupt, 4);
    CHECK_EQ_INT(Anm_Find(parent)->int_vars[0], 0);
    // A child passes it to no one, and stepping shows it at once.
    Anm_Find(parent)->pending_interrupt = 0;
    Anm_Find(child)->pending_interrupt = 0;
    Anm_InterruptNow(child, 4);
    CHECK_EQ_INT(Anm_Find(parent)->pending_interrupt, 0);
    CHECK_EQ_INT(Anm_Find(child)->int_vars[0], 7);
    Anm_InterruptNow(parent, 4);
    CHECK_EQ_INT(Anm_Find(parent)->int_vars[0], 7);
    Anm_Interrupt(0, 4);
    M_End();
}

TEST(placing_a_vm_moves_its_children_but_placing_a_child_moves_it_alone)
{
    M_Begin();
    const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(s, M_STOP, 0, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s);
    CHECK(Result_Log(M_Load("place_at"), LOG_LEVEL_ERROR));
    const ANM_ID parent = Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_SLOT, 0, 4);
    const ANM_ID child =
        Anm_SpawnChild(Anm_Find(parent), ANM_SPAWN_PRIMARY_BACK, 0);
    const VEC3 pos = { 10.0f, 20.0f, 0.0f };
    Anm_PlaceAt(Anm_Find(parent), pos);
    CHECK(Anm_Find(parent)->pos_offset.x == 10.0f);
    CHECK(Anm_Find(child)->pos_offset.y == 20.0f);
    CHECK(Anm_Find(parent)->pos.x == 0.0f);
    const VEC3 other = { 30.0f, 40.0f, 0.0f };
    Anm_PlaceAt(Anm_Find(child), other);
    CHECK(Anm_Find(child)->pos_offset.x == 30.0f);
    CHECK(Anm_Find(parent)->pos_offset.x == 10.0f);
    M_End();
}

TEST(removing_or_freeing_a_file_removes_the_vms_that_run_it)
{
    M_Begin();
    const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(s, 3, 0, 0, 0, 0, 0, 0, 0);
    M_Instr(s, 1, 100, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s);
    CHECK(Result_Log(M_Load("remove_file"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Anm_Load(M_SLOT + 1, "test.anm"), LOG_LEVEL_ERROR));
    const ANM_ID kept = Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_SLOT + 1, 0, 4);
    const ANM_ID removed = Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_SLOT, 0, 4);
    const ANM_ID ui = Anm_Spawn(ANM_SPAWN_SECONDARY_BACK, M_SLOT, 0, 0);
    Anm_UpdatePrimary();
    Anm_UpdateSecondary();
    Anm_RemoveFile(M_SLOT);
    CHECK(Anm_Find(removed)->removing && Anm_Find(ui)->removing);
    CHECK(!Anm_Find(kept)->removing);
    Anm_UpdatePrimary();
    Anm_UpdateSecondary();
    CHECK(Anm_Find(removed) == nullptr && Anm_Find(ui) == nullptr);
    CHECK(Anm_GetLayer(4) == Anm_Find(kept));
    CHECK(Anm_GetFile(M_SLOT) != nullptr);
    // A freed file's VMs are neither drawn nor stepped again.
    const ANM_ID freed = Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_SLOT, 0, 4);
    Anm_Find(kept)->pos = (VEC3) { 100.0f, 100.0f, 0.0f };
    Anm_Find(freed)->pos = (VEC3) { 200.0f, 100.0f, 0.0f };
    Anm_UpdatePrimary();
    Anm_Free(M_SLOT);
    CHECK(Anm_GetFile(M_SLOT) == nullptr);
    const ANM_CAMERA camera = {
        .view = Anm_GetScreenView((VIEWPORT) { 0, 0, 640, 480, 0.0f, 1.0f }, 1),
    };
    Anm_SetCamera(&camera);
    Anm_ResetColorModulation();
    const ANM_DRAW draw = Anm_GetScreenDraw();
    Gfx_BeginTick((GFX_COLOR) {});
    Anm_DrawLayer(4, &draw);
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    CHECK(GfxRecorder_Quad(0)->vertices[0].position.x < 150.0f);
    Anm_UpdatePrimary();
    CHECK(Anm_Find(freed) == nullptr);
    CHECK(Anm_GetLayer(4) == Anm_Find(kept));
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

static const char *M_GetRetailDir(void)
{
    const char *const dir = getenv("TH10_DATA");
    if (dir == nullptr || dir[0] == '\0') {
        TEST_SKIP("TH10_DATA names no folder of th10 1.00a");
    }
    return dir;
}

TEST(every_retail_anm_loads_and_runs_all_its_scripts)
{
    const char *const dir = M_GetRetailDir();
    char path[1024];
    snprintf(path, sizeof(path), "%s/th10.dat", dir);
    READER file;
    CHECK(Result_Log(Reader_OpenFile(&file, path), LOG_LEVEL_ERROR));
    ARCHIVE *archive;
    CHECK(Result_Log(
        Archive_Open(&g_DataFormat, &file, &g_HeapAllocator, &archive),
        LOG_LEVEL_ERROR));
    GfxRecorder_Start();
    CHECK(Result_Log(NullHost_OpenFiles(dir, nullptr), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Data_Mount(), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Anm_Init(&g_HeapAllocator);
    int32_t files = 0;
    for (int32_t i = 0; i < Archive_GetCount(archive); i++) {
        const char *const name =
            ArchiveEntry_GetName(Archive_GetEntry(archive, i));
        const size_t length = strlen(name);
        if (length < 4 || strcmp(name + length - 4, ".anm") != 0) {
            continue;
        }
        files++;
        CHECK(Result_Log(Anm_Load(0, name), LOG_LEVEL_ERROR));
        const ANM_FILE *const anm = Anm_GetFile(0);
        for (int32_t s = 0; s < anm->script_count; s++) {
            Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, 0, s, s % ANM_LAYER_COUNT);
        }
        for (int32_t frame = 0; frame < 8; frame++) {
            Anm_UpdatePrimary();
        }
        Anm_Shutdown();
        Anm_Init(&g_HeapAllocator);
    }
    printf("%d ANM files\n", files);
    CHECK(files > 0);
    Anm_Shutdown();
    NullHost_CloseFiles();
    GfxRecorder_Stop();
    Archive_Close(archive);
}
