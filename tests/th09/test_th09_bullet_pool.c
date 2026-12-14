#include "tests/chain_probe.h"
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

#include "core/base/hook.h"
#include "core/base/memory.h"
#include "core/math/common.h"
#include "stg/chain.h"
#include "stg/random.h"

#include <math.h>

#define INSTR(op_, time_, ...)                                                 \
    {                                                                          \
        .opcode = (op_),                                                       \
        .time = (time_),                                                       \
        .args = { __VA_ARGS__ },                                               \
    }
#define M_SPRITE 3
#define M_SPRITE_OP 3
#define M_END_OP -1
#define M_LAST_SCRIPT 107

static char *m_Directory;

// Shows M_SPRITE until frame 1000.
static ANM_INSTR m_LongInstrs[] = {
    INSTR(M_SPRITE_OP, 0, { .i = M_SPRITE }),
    INSTR(M_END_OP, 1000),
};

static ANM_SCRIPT m_Long = { m_LongInstrs, 2, 0 };

// Shows M_SPRITE and ends at frame 2: one step after the start.
static ANM_INSTR m_ShortInstrs[] = {
    INSTR(M_SPRITE_OP, 0, { .i = M_SPRITE }),
    INSTR(M_END_OP, 2),
};

static ANM_SCRIPT m_Short = { m_ShortInstrs, 2, 0 };

static void M_Reset([[maybe_unused]] const SIDE_ID side)
{
}

static void M_Start(
    [[maybe_unused]] const SIDE_ID side, [[maybe_unused]] const float release)
{
}

static PLAYER_INPUT M_Control([[maybe_unused]] const SIDE_ID side)
{
    return (PLAYER_INPUT) {};
}

static const PLAYER_STRATEGY m_Idle = {
    .init = M_Reset,
    .start = M_Start,
    .reset = M_Reset,
    .control = M_Control,
};

// Loads etama.anm with every bullet script running script, which shows
// one 16 x 16 sprite, then registers both sides. Registering a player
// zeroes it, so the players start each test with no threats and their
// graze boxes at 0, 0; removed, they keep what the bullets hand them.
static void M_SetupWith(const char *const case_name, ANM_SCRIPT *const script)
{
    Playfield_Reset();
    GameTime_Resume();
    m_Directory = TestDir_Prepare(case_name);
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 64, 64, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 8.0f, 8.0f);
    AnmBuilder_WriteFile(&builder, m_Directory, "etama.anm");
    // Reimu's files, for the tests that register a player.
    AnmBuilder_WriteFile(&builder, m_Directory, "pl00.anm");
    Th09Data_WriteSht(m_Directory, "pl00.sht");
    Th09Data_OpenFiles(m_Directory);
    Random_Seed(99);
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    CHECK(Result_Log(
        Anm_Load(ANM_SLOT_BULLET, "etama.anm", EFFECT_FIRST_SCRIPT),
        LOG_LEVEL_ERROR));
    const ANM_SPRITE sprite = {
        .slot = ANM_SLOT_BULLET,
        .width = 16.0f,
        .height = 16.0f,
        .scale_x = 1.0f,
        .scale_y = 1.0f,
    };
    Anm_SetSpriteEntry(M_SPRITE, &sprite);
    for (int32_t i = 0; i <= M_LAST_SCRIPT; i++) {
        Anm_SetScriptEntry(EFFECT_FIRST_SCRIPT + i, script);
    }
    Session_Reset();
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        Session_SetCharacter(side, CHARACTER_REIMU);
        CHECK(Result_Log(Player_Register(side, &m_Idle), LOG_LEVEL_ERROR));
        Player_Remove(side);
        CHECK(Result_Log(BulletPool_Register(side), LOG_LEVEL_ERROR));
    }
}

static void M_Setup(const char *const case_name)
{
    M_SetupWith(case_name, &m_Long);
}

static void M_Teardown(void)
{
    Hook_Clear();
    Chain_Shutdown();
    Anm_Shutdown();
    Th09Data_Unmount();
    Mem_Free(m_Directory);
}

// Returns a pattern of columns bullets of type 1 in a row, at pos.
static BULLET_SHOOTER M_Shooter(const int16_t columns, const VEC3 pos)
{
    BULLET_SHOOTER shooter;
    BulletPool_ResetShooter(&shooter);
    shooter.type = 1;
    shooter.pos = pos;
    shooter.aim = BULLET_AIM_FAN;
    shooter.columns = columns;
    shooter.rows = 1;
    return shooter;
}

static bool M_Near(const float actual, const float expected)
{
    return fabsf(actual - expected) < 0.01f;
}

// Runs count frames of the update.
static void M_Frames(const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        Chain_RunCalc();
    }
}

TEST(registering_chains_the_sides_in_order)
{
    M_Setup("register");
    const CHAIN_ELEM *const calc = ChainProbe_GetCalc()->next;
    const CHAIN_ELEM *const draw = ChainProbe_GetDraw()->next;
    CHECK_EQ_INT(calc->priority, 0xc);
    CHECK_EQ_INT(calc->next->priority, 0xd);
    CHECK(calc->next->next == nullptr);
    CHECK_EQ_INT(draw->priority, 0x15);
    CHECK_EQ_INT(draw->next->priority, 0x16);
    CHECK(draw->next->next == nullptr);
    // The types take their sizes from their sprites.
    CHECK_EQ_INT(g_BulletPools[SIDE_P1].types[1].size_class, 3);
    CHECK(g_BulletPools[SIDE_P2].types[1].hitbox_size.x == 6.0f);
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        BulletPool_Remove(side);
    }
    CHECK(ChainProbe_GetCalc()->next == nullptr);
    CHECK(ChainProbe_GetDraw()->next == nullptr);
    M_Teardown();
}

TEST(a_full_set_returns_its_first_bullet)
{
    M_Setup("full");
    const BULLET_POOL *const pool = &g_BulletPools[SIDE_P2];
    const BULLET_SHOOTER shooter =
        M_Shooter(BULLET_ATTACK_COUNT, (VEC3) { 0.0f, 100.0f, 0.0f });
    const BULLET *const last =
        BulletPool_FirePattern(SIDE_P2, BULLET_SET_ATTACK, &shooter);
    CHECK(last == &pool->bullets[BULLET_ATTACK_COUNT - 1]);
    CHECK_EQ_INT(pool->bullets[BULLET_ATTACK_COUNT].state, BULLET_FREE);
    const BULLET_SHOOTER more = M_Shooter(2, (VEC3) { 0.0f, 100.0f, 0.0f });
    CHECK(
        BulletPool_FirePattern(SIDE_P2, BULLET_SET_ATTACK, &more)
        == &pool->bullets[0]);
    CHECK(
        BulletPool_FirePattern(SIDE_P2, BULLET_SET_SCRIPT, &more)
        == &pool->bullets[BULLET_ATTACK_COUNT + 1]);
    CHECK_EQ_INT(g_BulletPools[SIDE_P1].bullets[0].state, BULLET_FREE);
    M_Teardown();
}

TEST(a_ring_adds_its_angles_one_at_a_time)
{
    M_Setup("ring");
    BULLET_SHOOTER shooter = M_Shooter(3, (VEC3) { 0.0f, 100.0f, 0.0f });
    shooter.aim = BULLET_AIM_RING;
    shooter.rows = 2;
    shooter.angle1 = 0.1f;
    shooter.angle2 = 0.1f;
    BulletPool_FirePattern(SIDE_P1, BULLET_SET_ATTACK, &shooter);
    // Row 1, column 1: 2.09439516f + 0.1f, then + 0.1f, rounds down where
    // 2.09439516f + 0.2f rounds up.
    CHECK(g_BulletPools[SIDE_P1].bullets[4].angle == 2.29439497f);
    // A ring of random speeds sums its angle the same way.
    shooter.aim = BULLET_AIM_RING_RANDOM_SPEED;
    shooter.speed1 = 2.0f;
    shooter.speed2 = 1.0f;
    BulletPool_FirePattern(SIDE_P1, BULLET_SET_ATTACK, &shooter);
    CHECK(g_BulletPools[SIDE_P1].bullets[10].angle == 2.29439497f);
    M_Teardown();
}

TEST(the_update_counts_each_set_and_hands_grazing_bullets_to_the_player)
{
    M_Setup("update");
    // The graze box sits at 0, 0: the bullet at y 40 grazes, the one at
    // 300 does not.
    const BULLET_SHOOTER near = M_Shooter(1, (VEC3) { 0.0f, 40.0f, 0.0f });
    const BULLET_SHOOTER far = M_Shooter(1, (VEC3) { 0.0f, 300.0f, 0.0f });
    BulletPool_FirePattern(SIDE_P1, BULLET_SET_ATTACK, &near);
    BulletPool_FirePattern(SIDE_P1, BULLET_SET_SCRIPT, &far);
    Chain_RunCalc();
    const BULLET_POOL *const pool = &g_BulletPools[SIDE_P1];
    CHECK_EQ_INT(pool->count, 2);
    CHECK_EQ_INT(pool->counts[BULLET_SET_ATTACK], 1);
    CHECK_EQ_INT(pool->counts[BULLET_SET_SCRIPT], 1);
    CHECK(pool->bullets[0].grazed);
    CHECK(!pool->bullets[BULLET_ATTACK_COUNT].grazed);
    CHECK_EQ_INT(g_Players[SIDE_P1].threats.count, 1);
    CHECK(g_Players[SIDE_P1].threats.items[0].tag == &pool->bullets[0]);
    CHECK(g_Players[SIDE_P1].threats.items[0].size.x == 3.0f);
    CHECK_EQ_INT(g_Players[SIDE_P2].threats.count, 0);
    M_Teardown();
}

TEST(a_struck_bullet_fades_on_its_own_side)
{
    M_Setup("struck");
    const BULLET_SHOOTER shooter = M_Shooter(1, (VEC3) { 0.0f, 100.0f, 0.0f });
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        BulletPool_FirePattern(side, BULLET_SET_ATTACK, &shooter);
    }
    const BULLET *const bullet = &g_BulletPools[SIDE_P2].bullets[0];
    Hook_Call(PLAYER_EVENT_STRUCK, (void *)bullet);
    CHECK_EQ_INT(bullet->state, BULLET_FADING);
    CHECK_EQ_INT(g_BulletPools[SIDE_P1].bullets[0].state, BULLET_FLYING);
    M_Teardown();
}

TEST(a_spawning_bullet_creeps_until_its_sprite_ends_then_flies)
{
    M_SetupWith("spawn", &m_Short);
    BULLET_SHOOTER shooter = M_Shooter(1, (VEC3) { 0.0f, 100.0f, 0.0f });
    shooter.angle1 = MATH_HALF_PI;
    shooter.speed1 = 5.0f;
    shooter.flags = BULLET_FLAG_SPAWN_2 | BULLET_FLAG_SPAWN_3;
    const BULLET *const bullet =
        BulletPool_FirePattern(SIDE_P1, BULLET_SET_SCRIPT, &shooter);
    // The first spawn flag wins, and the bullet starts 4 frames back.
    CHECK_EQ_INT(bullet->state, BULLET_SPAWNING_2);
    CHECK(M_Near(bullet->pos.y, 80.0f));
    M_Frames(1);
    CHECK_EQ_INT(bullet->state, BULLET_SPAWNING_2);
    CHECK(M_Near(bullet->pos.y, 82.0f));
    // The frame the sprite ends, the bullet creeps, then flies.
    M_Frames(1);
    CHECK_EQ_INT(bullet->state, BULLET_FLYING);
    CHECK(M_Near(bullet->pos.y, 89.0f));
    M_Frames(1);
    CHECK(M_Near(bullet->pos.y, 94.0f));
    M_Teardown();
}

TEST(a_fading_bullet_drifts_at_half_speed_until_its_sprite_ends)
{
    M_SetupWith("fade", &m_Short);
    BULLET_SHOOTER shooter = M_Shooter(1, (VEC3) { 0.0f, 100.0f, 0.0f });
    shooter.angle1 = MATH_HALF_PI;
    shooter.speed1 = 4.0f;
    const BULLET_COMMAND fade = { .flag = BULLET_FLAG_FADE };
    BulletPool_SetShooterCommand(&shooter, 0, fade);
    const BULLET *const bullet =
        BulletPool_FirePattern(SIDE_P1, BULLET_SET_SCRIPT, &shooter);
    CHECK_EQ_INT(bullet->state, BULLET_FADING);
    M_Frames(1);
    CHECK_EQ_INT(bullet->state, BULLET_FADING);
    CHECK(M_Near(bullet->pos.y, 102.0f));
    CHECK_EQ_INT(g_BulletPools[SIDE_P1].count, 1);
    M_Frames(1);
    CHECK_EQ_INT(bullet->state, BULLET_FREE);
    CHECK(M_Near(bullet->pos.y, 104.0f));
    M_Frames(1);
    CHECK_EQ_INT(g_BulletPools[SIDE_P1].count, 0);
    M_Teardown();
}

TEST(a_bounce_turns_a_bullet_back_from_the_wall_at_its_new_speed)
{
    M_Setup("bounce");
    BULLET_SHOOTER shooter = M_Shooter(1, (VEC3) { 140.0f, 100.0f, 0.0f });
    shooter.speed1 = 8.0f;
    const BULLET_COMMAND bounce = {
        .args = { 2.0f, 0.0f },
        .frames = 1,
        .flag = BULLET_FLAG_BOUNCE,
    };
    BulletPool_SetShooterCommand(&shooter, 0, bounce);
    const BULLET *const bullet =
        BulletPool_FirePattern(SIDE_P1, BULLET_SET_SCRIPT, &shooter);
    CHECK_EQ_INT(bullet->running, BULLET_FLAG_BOUNCE);
    // 148, then 156: half the sprite out past 144.
    M_Frames(2);
    CHECK(M_Near(bullet->pos.x, 156.0f));
    CHECK_EQ_INT(bullet->out_of_bounds_frames, 1);
    // Outside, it turns at 2 and stops bouncing after its one bounce; the
    // frame outside it had counts down again.
    M_Frames(1);
    CHECK(M_Near(bullet->velocity.x, -2.0f));
    CHECK(M_Near(bullet->speed, 2.0f));
    CHECK_EQ_INT(bullet->bounce.count, 1);
    CHECK_EQ_INT(bullet->running, 0);
    CHECK(M_Near(bullet->pos.x, 154.0f));
    CHECK_EQ_INT(bullet->out_of_bounds_frames, 0);
    CHECK_EQ_INT(bullet->state, BULLET_FLYING);
    M_Frames(1);
    CHECK(M_Near(bullet->pos.x, 152.0f));
    CHECK_EQ_INT(bullet->state, BULLET_FLYING);
    M_Teardown();
}

TEST(a_bounce_off_the_top_mirrors_the_angle)
{
    M_Setup("bounce_top");
    BULLET_SHOOTER shooter = M_Shooter(1, (VEC3) { 0.0f, 4.0f, 0.0f });
    shooter.angle1 = -MATH_HALF_PI;
    shooter.speed1 = 8.0f;
    const BULLET_COMMAND bounce = {
        .args = { -1.0f, 0.0f }, // keeps the bullet's speed
        .frames = 2,
        .flag = BULLET_FLAG_BOUNCE_NO_BOTTOM,
    };
    BulletPool_SetShooterCommand(&shooter, 0, bounce);
    const BULLET *const bullet =
        BulletPool_FirePattern(SIDE_P1, BULLET_SET_SCRIPT, &shooter);
    M_Frames(3);
    CHECK(M_Near(bullet->angle, MATH_HALF_PI));
    CHECK(M_Near(bullet->velocity.y, 8.0f));
    CHECK_EQ_INT(bullet->bounce.count, 1);
    CHECK_EQ_INT(bullet->running, BULLET_FLAG_BOUNCE_NO_BOTTOM);
    M_Teardown();
}

// Returns a laser shooter at 0, 100 that points right and grows by 4 a
// frame: it starts over 4 frames and hits from the 2nd, fires for 3,
// ends over 2 and hits for the first of them.
static BULLET_SHOOTER M_LaserShooter(void)
{
    BULLET_SHOOTER shooter;
    BulletPool_ResetShooter(&shooter);
    shooter.pos = (VEC3) { 0.0f, 100.0f, 0.0f };
    shooter.aim = BULLET_AIM_FAN;
    shooter.speed1 = 4.0f;
    shooter.laser.max_length = 64.0f;
    shooter.laser.width = 16.0f;
    shooter.laser.start_frames = 4;
    shooter.laser.hit_start_frame = 2;
    shooter.laser.firing_frames = 3;
    shooter.laser.end_frames = 2;
    shooter.laser.end_hit_frames = 1;
    return shooter;
}

TEST(a_laser_hands_itself_to_the_player_while_it_hits)
{
    M_Setup("laser");
    const BULLET_SHOOTER shooter = M_LaserShooter();
    const LASER *const laser = BulletPool_SpawnLaser(SIDE_P2, &shooter);
    CHECK(laser == &g_BulletPools[SIDE_P2].lasers[0]);
    CHECK(laser->active);
    CHECK_EQ_INT(laser->state, LASER_STARTING);
    const PLAYER *const player = &g_Players[SIDE_P2];
    // The threats after each frame. Starting hands the beam over from
    // frame 2, and twice in the frame that starts firing; ending in its
    // first frame.
    static const int32_t threats[] = { 0, 0, 1, 2, 4, 5, 6, 8, 8, 8 };
    for (int32_t i = 0; i < (int32_t)ARRAY_SIZE(threats); i++) {
        M_Frames(1);
        CHECK_EQ_INT(player->threats.count, threats[i]);
    }
    CHECK(!laser->active);
    CHECK_EQ_INT(g_Players[SIDE_P1].threats.count, 0);
    // While starting, the beam is as wide as it has grown: 8 of 16 at
    // timer 2, given as half each way and halved again.
    const PLAYER_THREAT *const starting = &player->threats.items[0];
    CHECK(M_Near(starting->pos.x, 6.0f));
    CHECK(M_Near(starting->pos.y, 100.0f));
    CHECK(M_Near(starting->size.x, 2.0f));
    CHECK(M_Near(starting->size.y, 4.0f));
    CHECK(starting->tag == nullptr);
    // While firing, it spans its length: 24 at the 6th frame.
    const PLAYER_THREAT *const firing = &player->threats.items[4];
    CHECK(M_Near(firing->pos.x, 12.0f));
    CHECK(M_Near(firing->size.x, 12.0f));
    CHECK(M_Near(firing->origin.y, 100.0f));
    M_Teardown();
}

TEST(a_laser_without_an_ending_and_a_full_set_of_lasers)
{
    M_Setup("laser_spare");
    BULLET_SHOOTER shooter = M_LaserShooter();
    shooter.laser.start_frames = 0;
    shooter.laser.end_frames = 0;
    const LASER *const laser = BulletPool_SpawnLaser(SIDE_P1, &shooter);
    // Without start frames it fires at once; without end frames it ends
    // as it stops firing.
    CHECK_EQ_INT(laser->state, LASER_FIRING);
    M_Frames(3);
    CHECK(laser->active);
    M_Frames(1);
    CHECK(!laser->active);
    CHECK_EQ_INT(laser->state, LASER_ENDING);
    for (int32_t i = 0; i < LASER_COUNT; i++) {
        CHECK(
            BulletPool_SpawnLaser(SIDE_P1, &shooter)
            == &g_BulletPools[SIDE_P1].lasers[i]);
    }
    const LASER *const spare = BulletPool_SpawnLaser(SIDE_P1, &shooter);
    CHECK(spare != nullptr);
    CHECK(
        spare < g_BulletPools[SIDE_P1].lasers
        || spare >= g_BulletPools[SIDE_P1].lasers + LASER_COUNT);
    M_Teardown();
}

TEST(resetting_a_side_frees_its_bullets_and_lasers_and_keeps_its_types)
{
    M_Setup("reset");
    const BULLET_SHOOTER shooter = M_Shooter(3, (VEC3) { 0.0f, 100.0f, 0.0f });
    const BULLET_SHOOTER beam = M_LaserShooter();
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        BulletPool_FirePattern(side, BULLET_SET_ATTACK, &shooter);
        BulletPool_FirePattern(side, BULLET_SET_SCRIPT, &shooter);
        BulletPool_SpawnLaser(side, &beam);
    }
    BulletPool_Reset(SIDE_P1);
    const BULLET_POOL *const p1 = &g_BulletPools[SIDE_P1];
    const BULLET_POOL *const p2 = &g_BulletPools[SIDE_P2];
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        CHECK_EQ_INT(p1->bullets[i].state, BULLET_FREE);
    }
    CHECK(!p1->lasers[0].active);
    CHECK_EQ_INT(p1->types[1].size_class, 3);
    CHECK_EQ_INT(p2->bullets[0].state, BULLET_FLYING);
    CHECK_EQ_INT(p2->bullets[BULLET_ATTACK_COUNT + 2].state, BULLET_FLYING);
    CHECK(p2->lasers[0].active);
    // The next pattern starts from the first slot again.
    CHECK(
        BulletPool_FirePattern(SIDE_P1, BULLET_SET_ATTACK, &shooter)
        == &p1->bullets[2]);
    M_Teardown();
}

TEST(a_send_area_takes_the_bullets_of_type_0_and_scores_them)
{
    M_Setup("send");
    CHECK(Result_Log(Player_Register(SIDE_P1, &m_Idle), LOG_LEVEL_ERROR));
    const VEC3 at = { 0.0f, 100.0f, 0.0f };
    const PLAYER_AREA *const area =
        Player_AddArea(SIDE_P1, PLAYER_AREA_SEND, at, 64.0f, 64.0f, 0, 9, 0);
    BULLET_SHOOTER sent = M_Shooter(1, at);
    sent.type = 0;
    BULLET_SHOOTER resisting = sent;
    resisting.flags = BULLET_FLAG_RESIST_CLEAR;
    const BULLET_SHOOTER kept = M_Shooter(1, at);
    BulletPool_FirePattern(SIDE_P1, BULLET_SET_SCRIPT, &sent);
    BulletPool_FirePattern(SIDE_P1, BULLET_SET_SCRIPT, &resisting);
    BulletPool_FirePattern(SIDE_P1, BULLET_SET_SCRIPT, &kept);
    M_Frames(1);
    const BULLET *const bullets = &g_BulletPools[SIDE_P1].bullets[0];
    // A resisting bullet is sent too, and flies on. The effect that
    // carries a sent bullet to the other side is not ported yet.
    CHECK_EQ_INT(bullets[BULLET_ATTACK_COUNT].state, BULLET_FADING);
    CHECK_EQ_INT(bullets[BULLET_ATTACK_COUNT + 1].state, BULLET_FLYING);
    CHECK_EQ_INT(bullets[BULLET_ATTACK_COUNT + 2].state, BULLET_FLYING);
    CHECK_EQ_INT(area->hits, 2);
    // 50 points for each, in tens.
    CHECK_EQ_INT((int32_t)g_Session->sides[SIDE_P1].score.value, 10);
    CHECK_EQ_INT((int32_t)g_Session->sides[SIDE_P2].score.value, 0);
    Player_Remove(SIDE_P1);
    M_Teardown();
}

TEST(a_scatter_holds_every_bullet_then_speeds_it_up_at_a_random_angle)
{
    M_Setup("scatter");
    const ANM_SPRITE colored = {
        .slot = ANM_SLOT_BULLET,
        .width = 16.0f,
        .height = 16.0f,
        .scale_x = 1.0f,
        .scale_y = 1.0f,
    };
    Anm_SetSpriteEntry(M_SPRITE + 15, &colored);
    const VEC3 at = { 0.0f, 100.0f, 0.0f };
    BULLET_SHOOTER shooter = M_Shooter(2, at);
    shooter.angle1 = MATH_HALF_PI;
    shooter.speed1 = 2.0f;
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        BulletPool_FirePattern(side, BULLET_SET_SCRIPT, &shooter);
    }
    BulletPool_Scatter(SIDE_P1, 1.0f);
    const BULLET *const p1 = &g_BulletPools[SIDE_P1].bullets[0];
    const BULLET *const p2 = &g_BulletPools[SIDE_P2].bullets[0];
    for (int32_t i = BULLET_ATTACK_COUNT; i < BULLET_ATTACK_COUNT + 2; i++) {
        CHECK(p1[i].velocity.x == 0.0f && p1[i].velocity.y == 0.0f);
        CHECK_EQ_INT(p1[i].type, 1);
        CHECK_EQ_INT(p1[i].sprites.flying.sprite, M_SPRITE + 15);
        CHECK_EQ_INT(p2[i].sprites.flying.sprite, M_SPRITE + 15);
    }
    // On the other side, the first slot of the set is even in the
    // original's count, which has a spare slot before it.
    CHECK_EQ_INT(p2[BULLET_ATTACK_COUNT].type, 0);
    CHECK_EQ_INT(p2[BULLET_ATTACK_COUNT + 1].type, 1);
    const VEC3 held = p1[BULLET_ATTACK_COUNT].pos;
    M_Frames(61);
    CHECK(p1[BULLET_ATTACK_COUNT].pos.x == held.x);
    CHECK(p1[BULLET_ATTACK_COUNT].pos.y == held.y);
    M_Frames(1);
    const float x = p1[BULLET_ATTACK_COUNT].pos.x - held.x;
    const float y = p1[BULLET_ATTACK_COUNT].pos.y - held.y;
    CHECK(M_Near(sqrtf(x * x + y * y), 1.0f));
    M_Teardown();
}

// Registers both sides again with sprites height high, then fires two
// bullets of type 1 on each side in the first slots of the script set.
static void M_FireSprites(const float height)
{
    const ANM_SPRITE sprite = {
        .slot = ANM_SLOT_BULLET,
        .width = 16.0f,
        .height = height,
        .scale_x = 1.0f,
        .scale_y = 1.0f,
    };
    Anm_SetSpriteEntry(M_SPRITE, &sprite);
    Anm_SetSpriteEntry(M_SPRITE + 15, &sprite);
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        BulletPool_Remove(side);
        CHECK(Result_Log(BulletPool_Register(side), LOG_LEVEL_ERROR));
    }
    const VEC3 at = { 0.0f, 100.0f, 0.0f };
    const BULLET_SHOOTER shooter = M_Shooter(2, at);
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        BulletPool_FirePattern(side, BULLET_SET_SCRIPT, &shooter);
    }
}

#define M_LAST_COLORED (EFFECT_FIRST_SCRIPT + 0x156)

// Show the last sprite the other side recolors, and the one after it.
static ANM_INSTR m_LastColoredInstrs[] = {
    INSTR(M_SPRITE_OP, 0, { .i = M_LAST_COLORED }),
    INSTR(M_END_OP, 1000),
};

static ANM_SCRIPT m_LastColored = { m_LastColoredInstrs, 2, 0 };

static ANM_INSTR m_UncoloredInstrs[] = {
    INSTR(M_SPRITE_OP, 0, { .i = M_LAST_COLORED + 1 }),
    INSTR(M_END_OP, 1000),
};

static ANM_SCRIPT m_Uncolored = { m_UncoloredInstrs, 2, 0 };

TEST(a_scatter_keeps_the_color_of_the_last_types_on_the_other_side)
{
    M_Setup("scatter_last_types");
    const ANM_SPRITE small = {
        .slot = ANM_SLOT_BULLET,
        .width = 16.0f,
        .height = 16.0f,
        .scale_x = 1.0f,
        .scale_y = 1.0f,
    };
    for (int32_t i = 0; i < 2; i++) {
        Anm_SetSpriteEntry(M_LAST_COLORED + i, &small);
        Anm_SetSpriteEntry(M_LAST_COLORED + i + 15, &small);
    }
    // Types 1 and 2 fly with scripts 1 and 2.
    Anm_SetScriptEntry(EFFECT_FIRST_SCRIPT + 1, &m_Uncolored);
    Anm_SetScriptEntry(EFFECT_FIRST_SCRIPT + 2, &m_LastColored);
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        BulletPool_Remove(side);
        CHECK(Result_Log(BulletPool_Register(side), LOG_LEVEL_ERROR));
    }
    const VEC3 at = { 0.0f, 100.0f, 0.0f };
    BULLET_SHOOTER shooter = M_Shooter(1, at);
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        BulletPool_FirePattern(side, BULLET_SET_SCRIPT, &shooter);
    }
    shooter.type = 2;
    BulletPool_FirePattern(SIDE_P2, BULLET_SET_SCRIPT, &shooter);
    BulletPool_Scatter(SIDE_P1, 1.0f);
    const BULLET *const p1 = &g_BulletPools[SIDE_P1].bullets[0];
    const BULLET *const p2 = &g_BulletPools[SIDE_P2].bullets[0];
    const int32_t first = BULLET_ATTACK_COUNT;
    CHECK_EQ_INT(p1[first].sprites.flying.sprite, M_LAST_COLORED + 16);
    CHECK_EQ_INT(p2[first].sprites.flying.sprite, M_LAST_COLORED + 1);
    CHECK_EQ_INT(p2[first + 1].sprites.flying.sprite, M_LAST_COLORED + 15);
    M_Teardown();
}

TEST(a_scatter_turns_only_bullets_exactly_16_high_to_type_0)
{
    M_Setup("scatter_15_high");
    M_FireSprites(15.0f);
    BulletPool_Scatter(SIDE_P1, 1.0f);
    const BULLET *const p2 = &g_BulletPools[SIDE_P2].bullets[0];
    CHECK_EQ_INT(p2[BULLET_ATTACK_COUNT].type, 1);
    CHECK_EQ_INT(p2[BULLET_ATTACK_COUNT].sprites.flying.sprite, M_SPRITE + 15);
    M_Teardown();
}

TEST(a_scatter_keeps_the_color_of_bullets_taller_than_16)
{
    M_Setup("scatter_tall");
    M_FireSprites(32.0f);
    BulletPool_Scatter(SIDE_P1, 1.0f);
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        const BULLET *const bullets = &g_BulletPools[side].bullets[0];
        const BULLET *const bullet = &bullets[BULLET_ATTACK_COUNT];
        CHECK_EQ_INT(bullet->sprites.flying.sprite, M_SPRITE);
        CHECK_EQ_INT(bullet->type, 1);
    }
    M_Teardown();
}

TEST(a_scatter_skips_free_slots)
{
    M_Setup("scatter_free");
    M_FireSprites(16.0f);
    const BULLET *const free = &g_BulletPools[SIDE_P2].bullets[0];
    CHECK_EQ_INT(free->state, BULLET_FREE);
    BulletPool_Scatter(SIDE_P1, 1.0f);
    // A stopped bullet waits.
    CHECK_EQ_INT(free->flags, 0);
    CHECK_EQ_INT(free->commands[0].flag, 0);
    M_Teardown();
}

TEST(a_scatter_from_p2_treats_p1_as_the_other_side)
{
    M_Setup("scatter_p2");
    M_FireSprites(16.0f);
    BulletPool_Scatter(SIDE_P2, 1.0f);
    const BULLET *const p1 = &g_BulletPools[SIDE_P1].bullets[0];
    const BULLET *const p2 = &g_BulletPools[SIDE_P2].bullets[0];
    CHECK_EQ_INT(p1[BULLET_ATTACK_COUNT].type, 0);
    CHECK_EQ_INT(p2[BULLET_ATTACK_COUNT].type, 1);
    CHECK_EQ_INT(p2[BULLET_ATTACK_COUNT].sprites.flying.sprite, M_SPRITE + 15);
    M_Teardown();
}
