#include "tests/gfx_recorder.h"
#include "tests/random_reference.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th08/fakes/fake.h"
#include "tests/th08/th08_anm_builder.h"
#include "tests/th08/th08_data.h"
#include "th08/anm.h"
#include "th08/data.h"
#include "th08/effect_pool.h"
#include "th08/game_time.h"
#include "th08/player.h"
#include "th08/playfield.h"
#include "th08/session.h"
#include "th08/settings.h"
#include "th08/stage.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/chain.h"
#include "stg/random.h"

#include <string.h>

#define I(x) { .i = (x) }
#define F(x) { .f = (x) }
#define INSTR(op_, time_, ...)                                                 \
    {                                                                          \
        .opcode = (op_),                                                       \
        .time = (time_),                                                       \
        .args = { __VA_ARGS__ },                                               \
    }
// An instruction that writes the variable its first argument names.
#define SET(op_, ...)                                                          \
    {                                                                          \
        .opcode = (op_),                                                       \
        .param_mask = 1,                                                       \
        .args = { __VA_ARGS__ },                                               \
    }
#define M_SPRITE 3
#define M_SPRITE_OP 3
#define M_POS_OP 6
#define M_SCALE_OP 7
#define M_INT_VAR_OP 37
#define M_FLOAT_VAR_OP 38
#define M_END_OP -1
#define M_INT_VAR0 10000
#define M_INT_VAR1 10001
#define M_FLOAT_VAR1 10005.0f

static const TH08_DATA_FILE m_Version = { "th08_0100d.ver", "0100d" };
static const VEC3 m_Origin = { 100.0f, 200.0f, 0.0f };
static char *m_Directory;

// Runs until frame 1000.
static ANM_INSTR m_LongInstrs[] = {
    INSTR(M_SPRITE_OP, 0, I(M_SPRITE)),
    INSTR(M_END_OP, 1000),
};

// Ends at frame 2.
static ANM_INSTR m_ShortInstrs[] = {
    INSTR(M_SPRITE_OP, 0, I(M_SPRITE)),
    INSTR(M_END_OP, 2),
};

static ANM_INSTR m_AddInstrs[] = {
    INSTR(M_SPRITE_OP, 0, I(M_SPRITE)),
    INSTR(16, 0, I(1)),
    INSTR(M_END_OP, 1000),
};

// Shapes a ring: 8 wide, radius 50, y radius 20, 6 segments and 2 waves.
static ANM_INSTR m_RingInstrs[] = {
    INSTR(M_SPRITE_OP, 0, I(M_SPRITE)),
    INSTR(M_SCALE_OP, 0, F(8.0f), F(1.0f)),
    INSTR(M_POS_OP, 0, F(50.0f), F(20.0f), F(0.0f)),
    SET(M_INT_VAR_OP, I(M_INT_VAR0), I(6)),
    SET(M_INT_VAR_OP, I(M_INT_VAR1), I(2)),
    SET(M_FLOAT_VAR_OP, F(M_FLOAT_VAR1), F(30.0f)),
    INSTR(M_END_OP, 1000),
};

static ANM_SCRIPT m_Long = { m_LongInstrs, 2, 0 };
static ANM_SCRIPT m_Short = { m_ShortInstrs, 2, 0 };
static ANM_SCRIPT m_Add = { m_AddInstrs, 3, 0 };
static ANM_SCRIPT m_Ring = { m_RingInstrs, 7, 0 };

static void M_WriteAnm(const char *const name)
{
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 64, 64, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 8.0f, 8.0f);
    AnmBuilder_End(anm, AnmBuilder_BeginScript(anm, 0));
    AnmBuilder_WriteFile(&builder, m_Directory, name);
}

// Returns the script number of an effect script in etama.anm.
static int32_t M_Script(const int32_t script)
{
    return EFFECT_FIRST_SCRIPT + script;
}

// Installs a script that runs for 1000 frames at every script number of
// the effect types, and a sprite for it.
static void M_Setup(const char *const case_name, const int32_t stage)
{
    Playfield_Reset();
    Session_Reset();
    memset(&fake_PlayerState, 0, sizeof(fake_PlayerState));
    memset(&fake_Stage, 0, sizeof(fake_Stage));
    SETTINGS settings = *g_Settings;
    settings.effects_quality = 2;
    Settings_Set(&settings);
    GfxRecorder_Start();
    GameTime_Resume();
    m_Directory = TestDir_Prepare(case_name);
    Th08Data_WriteArchive(m_Directory, &m_Version, 1);
    Th08Data_WriteMusic(m_Directory, nullptr, 0);
    M_WriteAnm("eff01.anm");
    M_WriteAnm("eff04a.anm");
    M_WriteAnm("eff09al.anm");
    CHECK(Result_Log(Th08Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    Random_Seed(99);
    Anm_Init(&g_HeapAllocator);
    CHECK(Result_Log(
        Anm_CreateTexture(0, 256, 256, ANM_TEXTURE_RGBA8), LOG_LEVEL_ERROR));
    const ANM_SPRITE sprite = {
        .slot = 0,
        .x1 = 16.0f,
        .y1 = 16.0f,
        .texture_width = 256.0f,
        .texture_height = 256.0f,
        .u1 = 0.0625f,
        .v1 = 0.0625f,
        .width = 16.0f,
        .height = 16.0f,
        .scale_x = 1.0f,
        .scale_y = 1.0f,
    };
    Anm_SetSpriteEntry(M_SPRITE, &sprite);
    for (int32_t i = 0; i <= 104; i++) {
        Anm_SetScriptEntry(M_Script(i), &m_Long);
    }
    Chain_Init();
    Session_SetStage(stage);
    Playfield_Update();
    Playfield_SetViewport(true);
    CHECK(Result_Log(EffectPool_Register(), LOG_LEVEL_ERROR));
}

static void M_Teardown(void)
{
    Chain_Shutdown();
    Anm_Shutdown();
    Th08Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

// Looks along +z from far behind the origin, so petals stay in view.
static void M_SetCamera(void)
{
    STAGE_CAMERA *const camera = &fake_Stage.state.camera.current;
    camera->eye = (VEC3) { 0.0f, 0.0f, -10000.0f };
    camera->at = (VEC3) { 0.0f, 0.0f, 4000.0f };
    camera->up = (VEC3) { 0.0f, 1.0f, 0.0f };
    camera->dir = (VEC3) { 0.0f, 0.0f, 1.0f };
    camera->right = (VEC3) { 1.0f, 0.0f, 0.0f };
    const GFX_VIEW view = {
        .view = Mat4_LookAtLH(
            camera->eye, Vec3_Add(camera->eye, camera->at), camera->up),
        .projection =
            Mat4_PerspectiveFovLH(0.5f, 640.0f / 480.0f, 1.0f, 20000.0f),
        .viewport = { 0, 0, 640, 480, 0, 1 },
        .id = ANM_VIEW_STAGE,
    };
    Anm_SetCameras(&view, &view, camera->right);
    Anm_SetCamera(ANM_CAMERA_STAGE);
}

static void M_Tick(void)
{
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    EffectPool_DrawPetals();
    Gfx_EndTick();
}

// Holds a petal still where M_SetCamera looks.
static void M_HoldInView(EFFECT *const effect)
{
    effect->true_pos = (VEC3) { 0.0f, 0.0f, -8000.0f };
    effect->step = (VEC3) {};
    effect->acceleration = (VEC3) {};
}

TEST(registering_loads_the_stage_effects_and_two_spell_backgrounds)
{
    M_Setup("register", STAGE_4A);
    CHECK(Anm_GetScript(EFFECT_STAGE_FIRST_SCRIPT) != nullptr);
    CHECK_EQ_INT(fake_Stage.state.spell_background.count, 2);
    CHECK_EQ_INT(fake_Stage.state.spell_background.offset, 0);
    EffectPool_Remove();
    CHECK(Anm_GetScript(EFFECT_STAGE_FIRST_SCRIPT) == nullptr);
    M_Teardown();
}

TEST(a_last_spell_practice_loads_the_cards_effects)
{
    M_Setup("last_spell", STAGE_4A);
    EffectPool_Remove();
    Session_SetSpellCardPractice(0xda);
    CHECK(Result_Log(EffectPool_Register(), LOG_LEVEL_ERROR));
    CHECK(Anm_GetScript(EFFECT_STAGE_FIRST_SCRIPT) != nullptr);
    M_Teardown();
}

TEST(spawn_returns_the_last_effect_started)
{
    M_Setup("spawn", STAGE_1);
    EFFECT *const effect = EffectPool_Spawn(
        EFFECT_EXPLOSION, m_Origin, 3, COLOR_ARGB(0x80, 0xff, 0xff, 0xff));
    CHECK(effect->active);
    CHECK(effect->pos.x == 100.0f && effect->pos.y == 200.0f);
    CHECK(effect->vm.color == COLOR_ARGB(0x80, 0xff, 0xff, 0xff));
    CHECK(effect->vm.script == Anm_GetScript(M_Script(28)));
    CHECK(effect->vm.z_write_off);
    CHECK_EQ_INT(effect->draw_list, 0);
    M_Teardown();
}

TEST(a_spawn_clears_what_the_slot_held)
{
    M_Setup("spawn_clears", STAGE_1);
    EFFECT *const old = EffectPool_Spawn(EFFECT_EXPLOSION, m_Origin, 1, 0);
    old->acceleration.z = 4.0f;
    old->near = true;
    old->active = false;
    for (int32_t i = 1; i < EFFECT_COUNT; i++) {
        EffectPool_Spawn(EFFECT_SHOCKWAVE, m_Origin, 1, 0);
    }
    EFFECT *const effect = EffectPool_Spawn(EFFECT_SPARK, m_Origin, 1, 0);
    CHECK(effect == old);
    CHECK(effect->acceleration.z == 0.0f);
    CHECK(!effect->near);
    M_Teardown();
}

TEST(a_moving_spawn_keeps_its_velocity_and_depth_writes)
{
    M_Setup("moving", STAGE_1);
    const VEC3 velocity = { 1.0f, 2.0f, 3.0f };
    EFFECT *const effect =
        EffectPool_SpawnMoving(EFFECT_SPARK, m_Origin, velocity, 1, 0);
    CHECK(effect->velocity.x == 1.0f && effect->velocity.z == 3.0f);
    CHECK(!effect->vm.z_write_off);
    CHECK(EffectPool_Spawn(EFFECT_SPARK, m_Origin, 1, 0)->velocity.x == 0.0f);
    M_Teardown();
}

TEST(a_full_pool_returns_a_spare_that_never_runs)
{
    M_Setup("full", STAGE_1);
    EFFECT *const reserved = EffectPool_SpawnReserved(
        EFFECT_SPELL_CIRCLE, m_Origin, EFFECT_RESERVED_COUNT - 1, 0);
    for (int32_t i = 0; i < EFFECT_COUNT; i++) {
        EFFECT *const effect =
            EffectPool_Spawn(EFFECT_SHOCKWAVE, m_Origin, 1, 0);
        CHECK(effect->active && effect != reserved);
    }
    EFFECT *const spare = EffectPool_Spawn(EFFECT_SHOCKWAVE, m_Origin, 1, 0);
    CHECK(!spare->active);
    CHECK(spare != reserved);
    Chain_RunCalc();
    CHECK(!spare->active);
    CHECK(reserved->active);
    M_Teardown();
}

TEST(in_order_spawns_take_their_own_slots_and_keep_old_fields)
{
    M_Setup("in_order", STAGE_1);
    EFFECT *const first = EffectPool_SpawnInOrder(EFFECT_SPARK, m_Origin, 1, 0);
    EFFECT *const second =
        EffectPool_SpawnInOrder(EFFECT_SPARK, m_Origin, 1, 0);
    CHECK(second == first + 1);
    CHECK(!first->vm.z_write_off);
    first->near = true;
    first->acceleration.z = 4.0f;
    first->active = false;
    EFFECT *const again =
        EffectPool_SpawnInOrder(EFFECT_SHOCKWAVE, m_Origin, 1, 0);
    CHECK(again == first);
    CHECK(again->near);
    CHECK(again->acceleration.z == 4.0f);
    for (int32_t i = 1; i < EFFECT_IN_ORDER_COUNT; i++) {
        EffectPool_SpawnInOrder(EFFECT_SPARK, m_Origin, 1, 0);
    }
    CHECK(!EffectPool_SpawnInOrder(EFFECT_SPARK, m_Origin, 1, 0)->active);
    M_Teardown();
}

TEST(a_reserved_spawn_restarts_its_slot)
{
    M_Setup("reserved", STAGE_1);
    EFFECT *const first =
        EffectPool_SpawnReserved(EFFECT_SPELL_CIRCLE, m_Origin, 2, 1);
    Chain_RunCalc();
    EFFECT *const second = EffectPool_SpawnReservedMoving(
        EFFECT_SHOCKWAVE, m_Origin, (VEC3) { 7.0f, 0.0f, 0.0f }, 2, 2);
    CHECK(first == second);
    CHECK_EQ_INT(second->type, EFFECT_SHOCKWAVE);
    CHECK_EQ_INT(second->timer.current, 0);
    CHECK(second->vm.color == 2);
    CHECK(second->velocity.x == 7.0f);
    CHECK(second->vm.z_write_off);
    M_Teardown();
}

TEST(an_effect_ends_with_its_script)
{
    M_Setup("ends", STAGE_1);
    Anm_SetScriptEntry(M_Script(28), &m_Short);
    EFFECT *const effect = EffectPool_Spawn(EFFECT_EXPLOSION, m_Origin, 1, 0);
    Chain_RunCalc();
    CHECK(effect->active);
    Chain_RunCalc();
    CHECK(!effect->active);
    M_Teardown();
}

TEST(timers_run_at_the_game_speed)
{
    M_Setup("speed", STAGE_1);
    EFFECT *const effect = EffectPool_Spawn(EFFECT_EXPLOSION, m_Origin, 1, 0);
    GameTime_SlowDown(0.5f);
    Chain_RunCalc();
    CHECK_EQ_INT(effect->timer.current, 0);
    CHECK(effect->timer.sub_frame == 0.5f);
    Chain_RunCalc();
    CHECK_EQ_INT(effect->timer.current, 1);
    M_Teardown();
}

TEST(the_deathbomb_freeze_holds_all_but_the_effects_that_always_update)
{
    M_Setup("freeze", STAGE_1);
    EFFECT *const held = EffectPool_Spawn(EFFECT_EXPLOSION, m_Origin, 1, 0);
    EFFECT *const running = EffectPool_Spawn(EFFECT_EXPLOSION, m_Origin, 1, 0);
    running->always_updates = true;
    Session_SetDeathbombFreeze(true);
    Chain_RunCalc();
    Chain_RunCalc();
    CHECK_EQ_INT(held->timer.current, 0);
    CHECK_EQ_INT(running->timer.current, 2);
    Session_SetDeathbombFreeze(false);
    Chain_RunCalc();
    CHECK_EQ_INT(held->timer.current, 1);
    M_Teardown();
}

TEST(a_drift_picks_its_step_at_spawn_scaled_by_the_game_speed)
{
    M_Setup("drift", STAGE_1);
    GameTime_SlowDown(0.5f);
    RANDOM_STATE expected = *g_Random;
    EFFECT *effects[32];
    for (int32_t i = 0; i < 32; i++) {
        effects[i] = EffectPool_Spawn(EFFECT_PARTICLE + 5, m_Origin, 1, 0);
    }
    // D3DX divides a vector by multiplying with the reciprocal, which
    // rounds differently from a division for some of these values.
    const float reciprocal = 1.0f / 19.0f;
    for (int32_t i = 0; i < 32; i++) {
        const float x =
            (RandomReference_F32(&expected) * 256.0f - 128.0f) / 12.0f;
        const float y =
            (RandomReference_F32(&expected) * 256.0f - 128.0f) / 12.0f;
        CHECK(effects[i]->step.x == x * 0.5f);
        CHECK(effects[i]->step.y == y * 0.5f);
        CHECK(effects[i]->acceleration.x == -x * reciprocal * 0.5f);
        CHECK(effects[i]->acceleration.y == -y * reciprocal * 0.5f);
    }
    CHECK(g_Random->seed == expected.seed);
    const float x = effects[0]->step.x;
    const float ax = effects[0]->acceleration.x;
    Chain_RunCalc();
    CHECK(effects[0]->pos.x == 100.0f + x);
    CHECK(effects[0]->step.x == x + ax);
    CHECK(g_Random->seed == expected.seed);
    M_Teardown();
}

TEST(a_fast_drift_slows_over_twenty_frames)
{
    M_Setup("drift_fast", STAGE_1);
    RANDOM_STATE expected = *g_Random;
    EFFECT *const effect = EffectPool_Spawn(EFFECT_BOMB_SPARK, m_Origin, 1, 0);
    const float x =
        (RandomReference_F32(&expected) * 256.0f - 128.0f) * 4.0f / 33.0f;
    CHECK(effect->step.x == x);
    CHECK(effect->acceleration.x == -x * (1.0f / 20.0f));
    M_Teardown();
}

TEST(an_orbit_stays_at_z_zero_and_fades_out_over_sixteen_frames)
{
    M_Setup("orbit", STAGE_1);
    EFFECT *const effect =
        EffectPool_Spawn(EFFECT_ORBIT, m_Origin, 1, COLOR_WHITE);
    CHECK_EQ_INT(effect->draw_list, 2);
    effect->origin = (VEC3) { 100.0f, 200.0f, 5.0f };
    effect->axis = (VEC3) { 0.0f, 1.0f, 1.0f };
    effect->radius = 10.0f;
    effect->angle = 1.0f;
    Chain_RunCalc();
    CHECK(effect->active);
    CHECK(effect->pos.z == 0.0f);
    effect->fade_out = true;
    for (int i = 0; i < 15; i++) {
        Chain_RunCalc();
        CHECK(effect->active);
    }
    CHECK(effect->vm.color >> 24 == (uint32_t)(1.0f / 16.0f * 255.0f));
    Chain_RunCalc();
    CHECK(!effect->active);
    M_Teardown();
}

TEST(a_charge_comes_in_at_z_zero)
{
    M_Setup("charge", STAGE_1);
    RANDOM_STATE expected = *g_Random;
    const VEC3 pos = { 100.0f, 200.0f, 5.0f };
    EFFECT *const effect = EffectPool_Spawn(EFFECT_CHARGE, pos, 1, 0);
    const float angle = RandomReference_F32(&expected) * MATH_TWO_PI - MATH_PI;
    CHECK(effect->origin.z == 0.0f);
    CHECK(effect->axis.x == X87_Cos(angle));
    Chain_RunCalc();
    Chain_RunCalc();
    const float distance = 256.0f - 1.0f * 256.0f / 60.0f;
    CHECK(effect->pos.x == effect->axis.x * distance + 100.0f);
    CHECK(effect->pos.z == 0.0f);
    M_Teardown();
}

TEST(a_burst_goes_out_at_the_angle_of_its_velocity)
{
    M_Setup("burst", STAGE_1);
    RANDOM_STATE expected = *g_Random;
    EFFECT *const effect = EffectPool_SpawnMoving(
        EFFECT_BURST, m_Origin, (VEC3) { 1.0f, 0.0f, 0.0f }, 1, 0);
    const float length = RandomReference_F32(&expected) * 1.5f + 1.0f;
    CHECK(g_Random->seed == expected.seed);
    CHECK(effect->axis.x == X87_Cos(1.0f) * length);
    CHECK(effect->axis.y == X87_Sin(1.0f) * length);
    for (int i = 0; i < 46; i++) {
        Chain_RunCalc();
    }
    float f = 45.0f / 90.0f;
    f = 1.0f - (1.0f - f) * (1.0f - f);
    CHECK(effect->pos.x == effect->axis.x * f * 128.0f + 100.0f);
    M_Teardown();
}

TEST(a_move_out_starts_256_away_facing_its_angle)
{
    M_Setup("move_out", STAGE_1);
    EFFECT *const effect = EffectPool_SpawnMoving(
        EFFECT_MOVE_OUT, m_Origin, (VEC3) { 0.5f, 0.0f, 0.0f }, 1, 0);
    float x = 0.0f;
    float y = 0.0f;
    X87_SinCosScale(0.5f, 256.0f, &x, &y);
    CHECK(effect->pos.x == 100.0f + x);
    CHECK(effect->pos.y == 200.0f + y);
    CHECK(effect->vm.rotation.z == Angle_AddNormalize(0.5f, MATH_HALF_PI));
    M_Teardown();
}

TEST(a_player_aura_follows_the_player_until_its_script_ends)
{
    M_Setup("aura", STAGE_1);
    Anm_SetScriptEntry(M_Script(54), &m_Short);
    EFFECT *const effect =
        EffectPool_SpawnReserved(EFFECT_PLAYER_AURA, m_Origin, 2, 0);
    fake_PlayerState.pos = (VEC3) { 5.0f, 6.0f, 0.0f };
    Chain_RunCalc();
    CHECK(effect->pos.x == 5.0f && effect->pos.y == 6.0f);
    Chain_RunCalc();
    CHECK(!effect->active);
    M_Teardown();
}

TEST(play_area_lists_draw_offset_with_additive_ones_last)
{
    M_Setup("lists", STAGE_1);
    Anm_SetScriptEntry(M_Script(28), &m_Add);
    Playfield_ResetArea();
    EFFECT *const add =
        EffectPool_Spawn(EFFECT_EXPLOSION, m_Origin, 1, COLOR_WHITE);
    EFFECT *const normal = EffectPool_Spawn(
        EFFECT_SHOCKWAVE, (VEC3) { 300.0f, 200.0f, 0.0f }, 1, COLOR_WHITE);
    normal->vm.pos_offset = (VEC3) { 1.0f, 2.0f, 0.5f };
    Chain_RunCalc();
    M_Tick();
    CHECK(add->vm.pos.x == 132.0f && add->vm.pos.y == 216.0f);
    CHECK(add->vm.pos.z == 0.07f);
    CHECK(normal->vm.pos.x == 333.0f && normal->vm.pos.y == 218.0f);
    CHECK(normal->vm.pos.z == 0.07f + 0.5f);
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 2);
    CHECK(GfxRecorder_Quad(0)->vertices[0].position.x > 300.0f);
    CHECK(GfxRecorder_Quad(1)->vertices[0].position.x < 300.0f);
    M_Teardown();
}

TEST(a_petal_starts_around_the_camera_and_falls_through_its_view)
{
    M_Setup("petal", STAGE_1);
    M_SetCamera();
    GameTime_SlowDown(0.5f);
    RANDOM_STATE expected = *g_Random;
    EFFECT *const effect = EffectPool_SpawnMoving(
        EFFECT_PETAL, m_Origin, (VEC3) { 0.0f, 0.0f, 0.5f }, 1, 0);
    const float x = RandomReference_F32(&expected) * 120.0f - 60.0f;
    RandomReference_F32(&expected);
    const float z = RandomReference_F32(&expected) * 100.0f - 100.0f;
    const float step_x = RandomReference_F32(&expected) * 0.06f - 0.03f;
    RandomReference_F32(&expected);
    const float step_z = RandomReference_F32(&expected) * 0.1f + 0.03f + 0.5f;
    RandomReference_F32(&expected);
    RandomReference_F32(&expected);
    const float spin = RandomReference_F32(&expected) * MATH_TWO_PI - MATH_PI;
    CHECK(effect->true_pos.x == 0.0f + x + 0.0f);
    CHECK(effect->true_pos.z == -6000.0f + (z + -2000.0f));
    CHECK(effect->step.x == step_x * 0.5f);
    CHECK(effect->step.z == step_z * 0.5f);
    CHECK(effect->vm.rotation.z == spin);
    CHECK_EQ_INT(effect->draw_list, 1);
    RandomReference_F32(&expected);
    CHECK(g_Random->seed == expected.seed);
    M_HoldInView(effect);
    Chain_RunCalc();
    CHECK(effect->active);
    effect->true_pos.z = -1.0f;
    effect->acceleration = (VEC3) { 0.0f, 0.0f, 1.0f };
    Chain_RunCalc();
    CHECK(!effect->active);
    M_Teardown();
}

TEST(a_petal_out_of_the_camera_view_ends)
{
    M_Setup("petal_view", STAGE_1);
    M_SetCamera();
    EFFECT *const effect = EffectPool_Spawn(EFFECT_PETAL, m_Origin, 1, 0);
    effect->true_pos = (VEC3) { 3000.0f, 0.0f, -9000.0f };
    Chain_RunCalc();
    CHECK(!effect->active);
    M_Teardown();
}

TEST(a_boss_petal_draws_from_the_signed_generator)
{
    M_Setup("boss_petal", STAGE_1);
    M_SetCamera();
    RANDOM_STATE expected = *g_Random;
    EFFECT *const effect = EffectPool_SpawnMoving(
        EFFECT_BOSS_PETAL, m_Origin, (VEC3) { 0.0f, 0.25f, 0.0f }, 1, 0);
    const float x =
        ((float)RandomReference_U32(&expected) / 2147483648.0f - 1.0f) * 60.0f;
    const float y =
        ((float)RandomReference_U32(&expected) / 2147483648.0f - 1.0f) * 100.0f;
    CHECK(effect->true_pos.x == 0.0f + x + 0.0f);
    CHECK(effect->true_pos.y == y - 50.0f + 0.0f);
    CHECK(effect->acceleration.z == -0.0003f);
    CHECK(effect->vm.pos_offset.x == -9999.0f);
    CHECK_EQ_INT(effect->draw_list, 1);
    M_Teardown();
}

TEST(a_boss_petal_takes_the_stage_color_scale)
{
    M_Setup("boss_petal_color", STAGE_1);
    M_SetCamera();
    fake_Stage.state.color_scale.vm.color = COLOR_ARGB(0x80, 0x80, 0x40, 0xff);
    EFFECT *const effect = EffectPool_Spawn(
        EFFECT_BOSS_PETAL, m_Origin, 1, COLOR_ARGB(0xff, 0x80, 0xff, 0x10));
    M_HoldInView(effect);
    Chain_RunCalc();
    CHECK(effect->active);
    CHECK(effect->vm.use_color2);
    CHECK(effect->vm.color2 == COLOR_ARGB(0x7f, 0x40, 0x3f, 0x0f));
    EFFECT *const high =
        EffectPool_Spawn(EFFECT_BOSS_PETAL_HIGH, m_Origin, 1, COLOR_WHITE);
    M_HoldInView(high);
    Chain_RunCalc();
    CHECK(!high->vm.use_color2);
    M_Teardown();
}

TEST(a_boss_petal_drifts_away_from_the_player_as_drawn)
{
    M_Setup("boss_petal_drift", STAGE_1);
    M_SetCamera();
    EFFECT *const effect =
        EffectPool_Spawn(EFFECT_BOSS_PETAL, m_Origin, 1, COLOR_WHITE);
    M_HoldInView(effect);
    Chain_RunCalc();
    M_Tick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    CHECK(effect->vm.move_to.x == 0.0f && effect->vm.move_to.y == 0.0f);
    // The petal draws at the center of the screen, (320, 240).
    fake_PlayerState.pos =
        (VEC3) { 320.0f - 32.0f - 10.0f, 240.0f - 16.0f, 0.0f };
    M_Tick();
    CHECK(effect->vm.move_to.x > 0.19f && effect->vm.move_to.x < 0.21f);
    CHECK(effect->vm.move_to.y > -0.01f && effect->vm.move_to.y < 0.01f);
    M_Teardown();
}

TEST(offsetting_moves_the_boss_petals_even_when_inactive)
{
    M_Setup("offset", STAGE_1);
    M_SetCamera();
    EFFECT *const petal = EffectPool_Spawn(EFFECT_BOSS_PETAL, m_Origin, 1, 0);
    EFFECT *const other = EffectPool_Spawn(EFFECT_PETAL, m_Origin, 1, 0);
    const VEC3 a = petal->true_pos;
    const VEC3 b = other->true_pos;
    petal->active = false;
    EffectPool_OffsetPetals((VEC3) { 1.0f, 2.0f, 4.0f });
    CHECK(petal->true_pos.x == a.x + 1.0f && petal->true_pos.z == a.z + 4.0f);
    CHECK(other->true_pos.x == b.x && other->true_pos.y == b.y);
    M_Teardown();
}

TEST(petals_draw_by_the_effects_quality)
{
    M_Setup("petal_quality", STAGE_1);
    M_SetCamera();
    M_HoldInView(EffectPool_Spawn(EFFECT_PETAL, m_Origin, 1, COLOR_WHITE));
    Chain_RunCalc();
    M_Tick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    SETTINGS settings = *g_Settings;
    settings.effects_quality = 1;
    Settings_Set(&settings);
    M_Tick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 0);
    settings = *g_Settings;
    settings.effects_quality = 0;
    Settings_Set(&settings);
    M_Tick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 0);
    M_Teardown();
}

TEST(draw_list_four_draws_in_place_with_the_petals)
{
    M_Setup("sparkle", STAGE_1);
    EFFECT *const effect = EffectPool_Spawn(
        EFFECT_STAGE_SPARKLE, (VEC3) { 100.0f, 50.0f, 0.0f }, 1, COLOR_WHITE);
    effect->draw_list = 4;
    Chain_RunCalc();
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 0);
    M_Tick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    CHECK(effect->vm.pos.x == 100.0f && effect->vm.pos.y == 50.0f);
    M_Teardown();
}

TEST(a_ring_takes_its_shape_from_its_velocity_then_its_script)
{
    M_Setup("ring", STAGE_1);
    Anm_SetScriptEntry(M_Script(88), &m_Ring);
    EFFECT *const effect = EffectPool_SpawnMoving(
        EFFECT_RING, m_Origin, (VEC3) { 0.5f, 40.0f, 6.0f }, 1, COLOR_WHITE);
    CHECK(effect->angle == 0.5f);
    CHECK(effect->radius == 40.0f);
    CHECK(effect->ring.width == 6.0f);
    CHECK_EQ_INT(effect->ring.segments, 0x18);
    Chain_RunCalc();
    CHECK(effect->ring.width == 8.0f);
    CHECK(effect->radius == 50.0f);
    CHECK(effect->ring.radius_y == 0.0f);
    M_Tick();
    // A strip of 0x18 segments draws one quad for each.
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 0x18);
    M_Teardown();
}

TEST(a_full_ring_takes_its_segments_and_waves_from_its_script)
{
    M_Setup("ring_full", STAGE_1);
    Anm_SetScriptEntry(M_Script(81), &m_Ring);
    EFFECT *const effect =
        EffectPool_Spawn(EFFECT_RING_FULL, m_Origin, 1, COLOR_WHITE);
    Chain_RunCalc();
    CHECK_EQ_INT(effect->ring.segments, 6);
    CHECK(effect->ring.waves == 2.0f);
    CHECK(effect->ring.radius_y == 20.0f);
    M_Tick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 6);
    M_Teardown();
}

TEST(a_timed_ring_ends_at_frame_120)
{
    M_Setup("ring_timed", STAGE_1);
    EFFECT *const effect =
        EffectPool_Spawn(EFFECT_RING_TIMED, m_Origin, 1, COLOR_WHITE);
    for (int32_t i = 0; i < 120; i++) {
        Chain_RunCalc();
    }
    CHECK(effect->active);
    CHECK_EQ_INT(effect->ring.segments, 0x20);
    Chain_RunCalc();
    CHECK(!effect->active);
    M_Teardown();
}

TEST(a_ring_at_its_sprite_is_left_to_its_owner_to_draw)
{
    M_Setup("ring_at", STAGE_1);
    Anm_SetScriptEntry(M_Script(77), &m_Ring);
    EFFECT *const effect =
        EffectPool_SpawnReserved(EFFECT_RING_AT_SPRITE, m_Origin, 0, 0);
    effect->vm.color = COLOR_WHITE;
    Chain_RunCalc();
    CHECK(effect->radius == 30.0f);
    CHECK(effect->origin.x == 50.0f && effect->origin.y == 20.0f);
    M_Tick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 0);
    Gfx_BeginTick((GFX_COLOR) {});
    EffectPool_DrawRing(effect);
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 6);
    M_Teardown();
}

TEST(a_ring_divides_its_width_by_an_unrounded_sine)
{
    M_Setup("ring_width", STAGE_1);
    Anm_SetScriptEntry(M_Script(77), &m_Ring);
    EFFECT *const effect =
        EffectPool_SpawnReserved(EFFECT_RING_AT_SPRITE, m_Origin, 0, 0);
    effect->vm.color = COLOR_WHITE;
    Chain_RunCalc();
    effect->ring.segments = 4;
    effect->ring.width = 6.0f;
    effect->ring.radius_y = 0.0f;
    effect->ring.waves = 0.0f;
    effect->radius = 0.0f;
    effect->angle = 0.0f;
    Gfx_BeginTick((GFX_COLOR) {});
    EffectPool_DrawRing(effect);
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 4);
    // 6 / sin(pi/4), with the sine left unrounded as the x87 leaves it.
    const float half = 0x1.0f876cp+3f;
    const float x = g_Playfield->area.x + (half + effect->origin.x);
    CHECK(GfxRecorder_Quad(0)->vertices[0].position.x == x);
    M_Teardown();
}

TEST(near_rings_draw_with_the_bullets)
{
    M_Setup("ring_near", STAGE_1);
    Anm_SetScriptEntry(M_Script(96), &m_Ring);
    EFFECT *const effect =
        EffectPool_Spawn(EFFECT_RING_FULL_NEAR, m_Origin, 1, COLOR_WHITE);
    CHECK(effect->near);
    Chain_RunCalc();
    M_Tick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 0);
    Gfx_BeginTick((GFX_COLOR) {});
    EffectPool_DrawNear();
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 6);
    M_Teardown();
}
