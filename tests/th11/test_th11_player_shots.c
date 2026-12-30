#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th11/th11_anm_builder.h"
#include "tests/th11/th11_data.h"
#include "th11/anm.h"
#include "th11/buttons.h"
#include "th11/game_time.h"
#include "th11/player/shots.h"
#include "th11/random.h"
#include "th11/render.h"
#include "th11/session.h"
#include "th11/sound.h"

#include "core/base/memory.h"
#include "core/gfx.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"

#include <limits.h>
#include <stdio.h>
#include <string.h>

#define M_BULLET_SLOT 6
#define M_LIST_COUNT 45

static const TH11_DATA_FILE m_Version = { "th11_0100a.ver", "0100a" };
static const PLAYER_SHOT_INPUT m_Input = { .host_present = true };
static const char *const m_ShotFiles[] = {
    "pl00a.sht", "pl00b.sht", "pl00c.sht",
    "pl01a.sht", "pl01b.sht", "pl01c.sht",
};

static ANM_BUILDER m_Builder;
static SHOT_TYPE m_Type;
static SHOT_LIST m_Lists[M_LIST_COUNT];
static SHOT m_Descriptors[M_LIST_COUNT];
static ANM_VM m_Primary;
static PLAYER_MOVEMENT m_Movement;
static PLAYER_SHOTS m_Shots;
static char *m_Directory;

static void M_Select(const int32_t selection)
{
    Session_SetCharacter(selection / 3);
    Session_SetPartner(selection % 3);
}

static void M_PrepareAnm(void)
{
    AnmBuilder_Init(&m_Builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&m_Builder, 64, 64, "@");
    AnmBuilder_AddSprite(anm, 0, 0, 0, 24, 6);
    for (int32_t i = 0; i <= 0x4a; i++) {
        const int32_t script = AnmBuilder_BeginScript(anm, i);
        const uint32_t sprite = 0;
        AnmBuilder_Instr(anm, script, 3, 0, 0, &sprite, 1);
        const uint32_t random[] = { 10000, 1000 };
        AnmBuilder_Instr(anm, script, 40, 0, 1, random, 2);
        AnmBuilder_Instr(anm, script, 1, 1000, 0, nullptr, 0);
        AnmBuilder_End(anm, script);
    }
}

static void M_Begin(const int32_t selection)
{
    M_PrepareAnm();
    m_Directory = TestDir_Prepare("player-shots");
    Th11Data_WriteArchive(m_Directory, &m_Version, 1);
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "player.anm");
    GfxRecorder_Start();
    CHECK(Result_Log(Th11Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    Session_Reset();
    M_Select(selection);
    Sound_Reset();
    GameTime_Resume();
    Random_Seed(123);
    Random_SeedEffects(456);
    Anm_Init(&g_HeapAllocator);
    Render_Reset();
    Render_Select(RENDER_STAGE_PLAY_AREA);
    Anm_ResetDrawState();
    CHECK(Result_Log(Anm_Load(PLAYER_ANM_SLOT, "player.anm"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Anm_Load(M_BULLET_SLOT, "player.anm"), LOG_LEVEL_ERROR));
    memset(&m_Type, 0, sizeof(m_Type));
    memset(m_Lists, 0, sizeof(m_Lists));
    memset(m_Descriptors, 0, sizeof(m_Descriptors));
    m_Type.speed = 4.5f;
    m_Type.speed_focused = 2.0f;
    m_Type.speed_diagonal = 3.125f;
    m_Type.speed_diagonal_focused = 1.375f;
    m_Type.power_levels = 8;
    m_Type.power_unit = 20;
    m_Type.list_count = selection == 4 ? 45 : 18;
    m_Type.lists = m_Lists;
    for (int32_t i = 0; i < m_Type.list_count; i++) {
        m_Descriptors[i] = (SHOT) {
            .period = 1,
            .damage = 12,
            .width = 4,
            .height = 8,
            .angle = -(float)MATH_HALF_PI,
            .speed = 4,
            .script = 1,
            .hit_script = 2,
            .sound = -1,
        };
        m_Lists[i] = (SHOT_LIST) { 1, &m_Descriptors[i] };
    }
    memset(&m_Primary, 0, sizeof(m_Primary));
    Anm_StartScript(&m_Primary, PLAYER_ANM_SLOT, 0);
    CHECK(Result_Log(
        Player_CreateMovement(&m_Movement, &m_Type, &m_Primary),
        LOG_LEVEL_ERROR));
    CHECK(
        Result_Log(Player_CreateShots(&m_Shots, &m_Movement), LOG_LEVEL_ERROR));
    Player_SetMovementPosition(&m_Movement, (PLAYER_POINT) { 0, 25600 });
}

static void M_End(void)
{
    Player_DestroyShots(&m_Shots);
    Player_DestroyMovement(&m_Movement);
    Render_Shutdown();
    Anm_Shutdown();
    Th11Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

static void M_Fire(void)
{
    Player_UpdateFiring(&m_Shots, true, true, BUTTONS_MASK_shoot);
}

static PLAYER_BULLET *M_First(void)
{
    CHECK(m_Shots.bullets[0].state != PLAYER_BULLET_FREE);
    return &m_Shots.bullets[0];
}

static ANM_VM *M_Vm(const ANM_ID id)
{
    ANM_VM *const vm = Anm_Find(id);
    CHECK(vm != nullptr);
    return vm;
}

static int32_t M_Count(void)
{
    int32_t count = 0;
    for (int32_t i = 0; i < PLAYER_BULLET_COUNT; i++) {
        count += m_Shots.bullets[i].state != PLAYER_BULLET_FREE;
    }
    return count;
}

static void M_Clear(void)
{
    Player_DestroyShots(&m_Shots);
    Anm_UpdatePrimary();
    CHECK(IS_OK(Player_CreateShots(&m_Shots, &m_Movement)));
}

TEST(spawn_and_option_callback_preserve_negative_zero_angle)
{
    M_Begin(0);
    m_Descriptors[0].angle = -0.0f;
    M_Fire();
    uint32_t bits;
    memcpy(&bits, &M_First()->motion.angle, sizeof(bits));
    CHECK_EQ_INT(bits, 0x80000000u);
    Player_UpdateShots(&m_Shots, &m_Input);
    memcpy(&bits, &M_First()->motion.angle, sizeof(bits));
    CHECK_EQ_INT(bits, 0x80000000u);
    M_Clear();
    Session_SetPower(20);
    Player_RefreshOptions(&m_Movement);
    m_Descriptors[1].option = 1;
    m_Descriptors[1].on_fire = SHOT_FIRE_OPTION_ANGLE;
    M_Vm(m_Movement.options[0].vm)->float_vars[0] = -0.0f;
    M_Fire();
    memcpy(&bits, &M_First()->motion.angle, sizeof(bits));
    CHECK_EQ_INT(bits, 0x80000000u);
    M_End();
}

TEST(creation_rejects_bad_layouts_and_destruction_keeps_borrowed_owners)
{
    M_Begin(0);
    const PLAYER_SHOTS empty = {};
    PLAYER_SHOTS shots;
    memset(&shots, 0xa5, sizeof(shots));
    CHECK(!IS_OK(Player_CreateShots(&shots, nullptr)));
    CHECK(memcmp(&shots, &empty, sizeof(shots)) == 0);
    m_Descriptors[0].period = 0;
    CHECK(!IS_OK(Player_CreateShots(&shots, &m_Movement)));
    m_Descriptors[0].period = 1;
    m_Descriptors[0].on_fire = SHOT_FIRE_OPTION_ANGLE;
    CHECK(!IS_OK(Player_CreateShots(&shots, &m_Movement)));
    m_Descriptors[0].on_fire = SHOT_FIRE_COUNT;
    CHECK(!IS_OK(Player_CreateShots(&shots, &m_Movement)));
    m_Descriptors[0].on_fire = SHOT_FIRE_RESERVED;
    CHECK(IS_OK(Player_CreateShots(&shots, &m_Movement)));
    Player_DestroyShots(&shots);
    m_Descriptors[0].on_fire = SHOT_FIRE_NONE;
    M_Fire();
    const ANM_ID owned = M_First()->vm;
    const PLAYER_MOVEMENT movement = m_Movement;
    Player_DestroyShots(&m_Shots);
    CHECK(memcmp(&m_Shots, &empty, sizeof(m_Shots)) == 0);
    CHECK(M_Vm(owned)->removing);
    CHECK(memcmp(&m_Movement, &movement, sizeof(movement)) == 0);
    CHECK(Anm_GetFile(PLAYER_ANM_SLOT) != nullptr);
    Player_DestroyShots(&m_Shots);
    M_End();
}

TEST(fire_selects_all_power_focus_and_patchouli_lists)
{
    for (int32_t selection = 0; selection < 6; selection++) {
        M_Begin(selection);
        const int32_t modes = selection == 4 ? 5 : 2;
        for (int32_t mode = 0; mode < modes; mode++) {
            for (int32_t power = 0; power <= 8; power++) {
                Session_SetPower(power * 20);
                m_Movement.focused = mode != 0;
                m_Movement.mode = mode;
                M_Fire();
                CHECK(M_First()->shot == &m_Descriptors[mode * 9 + power]);
                M_Clear();
            }
        }
        M_End();
    }
}

TEST(fire_cycle_preserves_release_tail_changed_frames_and_scaled_rewind)
{
    M_Begin(0);
    m_Descriptors[0].period = 3;
    m_Descriptors[0].phase = 1;
    Player_UpdateFiring(&m_Shots, true, true, 0);
    CHECK_EQ_INT(m_Shots.fire_timer.current, -1);
    M_Fire();
    CHECK_EQ_INT(M_Count(), 0);
    Player_UpdateFiring(&m_Shots, true, true, 0);
    CHECK_EQ_INT(M_Count(), 1);
    for (int32_t frame = 2; frame <= 14; frame++) {
        Player_UpdateFiring(&m_Shots, true, true, 0);
    }
    CHECK_EQ_INT(M_Count(), 5);
    CHECK_EQ_INT(m_Shots.fire_timer.current, -1);
    FrameTimer_Set(&m_Shots.fire_timer, 14);
    GameTime_SlowDown(0.5f);
    M_Fire();
    CHECK_EQ_INT(m_Shots.fire_timer.current, 7);
    const FRAME_TIMER timer = m_Shots.fire_timer;
    Player_UpdateFiring(&m_Shots, false, true, BUTTONS_MASK_shoot);
    CHECK(memcmp(&timer, &m_Shots.fire_timer, sizeof(timer)) == 0);
    Player_UpdateFiring(&m_Shots, true, false, BUTTONS_MASK_shoot);
    CHECK_EQ_INT(m_Shots.fire_timer.current, -1);
    m_Movement.wrap = PLAYER_WRAP_LEFT;
    M_Fire();
    CHECK_EQ_INT(m_Shots.fire_timer.current, -1);
    M_End();
}

TEST(partial_reuse_retains_fields_while_callback_one_clears_the_target)
{
    M_Begin(0);
    const VEC3 pos = { 0, 100, 0 };
    const uint32_t flags = 0;
    const PLAYER_TARGET target = { &pos, &flags, nullptr };
    PLAYER_BULLET *const bullet = &m_Shots.bullets[0];
    bullet->target = &target;
    bullet->hitting = true;
    bullet->hit_this_frame = true;
    bullet->acceleration = 0.125f;
    M_Fire();
    CHECK(bullet->target == &target);
    CHECK(bullet->hitting && bullet->hit_this_frame);
    CHECK(bullet->acceleration == 0.125f);
    CHECK_EQ_INT(bullet->timer.current, 0);
    CHECK_EQ_INT(bullet->timer.previous, -1);
    Anm_Remove(&bullet->vm);
    bullet->state = PLAYER_BULLET_FREE;
    m_Descriptors[0].on_fire = SHOT_FIRE_HOMING;
    M_Fire();
    CHECK(bullet->target == nullptr);
    M_End();
}

TEST(option_sentinels_and_callbacks_preserve_gameplay_random_order)
{
    M_Begin(1);
    Session_SetPower(20);
    Player_RefreshOptions(&m_Movement);
    SHOT *const shot = &m_Descriptors[1];
    shot->option = 1;
    shot->angle = 1000;
    shot->on_fire = SHOT_FIRE_RANDOM_ACCELERATION;
    m_Movement.options[0].angle = -1;
    RANDOM_STATE expected = *g_Random;
    const float angle_random = RandomState_F32Signed(&expected);
    const float speed_random = RandomState_F32Signed(&expected);
    const float acceleration_random = RandomState_F32Signed(&expected);
    RANDOM_STATE effect_expected = *g_EffectRandom;
    RandomState_U32(&effect_expected);
    M_Fire();
    PLAYER_BULLET *const bullet = M_First();
    CHECK(
        bullet->motion.angle
        == Angle_AddNormalizeWide(
            (float)(-1.0f + angle_random * (double)(float)MATH_PI / 12.0), 0));
    CHECK(bullet->motion.speed == speed_random + speed_random + 4.0f);
    CHECK(
        bullet->acceleration == (float)(acceleration_random * (double)0.002f));
    CHECK_EQ_INT(g_Random->seed, expected.seed);
    CHECK_EQ_INT(g_Random->generated, expected.generated);
    CHECK_EQ_INT(g_EffectRandom->generated, effect_expected.generated);
    CHECK_EQ_INT(g_EffectRandom->seed, effect_expected.seed);
    M_Clear();
    shot->angle = 995;
    shot->on_fire = SHOT_FIRE_NONE;
    M_Fire();
    CHECK(M_First()->motion.angle == -1.0f);
    M_Clear();
    shot->on_fire = SHOT_FIRE_OPTION_ANGLE;
    M_Vm(m_Movement.options[0].vm)->float_vars[0] = 0.25f;
    M_Vm(m_Movement.options[0].vm)->rotation.z = 2.0f;
    const uint32_t generated = g_Random->generated;
    M_Fire();
    CHECK(M_First()->motion.angle == 0.25f);
    CHECK_EQ_INT(g_Random->generated, generated);
    CHECK(M_First()->motion.velocity.x != 4.0f * X87_Cos(0.25f));
    Player_UpdateShots(&m_Shots, &m_Input);
    CHECK(M_First()->motion.velocity.x == 4.0f * X87_Cos(0.25f));
    M_End();
}

TEST(projectile_pool_drops_excess_and_reserved_callbacks_are_noops)
{
    M_Begin(0);
    m_Descriptors[0].on_fire = SHOT_FIRE_RESERVED;
    m_Descriptors[0].on_update = SHOT_MOVE_RESERVED;
    for (int32_t i = 0; i < PLAYER_BULLET_COUNT + 8; i++) {
        M_Fire();
    }
    CHECK_EQ_INT(M_Count(), PLAYER_BULLET_COUNT);
    const uint32_t generated = g_Random->generated;
    const uint32_t effects = g_EffectRandom->generated;
    M_Fire();
    CHECK_EQ_INT(g_Random->generated, generated);
    CHECK_EQ_INT(g_EffectRandom->generated, effects);
    Player_UpdateShots(&m_Shots, &m_Input);
    CHECK(M_First()->motion.pos.y == 200.0f);
    M_End();
}

TEST(lasers_own_nine_slots_and_end_for_stop_option_dialogue_and_missing_host)
{
    M_Begin(1);
    Session_SetPower(160);
    Player_RefreshOptions(&m_Movement);
    SHOT descriptors[PLAYER_LASER_COUNT];
    for (int32_t i = 0; i < PLAYER_LASER_COUNT; i++) {
        descriptors[i] = m_Descriptors[8];
        descriptors[i].kind = SHOT_KIND_LASER;
        descriptors[i].option = i;
    }
    m_Lists[8] = (SHOT_LIST) { PLAYER_LASER_COUNT, descriptors };
    M_Fire();
    M_Fire();
    CHECK_EQ_INT(M_Count(), PLAYER_LASER_COUNT);
    for (int32_t i = 0; i < PLAYER_LASER_COUNT; i++) {
        CHECK(m_Shots.laser_active[i]);
    }
    m_Movement.option_count = 7;
    Player_UpdateShots(&m_Shots, &m_Input);
    CHECK_EQ_INT(m_Shots.bullets[8].state, PLAYER_BULLET_HIT);
    CHECK(!m_Shots.laser_active[8]);
    PLAYER_SHOT_INPUT input = m_Input;
    input.blocked = true;
    Player_UpdateShots(&m_Shots, &input);
    CHECK_EQ_INT(m_Shots.bullets[0].state, PLAYER_BULLET_HIT);
    M_Clear();
    M_Fire();
    input.blocked = false;
    input.host_present = false;
    Player_UpdateShots(&m_Shots, &input);
    CHECK_EQ_INT(M_First()->state, PLAYER_BULLET_HIT);
    CHECK_EQ_INT(M_Vm(M_First()->vm)->pending_interrupt, 1);
    M_Clear();
    M_Fire();
    Player_UpdateFiring(&m_Shots, true, false, 0);
    Player_UpdateShots(&m_Shots, &m_Input);
    CHECK_EQ_INT(M_First()->state, PLAYER_BULLET_HIT);
    M_End();
}

TEST(bounds_use_actual_sprite_width_height_and_missile_exception)
{
    M_Begin(0);
    m_Descriptors[0].speed = 0;
    M_Fire();
    PLAYER_BULLET *const bullet = M_First();
    FrameTimer_Set(&bullet->timer, 10);
    bullet->motion.pos = (VEC3) { 220, 100, 0 };
    M_Vm(bullet->vm)->scale_x = 2;
    M_Vm(bullet->vm)->scale_y = 0.5f;
    Player_UpdateShots(&m_Shots, &m_Input);
    CHECK_EQ_INT(bullet->state, PLAYER_BULLET_FLYING);
    bullet->motion.pos = (VEC3) { 0, 452, 0 };
    Player_UpdateShots(&m_Shots, &m_Input);
    CHECK_EQ_INT(bullet->state, PLAYER_BULLET_FREE);
    m_Descriptors[0].kind = SHOT_KIND_MISSILE;
    M_Fire();
    FrameTimer_Set(&bullet->timer, 10);
    bullet->motion.pos = (VEC3) { 200, -30, 0 };
    Player_UpdateShots(&m_Shots, &m_Input);
    CHECK_EQ_INT(bullet->state, PLAYER_BULLET_FLYING);
    bullet->motion.pos.x = 224;
    Player_UpdateShots(&m_Shots, &m_Input);
    CHECK_EQ_INT(bullet->state, PLAYER_BULLET_FREE);
    M_End();
}

TEST(missing_main_releases_auxiliary_but_outside_keeps_native_auxiliary_path)
{
    M_Begin(0);
    M_Fire();
    PLAYER_BULLET *const bullet = M_First();
    bullet->auxiliary_vm =
        Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, PLAYER_ANM_SLOT, 0, 22);
    const ANM_ID auxiliary = bullet->auxiliary_vm;
    Anm_Remove(&bullet->vm);
    Anm_UpdatePrimary();
    Player_UpdateShots(&m_Shots, &m_Input);
    CHECK_EQ_INT(bullet->state, PLAYER_BULLET_FREE);
    CHECK_EQ_INT(bullet->auxiliary_vm, 0);
    CHECK(M_Vm(auxiliary)->removing);
    M_Fire();
    bullet->auxiliary_vm =
        Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, PLAYER_ANM_SLOT, 0, 22);
    const ANM_ID outside_auxiliary = bullet->auxiliary_vm;
    FrameTimer_Set(&bullet->timer, 10);
    bullet->motion.pos.x = 1000;
    Player_UpdateShots(&m_Shots, &m_Input);
    CHECK_EQ_INT(bullet->state, PLAYER_BULLET_FREE);
    CHECK_EQ_INT(bullet->auxiliary_vm, outside_auxiliary);
    CHECK(!M_Vm(outside_auxiliary)->removing);
    M_End();
}

TEST(homing_acquires_in_order_excludes_flags_and_delays_reacquisition)
{
    M_Begin(0);
    m_Descriptors[0].on_fire = SHOT_FIRE_HOMING;
    m_Descriptors[0].on_update = SHOT_MOVE_HOMING;
    m_Descriptors[0].speed = 0;
    VEC3 positions[] = { { 1, 72, 0 }, { -1, 72, 0 }, { 0, 72, 0 } };
    uint32_t flags[] = { 0, 0, 0x20 };
    PLAYER_TARGET targets[] = {
        { &positions[0], &flags[0], &targets[1] },
        { &positions[1], &flags[1], &targets[2] },
        { &positions[2], &flags[2], nullptr },
    };
    PLAYER_SHOT_INPUT input = m_Input;
    input.targets = targets;
    M_Fire();
    PLAYER_BULLET *const bullet = M_First();
    Player_UpdateShots(&m_Shots, &input);
    CHECK(bullet->target == &targets[0]);
    flags[0] = 1;
    Player_UpdateShots(&m_Shots, &input);
    CHECK(bullet->target == nullptr);
    Player_UpdateShots(&m_Shots, &input);
    CHECK(bullet->target == &targets[1]);
    FrameTimer_Set(&bullet->timer, 40);
    const float angle = bullet->motion.angle;
    const float speed = bullet->motion.speed;
    Player_UpdateShots(&m_Shots, &input);
    CHECK(bullet->motion.angle == angle);
    CHECK(bullet->motion.speed == (float)(speed + (double)0.2f));
    Player_DropTarget(&m_Shots, &targets[1]);
    CHECK(bullet->target == nullptr);
    M_End();
}

TEST(retaliation_tracks_once_checks_x_and_removes_at_120_without_reacquiring)
{
    M_Begin(0);
    VEC3 pos = { 10, 100, 0 };
    uint32_t flags = 0;
    const PLAYER_TARGET target = { &pos, &flags, nullptr };
    Player_TrackTarget(&m_Shots, &target);
    Player_TrackTarget(&m_Shots, nullptr);
    CHECK(m_Shots.tracked == &target);
    Player_FireRetaliationShot(&m_Shots, (VEC3) { 0, 200, 0 }, -1);
    PLAYER_BULLET *const bullet = M_First();
    CHECK(bullet->target == &target);
    CHECK_EQ_INT(M_Vm(bullet->vm)->script_index, 9);
    Player_UpdateShots(&m_Shots, &m_Input);
    CHECK(bullet->motion.angle != -1.0f);
    flags = 0x20;
    PLAYER_SHOT_INPUT input = m_Input;
    input.targets = &target;
    Player_UpdateShots(&m_Shots, &input);
    CHECK(bullet->target == nullptr);
    flags = 0;
    Player_UpdateShots(&m_Shots, &input);
    CHECK(bullet->target == nullptr);
    FrameTimer_Set(&bullet->timer, 120);
    Player_UpdateShots(&m_Shots, &m_Input);
    CHECK_EQ_INT(bullet->state, PLAYER_BULLET_FREE);
    CHECK_EQ_INT(bullet->vm, 0);
    M_Clear();
    pos.x = 225;
    Player_TrackTarget(&m_Shots, &target);
    Player_FireRetaliationShot(&m_Shots, (VEC3) { 0, 200, 0 }, -1);
    CHECK(M_First()->target == nullptr);
    Player_DropTarget(&m_Shots, &target);
    CHECK(m_Shots.tracked == nullptr);
    CHECK(!m_Shots.tracking_locked);
    M_End();
}

TEST(polar_regions_increment_radius_and_rotate_ellipses_before_quantizing)
{
    M_Begin(0);
    Player_AddDamageCircle(&m_Shots, (VEC3) {}, 1, 0, 5, 1);
    PLAYER_DAMAGE_SOURCE *const source = &m_Shots.damage_sources[0];
    source->motion.flags = 1;
    source->motion.velocity = (VEC3) { 10, 20, 0 };
    source->motion.radius = 2;
    source->motion.radial_velocity = 3;
    Player_UpdateDamageSources(&m_Shots);
    CHECK(source->motion.pos.x == 15);
    CHECK(source->motion.pos.y == 20);
    source->motion.flags = 3;
    source->motion.ellipse_ratio = 2;
    source->motion.radial_velocity = 0;
    Player_UpdateDamageSources(&m_Shots);
    CHECK(source->motion.pos.x == 20);
    CHECK(source->motion.pos.y == 20);
    source->motion.tilt = (float)MATH_HALF_PI;
    source->motion.angle = (float)MATH_HALF_PI;
    Player_UpdateDamageSources(&m_Shots);
    CHECK(source->motion.pos.x >= 9.99f && source->motion.pos.x <= 10);
    CHECK(source->motion.pos.y == 30);
    M_End();
}

TEST(gravity_and_pinned_option_callbacks_use_current_world_facts)
{
    M_Begin(1);
    m_Descriptors[0].on_update = SHOT_MOVE_GRAVITY;
    M_Fire();
    PLAYER_BULLET *const bullet = M_First();
    const float initial = bullet->motion.velocity.y;
    bullet->acceleration = 0.1f;
    Player_UpdateShots(&m_Shots, &m_Input);
    CHECK(bullet->motion.velocity.y == (float)(initial - (double)0.38f));
    PLAYER_SHOT_INPUT input = m_Input;
    input.bomb_active = true;
    const float previous = bullet->motion.velocity.y;
    Player_UpdateShots(&m_Shots, &input);
    CHECK(
        Math_Abs(bullet->motion.velocity.y - (float)(previous - (double)0.6f))
        < 0.00001f);
    M_Clear();
    Session_SetPower(20);
    Player_RefreshOptions(&m_Movement);
    m_Descriptors[1].option = 1;
    m_Descriptors[1].on_update = SHOT_MOVE_OPTION;
    m_Descriptors[1].offset_x = 2;
    M_Fire();
    m_Movement.options[0].pos = (PLAYER_POINT) { 1280, 12800 };
    Player_UpdateShots(&m_Shots, &m_Input);
    CHECK(M_First()->motion.pos.x == 12.0f);
    CHECK(M_First()->motion.pos.y == 100.0f);
    M_End();
}

TEST(motion_floors_hundredths_preserves_signed_zero_and_handles_large_values)
{
    M_Begin(0);
    m_Descriptors[0].speed = 0;
    M_Fire();
    PLAYER_BULLET *const bullet = M_First();
    bullet->motion.pos = (VEC3) { -0.001f, 100.009f, 0 };
    Player_UpdateShots(&m_Shots, &m_Input);
    CHECK(bullet->motion.pos.x == -0.01f);
    CHECK(bullet->motion.pos.y == 100.0f);
    bullet->motion.pos = (VEC3) { 100000000.0f, -0.0f, 0 };
    GameTime_SlowDown(0);
    Player_UpdateShots(&m_Shots, &m_Input);
    CHECK(bullet->motion.pos.x == 100000000.0f);
    bullet->motion.pos.x = -0.0f;
    bullet->motion.angle = 0;
    bullet->motion.speed = -0.0f;
    Player_UpdateShots(&m_Shots, &m_Input);
    uint32_t bits;
    memcpy(&bits, &bullet->motion.pos.x, sizeof(bits));
    CHECK_EQ_INT(bits, 0x80000000u);
    M_End();
}

TEST(damage_gate_contact_impact_and_piercing_decay_match_shot_kinds)
{
    M_Begin(0);
    M_Fire();
    PLAYER_BULLET *const bullet = M_First();
    const VEC3 pos = bullet->motion.pos;
    const VEC3 size = { 0, 0, 0 };
    CHECK_EQ_INT(
        Player_CalcShotDamage(&m_Shots, pos, size, false, false, 99), 0);
    CHECK_EQ_INT(bullet->state, PLAYER_BULLET_FLYING);
    CHECK_EQ_INT(
        Player_CalcShotDamage(&m_Shots, pos, size, true, false, 0), 12);
    CHECK_EQ_INT(bullet->state, PLAYER_BULLET_HIT);
    CHECK_EQ_INT(M_Vm(bullet->vm)->script_index, 7);
    CHECK(bullet->motion.pos.z == 0.1f);
    CHECK(bullet->motion.speed == 0.5f);
    M_Clear();
    m_Descriptors[0].kind = SHOT_KIND_PIERCING;
    m_Descriptors[0].damage = 100;
    M_Fire();
    CHECK_EQ_INT(
        Player_CalcShotDamage(
            &m_Shots, M_First()->motion.pos, size, true, false, 0),
        54);
    CHECK_EQ_INT(M_First()->damage, 10);
    CHECK_EQ_INT(
        Player_CalcShotDamage(
            &m_Shots, M_First()->motion.pos, size, true, false, 0),
        10);
    CHECK_EQ_INT(M_First()->damage, 1);
    CHECK_EQ_INT(M_First()->state, PLAYER_BULLET_FLYING);
    M_End();
}

TEST(laser_damage_requires_changed_fourth_frame_and_hit_event_clears)
{
    M_Begin(0);
    m_Descriptors[0].kind = SHOT_KIND_LASER;
    M_Fire();
    PLAYER_BULLET *const bullet = M_First();
    FrameTimer_Set(&bullet->timer, 4);
    const VEC3 size = {};
    CHECK_EQ_INT(
        Player_CalcShotDamage(
            &m_Shots, bullet->motion.pos, size, true, false, 0),
        12);
    CHECK(bullet->hitting && bullet->hit_this_frame);
    CHECK_EQ_INT(M_Vm(bullet->vm)->pending_interrupt, 2);
    bullet->timer.previous = 4;
    CHECK_EQ_INT(
        Player_CalcShotDamage(
            &m_Shots, bullet->motion.pos, size, true, false, 0),
        0);
    Player_UpdateShots(&m_Shots, &m_Input);
    CHECK(bullet->hitting);
    Player_UpdateShots(&m_Shots, &m_Input);
    CHECK(!bullet->hitting);
    CHECK_EQ_INT(M_Vm(bullet->vm)->pending_interrupt, 3);
    M_End();
}

TEST(missile_bomb_impact_and_splash_region_apply_during_same_damage_call)
{
    M_Begin(0);
    m_Descriptors[0].kind = SHOT_KIND_MISSILE;
    M_Fire();
    CHECK_EQ_INT(
        Player_CalcShotDamage(
            &m_Shots, M_First()->motion.pos, (VEC3) {}, true, true, 0),
        16);
    CHECK_EQ_INT(M_Vm(M_First()->vm)->script_index, 8);
    M_Clear();
    m_Descriptors[0].kind = SHOT_KIND_SPLASH;
    M_Fire();
    CHECK_EQ_INT(
        Player_CalcShotDamage(
            &m_Shots, M_First()->motion.pos, (VEC3) {}, true, false, 0),
        16);
    CHECK_EQ_INT(m_Shots.damage_sources[0].damage, 4);
    CHECK_EQ_INT(m_Shots.damage_sources[0].accumulated, 4);
    CHECK_EQ_INT(m_Shots.damage_sources[0].lifetime.current, 13);
    M_End();
}

TEST(damage_regions_use_center_circles_rotated_boxes_periods_and_limits)
{
    M_Begin(0);
    const VEC3 origin = { 0, 100, 0 };
    Player_AddDamageCircle(&m_Shots, origin, 10, 2, 5, 9);
    PLAYER_DAMAGE_SOURCE *const source = &m_Shots.damage_sources[0];
    CHECK_EQ_INT(
        Player_CalcShotDamage(
            &m_Shots, (VEC3) { 11, 100, 0 }, (VEC3) { 100, 100, 0 }, true,
            false, 0),
        0);
    CHECK_EQ_INT(
        Player_CalcShotDamage(
            &m_Shots, (VEC3) { 10, 100, 0 }, (VEC3) {}, true, false, 0),
        9);
    source->limit = 10;
    CHECK_EQ_INT(
        Player_CalcShotDamage(&m_Shots, origin, (VEC3) {}, true, false, 0), 9);
    CHECK_EQ_INT(source->damage, 0);
    source->damage = 9;
    Player_UpdateDamageSources(&m_Shots);
    CHECK(source->radius == 12);
    CHECK_EQ_INT(source->lifetime.current, 4);
    CHECK_EQ_INT(
        Player_CalcShotDamage(&m_Shots, origin, (VEC3) {}, true, false, 0), 0);
    source->flags = 1;
    source->width = 20;
    source->height = 2;
    source->angle = (float)MATH_HALF_PI;
    FrameTimer_Set(&source->lifetime, 3);
    CHECK_EQ_INT(
        Player_CalcShotDamage(
            &m_Shots, (VEC3) { 0, 108, 0 }, (VEC3) {}, true, false, 0),
        9);
    source->damage = 9;
    source->angle = 0;
    CHECK_EQ_INT(
        Player_CalcShotDamage(
            &m_Shots, (VEC3) { 0, 108, 0 }, (VEC3) {}, true, false, 0),
        0);
    Player_UpdateDamageSources(&m_Shots);
    Player_UpdateDamageSources(&m_Shots);
    Player_UpdateDamageSources(&m_Shots);
    CHECK_EQ_INT(source->flags & 1, 0);
    M_End();
}

TEST(region_pool_saturates_and_damage_compression_scores_real_session)
{
    M_Begin(0);
    for (int32_t i = 0; i < PLAYER_DAMAGE_SOURCE_COUNT + 3; i++) {
        Player_AddDamageCircle(&m_Shots, (VEC3) { i, 100, 0 }, 1, 0, 5, 1);
    }
    CHECK(m_Shots.damage_sources[31].motion.pos.x == 31);
    memset(m_Shots.damage_sources, 0, sizeof(m_Shots.damage_sources));
    CHECK_EQ_INT(
        Player_CalcShotDamage(&m_Shots, (VEC3) {}, (VEC3) {}, true, false, 29),
        29);
    CHECK_EQ_INT(
        Player_CalcShotDamage(&m_Shots, (VEC3) {}, (VEC3) {}, true, false, 30),
        30);
    CHECK_EQ_INT(
        Player_CalcShotDamage(&m_Shots, (VEC3) {}, (VEC3) {}, true, false, 100),
        54);
    CHECK_EQ_INT(
        Player_CalcShotDamage(
            &m_Shots, (VEC3) {}, (VEC3) {}, true, false, 1000),
        80);
    CHECK_EQ_INT(g_Session->score.value, 4);
    M_End();
}

static bool M_WasDrawn(const ANM_VM *const vm)
{
    for (const ANM_VM *part = vm; part != nullptr; part = part->next_child) {
        for (int32_t i = 0; i < GfxRecorder_QuadCount(); i++) {
            if ((GfxRecorder_QuadId(i) >> 32)
                == part->presentation_generation) {
                const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(i);
                if (quad->vertices[0].position.x != quad->vertices[1].position.x
                    || quad->vertices[0].position.y
                        != quad->vertices[1].position.y) {
                    return true;
                }
            }
        }
    }
    return false;
}

static void M_RunRetail(const int32_t selection)
{
    READER probe;
    CHECK(Result_Log(Th11Data_OpenRetailArchive(&probe), LOG_LEVEL_ERROR));
    Reader_Close(&probe);
    GfxRecorder_Start();
    CHECK(Result_Log(Th11Data_MountRetail(), LOG_LEVEL_ERROR));
    Session_Reset();
    M_Select(selection);
    Sound_Reset();
    GameTime_Resume();
    Random_Seed(123);
    Random_SeedEffects(456);
    Anm_Init(&g_HeapAllocator);
    Render_Reset();
    Render_Select(RENDER_STAGE_PLAY_AREA);
    Anm_ResetDrawState();
    CHECK(Result_Log(
        Anm_Load(PLAYER_ANM_SLOT, selection < 3 ? "pl00.anm" : "pl01.anm"),
        LOG_LEVEL_ERROR));
    CHECK(Result_Log(Anm_Load(M_BULLET_SLOT, "bullet.anm"), LOG_LEVEL_ERROR));
    SHOT_TYPE type;
    CHECK(Result_Log(
        Player_LoadShotType(m_ShotFiles[selection], &type), LOG_LEVEL_ERROR));
    ANM_VM primary = {};
    Anm_StartScript(&primary, PLAYER_ANM_SLOT, 0);
    PLAYER_MOVEMENT movement;
    CHECK(Result_Log(
        Player_CreateMovement(&movement, &type, &primary), LOG_LEVEL_ERROR));
    int32_t samples = 0;
    int32_t drawn = 0;
    int32_t fired = 0;
    int32_t updated = 0;
    int32_t drawn_bullets = 0;
    const int32_t modes = selection == 4 ? 5 : 2;
    for (int32_t power = 0; power <= type.power_levels; power++) {
        Session_SetPower(power * type.power_unit);
        Player_RefreshOptions(&movement);
        for (int32_t mode = 0; mode < modes; mode++) {
            PLAYER_SHOTS shots;
            CHECK(IS_OK(Player_CreateShots(&shots, &movement)));
            Player_SetMovementPosition(&movement, (PLAYER_POINT) { 0, 38400 });
            int32_t spot_fired = 0;
            bool owned_drawn = false;
            for (int32_t frame = 0; frame < 16; frame++) {
                const PLAYER_MOVEMENT_INPUT input = {
                    .age = 4,
                    .enabled = true,
                    .word = BUTTONS_MASK_shoot
                        | (mode != 0 ? BUTTONS_MASK_focus : 0),
                    .pressed =
                        selection == 4 && movement.mode != mode ? 0x400 : 0,
                };
                Player_UpdateMovement(&movement, &input);
                Player_UpdateFiring(&shots, true, true, input.word);
                for (int32_t i = 0; i < PLAYER_BULLET_COUNT; i++) {
                    const PLAYER_BULLET *const bullet = &shots.bullets[i];
                    if (bullet->state != PLAYER_BULLET_FREE) {
                        updated++;
                        spot_fired += bullet->timer.current == 0
                            && bullet->timer.previous == -1;
                    }
                }
                Player_UpdateShots(&shots, &m_Input);
                Anm_Step(&primary);
                Anm_UpdatePrimary();
                Gfx_BeginTick((GFX_COLOR) {});
                Render_Select(RENDER_STAGE_PLAY_AREA);
                for (int32_t layer = 0; layer < ANM_LAYER_COUNT; layer++) {
                    Anm_DrawLayer(layer, Render_GetDraw());
                }
                Gfx_EndTick();
                for (int32_t i = 0; i < PLAYER_BULLET_COUNT; i++) {
                    if (shots.bullets[i].state != PLAYER_BULLET_FREE) {
                        const ANM_VM *const vm = Anm_Find(shots.bullets[i].vm);
                        CHECK(vm != nullptr);
                        if (vm != nullptr) {
                            const bool was_drawn = M_WasDrawn(vm);
                            owned_drawn |= was_drawn;
                            drawn_bullets += was_drawn;
                        }
                    }
                }
                samples++;
            }
            CHECK(spot_fired > 0);
            fired += spot_fired;
            CHECK(owned_drawn);
            drawn += owned_drawn;
            Player_DestroyShots(&shots);
            Anm_UpdatePrimary();
        }
    }
    PLAYER_SHOTS shots;
    CHECK(IS_OK(Player_CreateShots(&shots, &movement)));
    Player_FireRetaliationShot(
        &shots, (VEC3) { 0, 300, 0 }, -(float)MATH_HALF_PI);
    bool retaliation_drawn = false;
    for (int32_t frame = 0; frame < 4; frame++) {
        Player_UpdateShots(&shots, &m_Input);
        Anm_UpdatePrimary();
        Gfx_BeginTick((GFX_COLOR) {});
        Render_Select(RENDER_STAGE_PLAY_AREA);
        for (int32_t layer = 0; layer < ANM_LAYER_COUNT; layer++) {
            Anm_DrawLayer(layer, Render_GetDraw());
        }
        Gfx_EndTick();
        const ANM_VM *const vm = Anm_Find(shots.bullets[0].vm);
        CHECK(vm != nullptr);
        if (vm != nullptr) {
            retaliation_drawn |= M_WasDrawn(vm);
        }
    }
    CHECK(retaliation_drawn);
    printf(
        "%s: %d power/mode spots, %d samples, %d fired, %d updated, "
        "%d owned draws, retaliation drawn\n",
        m_ShotFiles[selection], drawn, samples, fired, updated, drawn_bullets);
    Player_DestroyShots(&shots);
    Player_DestroyMovement(&movement);
    Player_FreeShotType(&type);
    Render_Shutdown();
    Anm_Shutdown();
    Th11Data_Unmount();
    GfxRecorder_Stop();
}

TEST(retail_yukari_shots_have_owned_geometry_at_each_power_and_focus)
{
    M_RunRetail(0);
}

TEST(retail_suika_shots_have_owned_geometry_at_each_power_and_focus)
{
    M_RunRetail(1);
}

TEST(retail_aya_shots_have_owned_geometry_at_each_power_and_focus)
{
    M_RunRetail(2);
}

TEST(retail_alice_shots_have_owned_geometry_at_each_power_and_focus)
{
    M_RunRetail(3);
}

TEST(retail_patchouli_shots_have_owned_geometry_at_each_power_and_mode)
{
    M_RunRetail(4);
}

TEST(retail_nitori_shots_have_owned_geometry_at_each_power_and_focus)
{
    M_RunRetail(5);
}
