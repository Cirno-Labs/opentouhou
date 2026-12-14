#include "tests/chain_probe.h"
#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th09/th09_anm_builder.h"
#include "tests/th09/th09_data.h"
#include "th09/anm.h"
#include "th09/bullet_pool.h"
#include "th09/effect_pool.h"
#include "th09/game_time.h"
#include "th09/player.h"
#include "th09/playfield.h"
#include "th09/session.h"

#include "core/base/color.h"
#include "core/base/hook.h"
#include "core/base/memory.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/chain.h"
#include "stg/random.h"

#include <math.h>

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
#define M_USE_POS_OFFSET_OP 24
#define M_INT_VAR_OP 37
#define M_END_OP -1
#define M_INT_VAR0 10000
#define M_INT_VAR1 10001

static const VEC3 m_Origin = { 10.0f, 200.0f, 0.0f };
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

// Shapes a ring: 8 wide, 6 segments and 2 waves, then from frame 1 radius
// 50 and y radius 20. Spawning clears the offset that frame 0 would set.
static ANM_INSTR m_RingInstrs[] = {
    INSTR(M_SPRITE_OP, 0, I(M_SPRITE)),
    INSTR(M_SCALE_OP, 0, F(8.0f), F(1.0f)),
    INSTR(M_USE_POS_OFFSET_OP, 0, I(1)),
    SET(M_INT_VAR_OP, I(M_INT_VAR0), I(6)),
    SET(M_INT_VAR_OP, I(M_INT_VAR1), I(2)),
    INSTR(M_POS_OP, 1, F(50.0f), F(20.0f), F(0.0f)),
    INSTR(M_END_OP, 1000),
};

static ANM_SCRIPT m_Long = { m_LongInstrs, 2, 0 };
static ANM_SCRIPT m_Short = { m_ShortInstrs, 2, 0 };
static ANM_SCRIPT m_Ring = { m_RingInstrs, 7, 0 };

// Returns the script number of an effect script in etama.anm.
static int32_t M_Script(const int32_t script)
{
    return EFFECT_FIRST_SCRIPT + script;
}

static void M_Register(const SIDE_ID side)
{
    CHECK(Result_Log(EffectPool_Register(side), LOG_LEVEL_ERROR));
}

// Writes etama.anm and Reimu's files and registers every pool, then
// installs a script that runs for 1000 frames at every script number of
// the effect types, and a sprite for it.
static void M_Setup(const char *const case_name)
{
    Playfield_Reset();
    GfxRecorder_Start();
    GameTime_Resume();
    m_Directory = TestDir_Prepare(case_name);
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 64, 64, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 8.0f, 8.0f);
    AnmBuilder_WriteFile(&builder, m_Directory, "etama.anm");
    AnmBuilder_WriteFile(&builder, m_Directory, "pl00.anm");
    Th09Data_WriteSht(m_Directory, "pl00.sht");
    Th09Data_OpenFiles(m_Directory);
    Random_Seed(99);
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    for (SIDE_ID side = 0; side < SIDE_COUNT; side++) {
        M_Register(side);
    }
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
    for (int32_t i = 28; i <= 93; i++) {
        Anm_SetScriptEntry(M_Script(i), &m_Long);
    }
}

static void M_Reset([[maybe_unused]] const SIDE_ID side)
{
}

static PLAYER_INPUT M_Control([[maybe_unused]] const SIDE_ID side)
{
    return (PLAYER_INPUT) {};
}

static void M_Start(
    [[maybe_unused]] const SIDE_ID side, [[maybe_unused]] const float release)
{
}

static const PLAYER_STRATEGY m_Idle = {
    .init = M_Reset,
    .start = M_Start,
    .reset = M_Reset,
    .control = M_Control,
};

// M_Setup, with every bullet script running too. Registers both
// players as Reimu and removes them again, so that they keep their state
// without updating, and registers both bullet pools.
static void M_SetupSides(const char *const case_name)
{
    M_Setup(case_name);
    for (int32_t i = 0; i <= 107; i++) {
        Anm_SetScriptEntry(M_Script(i), &m_Long);
    }
    Session_Reset();
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        Session_SetCharacter(side, CHARACTER_REIMU);
        CHECK(Result_Log(Player_Register(side, &m_Idle), LOG_LEVEL_ERROR));
        Player_Remove(side);
        CHECK(Result_Log(BulletPool_Register(side), LOG_LEVEL_ERROR));
    }
}

// Returns the first bullet in play on side, or nullptr.
static const BULLET *M_FirstBullet(const SIDE_ID side)
{
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        const BULLET *const bullet = &g_BulletPools[side].bullets[i];
        if (bullet->state != BULLET_FREE) {
            return bullet;
        }
    }
    return nullptr;
}

// Runs the updates until effect ends, and returns how many ran.
static int32_t M_RunUntilEnded(const EFFECT *const effect)
{
    int32_t frames = 0;
    while (effect->active && frames < 1000) {
        Chain_RunCalc();
        frames++;
    }
    return frames;
}

static void M_Teardown(void)
{
    Hook_Clear();
    Chain_Shutdown();
    Anm_Shutdown();
    Th09Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

static void M_Tick(void)
{
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
}

TEST(registering_loads_etama_and_chains_the_sides_in_order)
{
    M_Setup("register");
    CHECK_EQ_INT(
        Anm_GetSpriteEntry(EFFECT_FIRST_SCRIPT)->slot, ANM_SLOT_BULLET);
    const CHAIN_ELEM *calc = ChainProbe_GetCalc()->next;
    const CHAIN_ELEM *draw = ChainProbe_GetDraw()->next;
    const int16_t calcs[SIDE_COUNT] = { 0x13, 0x14, 0x15 };
    const int16_t draws[SIDE_COUNT] = { 0x13, 0x14, 0x1e };
    for (SIDE_ID side = 0; side < SIDE_COUNT; side++) {
        CHECK_EQ_INT(calc->priority, calcs[side]);
        CHECK_EQ_INT(draw->priority, draws[side]);
        calc = calc->next;
        draw = draw->next;
    }
    CHECK(calc == nullptr && draw == nullptr);
    for (SIDE_ID side = 0; side < SIDE_COUNT; side++) {
        EffectPool_Remove(side);
    }
    CHECK(ChainProbe_GetCalc()->next == nullptr);
    CHECK(ChainProbe_GetDraw()->next == nullptr);
    M_Teardown();
}

TEST(spawn_returns_the_last_effect_started)
{
    M_Setup("spawn");
    EFFECT *const first = EffectPool_Spawn(
        SIDE_P2, 0, m_Origin, 3, COLOR_ARGB(0x80, 0xff, 0xff, 0xff));
    CHECK(first->active);
    CHECK_EQ_INT(first->side, SIDE_P2);
    CHECK(first->pos.x == 10.0f && first->pos.y == 200.0f);
    CHECK(first->vm.color == COLOR_ARGB(0x80, 0xff, 0xff, 0xff));
    CHECK(first->vm.script == Anm_GetScript(M_Script(28)));
    CHECK(first->vm.z_write_off);
    CHECK(first->velocity.x == 0.0f);
    EFFECT *const next = EffectPool_Spawn(SIDE_P2, 5, m_Origin, 1, 0);
    CHECK(next == first + 1);
    CHECK(next->vm.script == Anm_GetScript(M_Script(32)));
    M_Teardown();
}

TEST(each_side_spawns_into_its_own_pool)
{
    M_Setup("pools");
    EFFECT *const p1 = EffectPool_Spawn(SIDE_P1, 0, m_Origin, 1, 0);
    EFFECT *const p2 = EffectPool_Spawn(SIDE_P2, 0, m_Origin, 1, 0);
    EFFECT *const shared = EffectPool_Spawn(SIDE_SHARED, 0, m_Origin, 1, 0);
    CHECK(p1 != p2 && p2 != shared);
    CHECK(EffectPool_Spawn(SIDE_P1, 0, m_Origin, 1, 0) == p1 + 1);
    CHECK(EffectPool_Spawn(SIDE_P2, 0, m_Origin, 1, 0) == p2 + 1);
    CHECK_EQ_INT(shared->side, SIDE_SHARED);
    M_Teardown();
}

TEST(a_moving_spawn_keeps_its_velocity)
{
    M_Setup("moving");
    const VEC3 velocity = { 1.0f, 2.0f, 3.0f };
    EFFECT *const effect =
        EffectPool_SpawnMoving(SIDE_P1, 9, m_Origin, velocity, 1, 0);
    CHECK(effect->velocity.x == 1.0f && effect->velocity.z == 3.0f);
    CHECK(effect->vm.z_write_off);
    M_Teardown();
}

TEST(a_full_pool_returns_a_spare_that_never_runs)
{
    M_Setup("full");
    EFFECT *const reserved = EffectPool_SpawnReserved(
        SIDE_P1, 9, m_Origin, EFFECT_SIDE_RESERVED_COUNT - 1, 0);
    for (int32_t i = 0; i < EFFECT_SIDE_COUNT; i++) {
        EFFECT *const effect = EffectPool_Spawn(SIDE_P1, 9, m_Origin, 1, 0);
        CHECK(effect->active && effect != reserved);
    }
    EFFECT *const spare = EffectPool_Spawn(SIDE_P1, 9, m_Origin, 1, 0);
    CHECK(!spare->active);
    CHECK(spare == reserved + 1);
    Chain_RunCalc();
    CHECK(!spare->active);
    CHECK(reserved->active);
    M_Teardown();
}

TEST(a_reserved_spawn_restarts_its_slot)
{
    M_Setup("reserved");
    EFFECT *const first = EffectPool_SpawnReserved(SIDE_P2, 9, m_Origin, 2, 1);
    Chain_RunCalc();
    EFFECT *const second = EffectPool_SpawnReserved(SIDE_P2, 0, m_Origin, 2, 2);
    CHECK(first == second);
    CHECK(second == EffectPool_GetReserved(SIDE_P2, 2));
    CHECK_EQ_INT(second->type, 0);
    CHECK_EQ_INT(second->reserved_slot, 2);
    CHECK_EQ_INT(second->timer.current, 0);
    CHECK(second->vm.color == 2);
    M_Teardown();
}

TEST(reset_clears_the_effects)
{
    M_Setup("reset");
    EFFECT *const effect = EffectPool_Spawn(SIDE_SHARED, 0, m_Origin, 1, 0);
    EffectPool_Reset(SIDE_SHARED);
    CHECK(!effect->active);
    CHECK(EffectPool_Spawn(SIDE_SHARED, 0, m_Origin, 1, 0) == effect + 1);
    M_Teardown();
}

TEST(an_effect_ends_with_its_script)
{
    M_Setup("ends");
    Anm_SetScriptEntry(M_Script(28), &m_Short);
    EFFECT *const effect = EffectPool_Spawn(SIDE_P1, 0, m_Origin, 1, 0);
    Chain_RunCalc();
    CHECK(effect->active);
    Chain_RunCalc();
    CHECK(!effect->active);
    M_Teardown();
}

TEST(timers_run_at_the_game_speed)
{
    M_Setup("speed");
    EFFECT *const effect = EffectPool_Spawn(SIDE_P1, 0, m_Origin, 1, 0);
    GameTime_SlowDown(0.5f);
    Chain_RunCalc();
    CHECK_EQ_INT(effect->timer.current, 0);
    Chain_RunCalc();
    CHECK_EQ_INT(effect->timer.current, 1);
    M_Teardown();
}

TEST(a_move_out_starts_256_away_facing_its_angle)
{
    M_Setup("move_out");
    EFFECT *const effect = EffectPool_SpawnMoving(
        SIDE_P1, EFFECT_MOVE_OUT, m_Origin, (VEC3) { 0.5f, 0.0f, 0.0f }, 1, 0);
    float x = 0.0f;
    float y = 0.0f;
    X87_SinCosScale(0.5f, 256.0f, &x, &y);
    CHECK(effect->pos.x == 10.0f + x);
    CHECK(effect->pos.y == 200.0f + y);
    CHECK(effect->vm.rotation.z == Angle_AddNormalize(0.5f, MATH_HALF_PI));
    CHECK(effect->vm.script == Anm_GetScript(M_Script(89)));
    M_Teardown();
}

TEST(effects_draw_in_the_view_of_their_pool)
{
    M_Setup("draw");
    EFFECT *const p2 = EffectPool_Spawn(SIDE_P2, 0, m_Origin, 1, COLOR_WHITE);
    p2->vm.pos_offset = (VEC3) { 1.0f, 2.0f, 0.5f };
    EFFECT *const shared =
        EffectPool_Spawn(SIDE_SHARED, 0, m_Origin, 1, COLOR_WHITE);
    Chain_RunCalc();
    M_Tick();
    CHECK(p2->vm.pos.x == 336.0f + 144.0f + 10.0f + 1.0f);
    CHECK(p2->vm.pos.y == 16.0f + 200.0f + 2.0f);
    CHECK(p2->vm.pos.z == 0.08f + 0.5f);
    CHECK(shared->vm.pos.x == 10.0f && shared->vm.pos.y == 200.0f);
    CHECK(shared->vm.pos.z == 0.0f);
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 2);
    CHECK(GfxRecorder_Quad(0)->view.scissor_x == 336.0f);
    CHECK(GfxRecorder_Quad(1)->view.scissor_x == 0.0f);
    M_Teardown();
}

TEST(a_ring_takes_its_shape_from_its_velocity_then_its_script)
{
    M_Setup("ring");
    Anm_SetScriptEntry(M_Script(86), &m_Ring);
    EFFECT *const effect = EffectPool_SpawnMoving(
        SIDE_P1, EFFECT_RING, m_Origin, (VEC3) { 0.5f, 40.0f, 6.0f }, 1,
        COLOR_WHITE);
    CHECK(effect->angle == 0.5f);
    CHECK(effect->radius == 40.0f);
    CHECK(effect->ring.width == 6.0f);
    CHECK(effect->origin.x == 10.0f);
    CHECK_EQ_INT(effect->ring.segments, 0x18);
    Chain_RunCalc();
    CHECK(effect->ring.width == 8.0f);
    CHECK(effect->radius == 0.0f);
    CHECK_EQ_INT(effect->ring.segments, 6);
    CHECK(effect->ring.waves == 2.0f);
    Chain_RunCalc();
    CHECK(effect->radius == 50.0f);
    CHECK(effect->ring.radius_y == 20.0f);
    M_Tick();
    // A strip of 6 segments draws one quad for each.
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 6);
    M_Teardown();
}

TEST(a_sent_bullet_curves_to_its_target_and_fires_there)
{
    M_SetupSides("send_bullet");
    const VEC3 pos = { 100.0f, 300.0f, 0.0f };
    const VEC3 target = { 20.0f, 50.0f, 0.0f };
    const EFFECT_SEND send = {
        .from = SIDE_P1,
        .sprite = 2,
        .color = 6,
        .speed = 2.0f,
    };
    EFFECT *const effect =
        EffectPool_Send(EFFECT_SEND_BULLET, pos, target, &send);
    CHECK_EQ_INT(effect->type, EFFECT_SEND_BULLET);
    CHECK_EQ_INT(effect->side, SIDE_SHARED);
    CHECK(effect->send.start.x == 100.0f && effect->send.start.y == 300.0f);
    const VEC3 end = Playfield_ToScreen(SIDE_P2, target);
    CHECK(effect->send.end.x == end.x && effect->send.end.y == end.y);
    CHECK(effect->send.frames >= 60.0f && effect->send.frames < 160.0f);
    CHECK_EQ_INT(effect->send.load.color, 6);
    Chain_RunCalc();
    CHECK(effect->active && !effect->hidden);
    CHECK(M_FirstBullet(SIDE_P2) == nullptr);
    const int32_t frames = M_RunUntilEnded(effect);
    CHECK_EQ_INT(frames, (int32_t)ceilf(effect->send.frames));
    const BULLET *const bullet = M_FirstBullet(SIDE_P2);
    CHECK(bullet != nullptr);
    // It starts 4 steps back for its spawn sprite, each under 3.
    CHECK(fabsf(bullet->pos.x - 20.0f) < 15.0f);
    CHECK(fabsf(bullet->pos.y - 50.0f) < 15.0f);
    CHECK_EQ_INT(bullet->sent_count, 1);
    CHECK(bullet->color == 5 || bullet->color == 3);
    CHECK(M_FirstBullet(SIDE_P1) == nullptr);
    M_Teardown();
}

TEST(a_sent_bullet_hides_until_its_wait_ends)
{
    M_SetupSides("send_wait");
    const EFFECT_SEND send = { .from = SIDE_P2, .wait = 3.0f };
    EFFECT *const effect =
        EffectPool_Send(EFFECT_SEND_BULLET, m_Origin, m_Origin, &send);
    CHECK_EQ_INT(effect->type, EFFECT_SEND_BULLET + 1);
    for (int32_t i = 0; i < 3; i++) {
        Chain_RunCalc();
        CHECK(effect->hidden);
        CHECK(effect->pos.x == 10.0f);
    }
    Chain_RunCalc();
    CHECK(!effect->hidden);
    CHECK(effect->send.load.wait == 0.0f);
    CHECK_EQ_INT(effect->timer.current, 1);
    M_Teardown();
}

// test_th09_enemy lands the spirit at the curve's end.
TEST(a_sent_spirit_heads_for_the_other_side)
{
    M_SetupSides("send_spirit");
    const VEC3 target = { -30.0f, 100.0f, 0.0f };
    const EFFECT_SEND send = { .from = SIDE_P2 };
    EFFECT *const effect =
        EffectPool_Send(EFFECT_SEND_SPIRIT, m_Origin, target, &send);
    CHECK_EQ_INT(effect->type, EFFECT_SEND_SPIRIT + 1);
    const VEC3 end = Playfield_ToScreen(SIDE_P1, target);
    CHECK(effect->send.end.x == end.x && effect->send.end.y == end.y);
    M_Teardown();
}

// Sets the players' state that only their own update sets.
static PLAYER *M_Player(const SIDE_ID side)
{
    return (PLAYER *)&g_Players[side];
}

// Spawns a focus area of type on P1, away from the player, and runs one
// update.
static EFFECT *M_SpawnFocus(const EFFECT_TYPE type)
{
    M_Player(SIDE_P1)->pos = (VEC3) { 30.0f, 300.0f, 0.0f };
    EFFECT *const effect = EffectPool_Spawn(SIDE_P1, type, m_Origin, 1, 0);
    Chain_RunCalc();
    return effect;
}

TEST(the_player_aura_follows_its_sides_player)
{
    M_SetupSides("aura");
    EFFECT *const effect = M_SpawnFocus(EFFECT_PLAYER_AURA);
    CHECK(effect->pos.x == 30.0f && effect->pos.y == 300.0f);
    M_Teardown();
}

TEST(a_focus_circle_grows_to_its_size_on_the_player)
{
    M_SetupSides("focus_circle");
    EFFECT *const effect = M_SpawnFocus(EFFECT_FOCUS_CIRCLE);
    CHECK(effect->radius == 20.0f);
    CHECK(effect->pos.x == 30.0f && effect->pos.y == 300.0f);
    for (int32_t i = 0; i < 30; i++) {
        Chain_RunCalc();
    }
    CHECK(effect->radius == 96.0f);
    M_Tick();
    // 32 rim vertices around the center make 16 quads.
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 16);
    M_Teardown();
}

TEST(focus_circle_25_rises_one_and_a_half_radii_above_the_player)
{
    M_SetupSides("focus_raised");
    EFFECT *const effect = M_SpawnFocus(25);
    CHECK(effect->radius == 20.0f);
    CHECK(effect->pos.y == 300.0f - 30.0f);
    M_Teardown();
}

TEST(a_focus_cone_widens_after_30_frames)
{
    M_SetupSides("focus_cone");
    EFFECT *const effect = M_SpawnFocus(EFFECT_FOCUS_CONE);
    for (int32_t i = 0; i < 30; i++) {
        CHECK(effect->spread == 0.01f);
        Chain_RunCalc();
    }
    CHECK(effect->spread > 0.0109f && effect->spread < 0.0111f);
    M_Teardown();
}

TEST(a_focus_sector_opens_and_turns_away_from_the_last_move)
{
    M_SetupSides("focus_sector");
    M_Player(SIDE_P1)->move.angle = MATH_HALF_PI;
    EFFECT *const effect = M_SpawnFocus(EFFECT_FOCUS_SECTOR);
    CHECK(effect->radius == 160.0f);
    CHECK(effect->spread == 0.05235988f);
    CHECK(fabsf(effect->angle + MATH_HALF_PI) < 0.00001f);
    M_Player(SIDE_P1)->move.angle = 0.0f;
    Chain_RunCalc();
    // A quarter of the way from -pi / 2 to pi, the shorter way round.
    CHECK(effect->angle > -1.97f && effect->angle < -1.96f);
    for (int32_t i = 0; i < 40; i++) {
        Chain_RunCalc();
    }
    CHECK(effect->spread >= MATH_HALF_PI);
    M_Teardown();
}

TEST(the_upward_sector_stays_up)
{
    M_SetupSides("focus_sector_up");
    M_Player(SIDE_P1)->move.angle = 0.0f;
    EFFECT *const effect = M_SpawnFocus(EFFECT_FOCUS_SECTOR_UP);
    CHECK(effect->radius == 128.0f);
    CHECK(effect->angle == -MATH_HALF_PI);
    CHECK(effect->spread == 0.031415928f);
    M_Teardown();
}

TEST(twin_arcs_draw_one_fan)
{
    M_SetupSides("focus_twin_arcs");
    EFFECT *const effect = M_SpawnFocus(EFFECT_FOCUS_TWIN_ARCS);
    CHECK(effect->radius == 24.0f);
    M_Tick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 16);
    M_Teardown();
}

TEST(the_focus_petals_turn_and_draw_seven_fans)
{
    M_SetupSides("focus_petals");
    EFFECT *const effect = M_SpawnFocus(EFFECT_FOCUS_PETALS);
    CHECK(effect->radius == 36.0f);
    CHECK(effect->angle == 0.05235988f);
    M_Tick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 16 + 6 * 8);
    M_Teardown();
}

TEST(the_pentagram_leans_the_way_the_player_moves)
{
    M_SetupSides("focus_pentagram");
    M_Player(SIDE_P1)->move.delta.x = -1.0f;
    EFFECT *const effect = M_SpawnFocus(EFFECT_FOCUS_PENTAGRAM);
    CHECK(effect->radius == 22.0f);
    const float leaned =
        -MATH_HALF_PI + (-MATH_PI_RATIO(2, 3) + MATH_HALF_PI) * 0.02f;
    CHECK(effect->angle == leaned);
    M_Player(SIDE_P1)->move.delta.x = 0.0f;
    Chain_RunCalc();
    CHECK(effect->angle > leaned);
    M_Tick();
    // A center and 11 rim vertices make 5 quads.
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 5);
    M_Teardown();
}

TEST(the_focus_flash_shrinks_then_hides)
{
    M_SetupSides("focus_flash");
    EFFECT *const effect = M_SpawnFocus(EFFECT_FOCUS_FLASH);
    CHECK(effect->radius == 608.0f);
    for (int32_t i = 0; i < 19; i++) {
        Chain_RunCalc();
    }
    CHECK(effect->radius == 0.0f && !effect->hidden);
    Chain_RunCalc();
    CHECK(effect->hidden);
    M_Tick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 0);
    M_Teardown();
}

TEST(focus_bands_reach_across_the_play_area)
{
    M_SetupSides("focus_bands");
    EFFECT *const down = M_SpawnFocus(EFFECT_FOCUS_BAND);
    CHECK(down->radius == 0.5f);
    M_Tick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 2);
    down->active = false;
    EffectPool_Spawn(SIDE_P1, 37, m_Origin, 1, 0);
    Chain_RunCalc();
    M_Tick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 4);
    M_Teardown();
}

TEST(an_impact_opens_then_shakes_its_rings_and_ends)
{
    M_SetupSides("impact");
    EFFECT *const effect = M_SpawnFocus(EFFECT_IMPACT);
    CHECK(effect->impact.radius == 0.0f);
    Chain_RunCalc();
    CHECK(effect->impact.radius > 2.5f && effect->impact.radius < 2.6f);
    M_Tick();
    // The disc's 16 quads and the first ring's 31 lines.
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 16 + 31);
    for (int32_t i = 0; i < 49; i++) {
        Chain_RunCalc();
    }
    CHECK(effect->impact.fading);
    CHECK(effect->impact.radius == 64.0f);
    CHECK_EQ_INT(effect->timer.current, 1);
    Chain_RunCalc();
    CHECK(effect->impact.shakes[3][31] != 0.0f);
    CHECK(fabsf(effect->impact.shakes[0][0]) <= 1.0f);
    M_Tick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 16 + 4 * 31);
    CHECK_EQ_INT(GfxRecorder_Quad(16)->state.blend, GFX_BLEND_ALPHA);
    CHECK_EQ_INT(M_RunUntilEnded(effect), 29);
    M_Teardown();
}
