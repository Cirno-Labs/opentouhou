#include "tests/random_reference.h"
#include "tests/test.h"
#include "tests/th07/fakes/fake.h"
#include "tests/th07/th07_play_setup.h"
#include "th07/anm.h"
#include "th07/bullet_pool.h"
#include "th07/effect_pool.h"
#include "th07/enemy.h"
#include "th07/enemy/ecl/vm.h"
#include "th07/game_time.h"
#include "th07/player.h"
#include "th07/session.h"
#include "th07/sound.h"
#include "th07/stage.h"

#include "core/base/assert.h"
#include "core/base/color.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/chain.h"
#include "stg/random.h"

#include <string.h>

#define M_SEED 99
// The pattern functions fire into the slots from here on.
#define M_FIRED 512
#define M_SLOW_SPRITE 0x26f
#define M_UNTURNED_SPRITE 0x27c
// The bullet types whose sprites start at PLAY_SETUP_SPRITE_16,
// PLAY_SETUP_SPRITE_32 and PLAY_SETUP_SPRITE_64.
#define M_SMALL_TYPE 1
#define M_HIGH_TYPE 7
#define M_TALL_TYPE 10
#define M_TALL_HEIGHT 61.0f

// What each spawned enemy's script starts with.
typedef struct {
    int16_t sub;
    ECL_VARS vars;
    VEC3 pos;
} M_SPAWN_CALL;

static ENEMY m_Enemy;
static ENEMY m_Boss;
static M_SPAWN_CALL m_Spawns[FAKE_MAX_CALLS];
static int32_t m_SpawnCount;
static ANM_SPRITE m_Sprite64;
// The slot that the next pattern fires into.
static int32_t m_NextFired;

static ECL_RUN M_RunEnemy(ENEMY *const enemy)
{
    if (m_SpawnCount < FAKE_MAX_CALLS) {
        const int32_t start = MIN(fake_Ecl.start_count, FAKE_MAX_CALLS) - 1;
        m_Spawns[m_SpawnCount] = (M_SPAWN_CALL) {
            fake_Ecl.starts[start],
            enemy->script.state.vars,
            enemy->move.pos,
        };
    }
    m_SpawnCount++;
    return ECL_RUN_CONTINUE;
}

static void M_SetUp(const char *const case_name)
{
    PlaySetup_SetUp(case_name, M_SEED);
    // Stands in for the sprite that the slow down picks, which lies past
    // the test sprites.
    Anm_SetSpriteEntry(M_SLOW_SPRITE, Anm_GetSpriteEntry(PLAY_SETUP_SPRITE_16));
    // Makes the bullets of the tall type a little shorter than 64.
    m_Sprite64 = *Anm_GetSpriteEntry(PLAY_SETUP_SPRITE_64);
    ANM_SPRITE tall = m_Sprite64;
    tall.height = M_TALL_HEIGHT;
    for (int32_t i = 0; i < 16; i++) {
        Anm_SetSpriteEntry(PLAY_SETUP_SPRITE_64 + i, &tall);
    }
    memset(&m_Enemy, 0, sizeof(m_Enemy));
    memset(&m_Boss, 0, sizeof(m_Boss));
    m_Enemy.script.state.sub = 5;
    m_NextFired = M_FIRED;
    memset(&fake_EclFile, 0, sizeof(fake_EclFile));
    memset(&fake_Ecl, 0, sizeof(fake_Ecl));
    fake_Ecl.on_run = M_RunEnemy;
    m_SpawnCount = 0;
}

static void M_TearDown(void)
{
    PlaySetup_TearDown();
}

// Returns the first free slot from next_bullet on, which the next bullet
// takes.
static int32_t M_NextSlot(void)
{
    int32_t slot = g_BulletPool->next_bullet;
    while (g_BulletPool->bullets[slot].state != BULLET_FREE) {
        slot = (slot + 1) % BULLET_COUNT;
    }
    return slot;
}

// Makes the free slot the next bullet's by firing bullets into the free
// slots before it, then freeing them again.
static void M_SkipTo(const int32_t slot)
{
    ASSERT(g_BulletPool->bullets[slot].state == BULLET_FREE);
    BULLET_SHOOTER shooter;
    BulletPool_ResetShooter(&shooter);
    shooter.columns = 1;
    shooter.rows = 1;
    shooter.aim = BULLET_AIM_FAN;
    const BULLET *filled[BULLET_COUNT];
    int32_t count = 0;
    while (M_NextSlot() != slot) {
        filled[count++] = &g_BulletPool->bullets[M_NextSlot()];
        BulletPool_FirePattern(&shooter);
    }
    for (int32_t i = 0; i < count; i++) {
        Bullet_Free(filled[i]);
    }
}

static void M_Run(const ECL_FUNC func, const int32_t arg)
{
    M_SkipTo(m_NextFired);
    g_EnemyEclPatterns[func].run(&m_Enemy, arg);
    m_NextFired = M_NextSlot();
}

// Frees every bullet; the patterns fire from M_FIRED on again.
static void M_FreeBullets(void)
{
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        if (g_BulletPool->bullets[i].state != BULLET_FREE) {
            Bullet_Free(&g_BulletPool->bullets[i]);
        }
    }
    m_NextFired = M_FIRED;
}

static BULLET_SHOOTER M_Shooter(
    const int16_t type, const int16_t color, const VEC3 pos, const float speed,
    const float angle)
{
    BULLET_SHOOTER shooter;
    BulletPool_ResetShooter(&shooter);
    shooter.type = type;
    shooter.color = color;
    shooter.pos = pos;
    shooter.angle1 = angle;
    shooter.speed1 = speed;
    shooter.columns = 1;
    shooter.rows = 1;
    shooter.aim = BULLET_AIM_FAN;
    return shooter;
}

static const BULLET *M_FireAt(
    const int32_t slot, const BULLET_SHOOTER *const shooter)
{
    M_SkipTo(slot);
    BulletPool_FirePattern(shooter);
    return &g_BulletPool->bullets[slot];
}

// Puts a 16 high bullet in slot, flying from pos at speed and angle 0.
static const BULLET *M_AddBullet(
    const int32_t slot, const int16_t color, const VEC3 pos, const float speed)
{
    const BULLET_SHOOTER shooter =
        M_Shooter(M_SMALL_TYPE, color, pos, speed, 0.0f);
    return M_FireAt(slot, &shooter);
}

static const BULLET *M_AddAngled(
    const int32_t slot, const int16_t color, const VEC3 pos, const float speed,
    const float angle)
{
    const BULLET_SHOOTER shooter =
        M_Shooter(M_SMALL_TYPE, color, pos, speed, angle);
    return M_FireAt(slot, &shooter);
}

// Puts a still bullet M_TALL_HEIGHT high in slot.
static const BULLET *M_AddTall(
    const int32_t slot, const int16_t color, const VEC3 pos)
{
    const BULLET_SHOOTER shooter =
        M_Shooter(M_TALL_TYPE, color, pos, 0.0f, 0.0f);
    return M_FireAt(slot, &shooter);
}

// Puts a still bullet height high in slot, which changes the sprite of its
// color in the high type.
static const BULLET *M_AddHigh(
    const int32_t slot, const int16_t color, const VEC3 pos, const float height)
{
    ANM_SPRITE sprite = m_Sprite64;
    sprite.height = height;
    Anm_SetSpriteEntry(PLAY_SETUP_SPRITE_32 + color, &sprite);
    const BULLET_SHOOTER shooter =
        M_Shooter(M_HIGH_TYPE, color, pos, 0.0f, 0.0f);
    return M_FireAt(slot, &shooter);
}

// Puts a bullet showing sprite in slot, a color of the tall type past the
// test sprites, which stands in for the sprites the patterns look for.
static const BULLET *M_AddShowing(
    const int32_t slot, const int32_t sprite, const VEC3 pos, const float speed,
    const float angle)
{
    Anm_SetSpriteEntry(sprite, &m_Sprite64);
    const BULLET_SHOOTER shooter = M_Shooter(
        M_TALL_TYPE, (int16_t)(sprite - PLAY_SETUP_SPRITE_64), pos, speed,
        angle);
    return M_FireAt(slot, &shooter);
}

// Fades every live bullet through a frame in which each hits the player.
// Runs before the bullets that should not fade are added.
static void M_FadeBullets(void)
{
    fake_Player.hit = PLAYER_CONTACT_BOX;
    Chain_RunCalc();
    fake_Player.hit = PLAYER_CONTACT_NONE;
    fake_Player.hit_count = 0;
}

// Gives bullet pattern state 1 and a curve, as turning the bullets below
// a point does to every unturned bullet in its column. Runs before the
// bullets in that column that should stay unturned are added.
static void M_MarkTurned(const BULLET *const bullet)
{
    BulletPool_TurnBelow((VEC3) { bullet->pos.x, bullet->pos.y - 1.0f, 0.0f });
    CHECK_EQ_INT(bullet->pattern_state, 1);
}

// Gives bullet pattern state 2, as aiming the turned bullets does.
static void M_MarkAimed(const BULLET *const bullet)
{
    M_MarkTurned(bullet);
    BulletPool_AimTurned();
    CHECK_EQ_INT(bullet->pattern_state, 2);
}

static const BULLET *M_Fired(const int32_t n)
{
    return &g_BulletPool->bullets[M_FIRED + n];
}

static int32_t M_FiredCount(void)
{
    int32_t count = 0;
    for (int32_t i = M_FIRED; i < BULLET_COUNT; i++) {
        if (g_BulletPool->bullets[i].state != BULLET_FREE) {
            count++;
        }
    }
    return count;
}

static bool M_CommandIs(
    const BULLET_COMMAND *const command, const uint32_t flag,
    const int32_t frames, const float arg0, const float arg1)
{
    return command->flag == flag && command->frames == frames
        && command->args[0] == arg0 && command->args[1] == arg1
        && !command->concurrent;
}

static bool M_SameCommand(const BULLET_COMMAND *const a, const BULLET_COMMAND b)
{
    return memcmp(a, &b, sizeof(b)) == 0;
}

// Checks screen effect call index: a shake from a to b, or a flash of a
// times in color b.
static bool M_ScreenIs(
    const int32_t index, const FAKE_SCREEN_KIND kind, const int32_t duration,
    const int32_t a, const uint32_t b)
{
    const FAKE_SCREEN_CALL *const call = &fake_ScreenEffect.calls[index];
    if (call->kind != kind || call->duration != duration) {
        return false;
    }
    return kind == FAKE_SHAKE //
        ? call->from == a && call->to == (int32_t)b
        : call->count == a && call->color == b;
}

static VEC3 M_Polar(const float angle, const float speed)
{
    VEC3 v = {};
    X87_SinCosScale(angle, speed, &v.x, &v.y);
    return v;
}

// Spawns a firing laser in the first free laser slot.
static LASER *M_AddLaser(const VEC3 pos, const float angle, const float width)
{
    BULLET_SHOOTER shooter;
    BulletPool_ResetShooter(&shooter);
    shooter.pos = pos;
    shooter.angle1 = angle;
    shooter.aim = BULLET_AIM_FAN;
    shooter.laser.start_offset = 10.0f;
    shooter.laser.end_offset = 110.0f;
    shooter.laser.width = width;
    LASER *const laser = BulletPool_SpawnLaser(&shooter);
    CHECK_EQ_INT(laser->state, LASER_FIRING);
    return laser;
}

TEST(warp_to_boss_takes_its_position_velocity_and_angle)
{
    M_SetUp("warp");
    m_Boss.move.pos = (VEC3) { 1.0f, 2.0f, 3.0f };
    m_Boss.move.velocity = (VEC3) { 4.0f, 5.0f, 6.0f };
    m_Boss.move.angle = 0.5f;
    EnemyPool_AssignBoss(2, &m_Boss);
    M_Run(ECL_FUNC_WARP_TO_BOSS, 2);
    CHECK(m_Enemy.move.pos.x == 1.0f && m_Enemy.move.pos.z == 3.0f);
    CHECK(m_Enemy.move.velocity.y == 5.0f);
    CHECK(m_Enemy.move.angle == 0.5f);
    CHECK(m_Enemy.flags.warping_to_boss);
    M_TearDown();
}

static float M_SpinAngle(RANDOM_STATE *const rng, const float sign)
{
    return sign * MATH_PI / (RandomReference_F32(rng) * 60.0f + 180.0f);
}

TEST(spin_bullets_curves_each_unturned_bullet_by_its_color)
{
    M_SetUp("spin");
    const VEC3 pos = { 100.0f, 100.0f, 0.0f };
    const BULLET *const fading =
        M_AddBullet(4, 8, (VEC3) { 300.0f, 100.0f, 0.0f }, 2.0f);
    M_FadeBullets();
    const BULLET *const turned = M_AddBullet(3, 4, pos, 2.0f);
    M_MarkTurned(turned);
    const BULLET_COMMAND turn = turned->commands[0];
    // Runs the start fast command, which leaves command 1 next.
    BULLET_SHOOTER shooter = M_Shooter(M_SMALL_TYPE, 2, pos, 2.0f, 0.0f);
    BulletPool_SetShooterCommand(
        &shooter, 0, (BULLET_COMMAND) { .flag = BULLET_FLAG_START_FAST });
    BulletPool_SetShooterCommand(
        &shooter, 1, (BULLET_COMMAND) { .flag = BULLET_FLAG_TURN });
    const BULLET *const red = M_FireAt(0, &shooter);
    CHECK_EQ_INT(red->next_command, 1);
    const BULLET *const blue = M_AddBullet(1, 6, pos, 2.0f);
    // Keeps the angle of the bullet before it.
    const BULLET *const other = M_AddBullet(2, 3, pos, 2.0f);
    RANDOM_STATE expected = *g_Random;
    M_Run(ECL_FUNC_SPIN_BULLETS, 0);
    CHECK_EQ_INT(fake_ScreenEffect.call_count, 2);
    CHECK(M_ScreenIs(0, FAKE_SHAKE, 30, 12, 0));
    CHECK(M_ScreenIs(1, FAKE_FLASH, 4, 3, COLOR_ARGB(0x80, 0xff, 0xcf, 0xcf)));
    const float red_angle = M_SpinAngle(&expected, -1.0f);
    const float blue_angle = M_SpinAngle(&expected, 1.0f);
    CHECK(M_CommandIs(
        &red->commands[0], BULLET_FLAG_CURVE, 60, 1.0f / 60.0f, red_angle));
    CHECK_EQ_INT(red->commands[1].flag, 0);
    CHECK_EQ_INT(red->next_command, 0);
    CHECK(red->speed == 0.3f);
    CHECK_EQ_INT(red->pattern_state, 1);
    CHECK(M_CommandIs(
        &blue->commands[0], BULLET_FLAG_CURVE, 60, 1.0f / 60.0f, blue_angle));
    CHECK(other->commands[0].args[1] == blue_angle);
    CHECK(M_SameCommand(&turned->commands[0], turn));
    CHECK_EQ_INT(fading->state, BULLET_FADING);
    CHECK_EQ_INT(fading->pattern_state, 0);
    CHECK_EQ_INT(g_Random->seed, expected.seed);
    M_TearDown();
}

TEST(spin_bullets_on_lunatic_curves_longer)
{
    M_SetUp("spin_lunatic");
    Session_SetDifficulty(3);
    const BULLET *const bullet = M_AddBullet(0, 8, (VEC3) {}, 2.0f);
    RANDOM_STATE expected = *g_Random;
    M_Run(ECL_FUNC_SPIN_BULLETS, 0);
    CHECK(M_CommandIs(
        &bullet->commands[0], BULLET_FLAG_CURVE, 240, 1.0f / 190.0f,
        M_SpinAngle(&expected, 1.0f)));
    M_TearDown();
}

TEST(spin_bullets_variants_pick_one_color)
{
    M_SetUp("spin_variants");
    const BULLET *const red = M_AddBullet(0, 4, (VEC3) {}, 2.0f);
    const BULLET *const green = M_AddBullet(1, 8, (VEC3) {}, 2.0f);
    M_Run(ECL_FUNC_SPIN_BULLETS, 1);
    CHECK_EQ_INT(red->pattern_state, 0);
    CHECK_EQ_INT(green->pattern_state, 1);
    M_Run(ECL_FUNC_SPIN_BULLETS, 2);
    CHECK_EQ_INT(red->pattern_state, 1);
    M_TearDown();
}

TEST(fans_from_near_bullets_replace_the_near_red_bullets)
{
    M_SetUp("fans_near");
    m_Enemy.move.pos = (VEC3) { 100.0f, 100.0f, 0.0f };
    const BULLET *const near =
        M_AddBullet(0, 2, (VEC3) { 160.0f, 180.0f, 0.0f }, 1.0f);
    const BULLET *const far =
        M_AddBullet(1, 2, (VEC3) { 200.0f, 180.0f, 0.0f }, 1.0f);
    const BULLET *const blue =
        M_AddBullet(2, 6, (VEC3) { 100.0f, 110.0f, 0.0f }, 1.0f);
    RANDOM_STATE expected = *g_Random;
    M_Run(ECL_FUNC_FANS_FROM_NEAR_BULLETS, 0);
    CHECK(M_ScreenIs(0, FAKE_SHAKE, 32, 12, 0));
    CHECK(M_ScreenIs(1, FAKE_FLASH, 4, 1, COLOR_ARGB(0x80, 0xcf, 0xcf, 0xff)));
    CHECK_EQ_INT(near->state, BULLET_FREE);
    CHECK_EQ_INT(far->state, BULLET_FLYING);
    CHECK_EQ_INT(blue->state, BULLET_FLYING);
    CHECK_EQ_INT(M_FiredCount(), 2);
    const float accel = RandomReference_F32InRange(&expected, 0.005f) + 0.013f;
    for (int32_t i = 0; i < 2; i++) {
        const BULLET *const fired = M_Fired(i);
        CHECK_EQ_INT(fired->color, 6);
        CHECK_EQ_INT(fired->state, BULLET_SPAWNING_1);
        CHECK(M_CommandIs(
            &fired->commands[0], BULLET_FLAG_ACCELERATE, 180, accel,
            MATH_HALF_PI));
        CHECK_EQ_INT(
            fired->flags, BULLET_FLAG_SPAWN_1 | BULLET_FLAG_ACCELERATE);
        CHECK(fired->speed == 0.7f);
    }
    M_TearDown();
}

TEST(fans_from_near_bullets_variants_reach_further)
{
    M_SetUp("fans_range");
    m_Enemy.move.pos = (VEC3) { 0.0f, 0.0f, 0.0f };
    const BULLET *const bullet =
        M_AddBullet(0, 2, (VEC3) { 0.0f, 192.0f, 0.0f }, 1.0f);
    M_Run(ECL_FUNC_FANS_FROM_NEAR_BULLETS, 1);
    CHECK_EQ_INT(fake_ScreenEffect.call_count, 0);
    CHECK_EQ_INT(bullet->state, BULLET_FLYING);
    M_Run(ECL_FUNC_FANS_FROM_NEAR_BULLETS, 2);
    CHECK_EQ_INT(bullet->state, BULLET_FREE);
    const BULLET *const far =
        M_AddBullet(0, 2, (VEC3) { 0.0f, 998.0f, 0.0f }, 1.0f);
    M_Run(ECL_FUNC_FANS_FROM_NEAR_BULLETS, 3);
    CHECK_EQ_INT(far->state, BULLET_FREE);
    M_TearDown();
}

TEST(nop_does_nothing)
{
    M_SetUp("nop");
    const BULLET *const bullet = M_AddBullet(0, 2, (VEC3) {}, 1.0f);
    const RANDOM_STATE expected = *g_Random;
    M_Run(ECL_FUNC_NOP, 0);
    CHECK_EQ_INT(bullet->state, BULLET_FLYING);
    CHECK_EQ_INT(fake_ScreenEffect.call_count, 0);
    CHECK_EQ_INT(g_Random->seed, expected.seed);
    M_TearDown();
}

TEST(tall_bullet_to_effect_replaces_the_first_tall_bullet)
{
    M_SetUp("tall_effect");
    m_Enemy.script.state.vars.floats[1] = 7.0f;
    const BULLET *const edge =
        M_AddHigh(0, 0, (VEC3) { 1.0f, 2.0f, 0.0f }, M_TALL_HEIGHT - 1.0f);
    M_FadeBullets();
    const BULLET *const short_one =
        M_AddBullet(1, 0, (VEC3) { 3.0f, 4.0f, 0.0f }, 1.0f);
    const BULLET *const first = M_AddTall(2, 0, (VEC3) { 50.0f, 60.0f, 0.0f });
    const BULLET *const second = M_AddTall(3, 0, (VEC3) { 70.0f, 80.0f, 0.0f });
    // The effect goes into the slot after this one.
    EFFECT *const before =
        EffectPool_Spawn(EFFECT_EXPLOSION, (VEC3) {}, 1, COLOR_WHITE);
    M_Run(ECL_FUNC_TALL_BULLET_TO_EFFECT, 0);
    CHECK(m_Enemy.script.state.vars.floats[0] == 50.0f);
    CHECK(m_Enemy.script.state.vars.floats[1] == 60.0f);
    CHECK_EQ_INT(first->state, BULLET_FREE);
    CHECK_EQ_INT(second->state, BULLET_FLYING);
    CHECK_EQ_INT(short_one->state, BULLET_FLYING);
    CHECK_EQ_INT(edge->state, BULLET_FADING);
    const EFFECT *const effect = before + 1;
    CHECK(effect->active);
    CHECK_EQ_INT(effect->type, EFFECT_EXPLOSION_LARGE);
    CHECK(effect->pos.x == 50.0f && effect->pos.y == 60.0f);
    M_Run(ECL_FUNC_TALL_BULLET_TO_EFFECT, 0);
    CHECK(m_Enemy.script.state.vars.floats[0] == 70.0f);
    Bullet_Free(second);
    M_Run(ECL_FUNC_TALL_BULLET_TO_EFFECT, 0);
    CHECK(m_Enemy.script.state.vars.floats[0] == -999.0f);
    CHECK(m_Enemy.script.state.vars.floats[1] == 80.0f);
    // A flying bullet of the fading one's height in its slot counts.
    Bullet_Free(edge);
    M_AddHigh(0, 0, (VEC3) { 1.0f, 2.0f, 0.0f }, M_TALL_HEIGHT - 1.0f);
    M_Run(ECL_FUNC_TALL_BULLET_TO_EFFECT, 0);
    CHECK(m_Enemy.script.state.vars.floats[0] == 1.0f);
    M_TearDown();
}

TEST(copy_boss_circle_takes_the_circle_of_boss_0)
{
    M_SetUp("boss_circle");
    m_Boss.move.pos = (VEC3) { 10.0f, 20.0f, 30.0f };
    m_Boss.move.circle.radius = 40.0f;
    m_Boss.move.circle.angular_velocity = 0.25f;
    m_Boss.move.circle.angle = 1.0f;
    EnemyPool_AssignBoss(0, &m_Boss);
    M_Run(ECL_FUNC_COPY_BOSS_CIRCLE, 0);
    CHECK(m_Enemy.move.start.x == 10.0f && m_Enemy.move.start.z == 30.0f);
    CHECK(m_Enemy.move.circle.radius == 40.0f);
    CHECK(m_Enemy.move.circle.angular_velocity == 0.25f);
    CHECK(m_Enemy.move.circle.angle == 0.0f);
    M_TearDown();
}

// Checks the three fans that fans back from bullets fires: 4 columns (or
// 2 on Lunatic), 2 and 1, with the flags of each.
static void M_CheckFansBack(
    const int16_t color, const uint16_t first_flags, const uint16_t flags)
{
    const int32_t first = g_Session->run.difficulty < 3 ? 4 : 2;
    CHECK_EQ_INT(M_FiredCount(), first + 3);
    for (int32_t i = 0; i < first + 3; i++) {
        const BULLET *const fired = M_Fired(i);
        CHECK_EQ_INT(fired->color, color);
        CHECK_EQ_INT(fired->flags, i < first ? first_flags : flags);
        CHECK(M_CommandIs(
            &fired->commands[0], BULLET_FLAG_STAY_OUTSIDE, 130, 0.0f, 0.0f));
    }
    CHECK(M_Fired(0)->speed == 2.0f * 1.1f);
    CHECK(M_Fired(first)->speed == 2.0f * 0.7f);
    CHECK(M_Fired(first + 2)->speed == 2.0f * 0.85f);
}

TEST(fans_back_from_bullets_fire_three_fans_back)
{
    M_SetUp("fans_back");
    const BULLET *const source =
        M_AddAngled(0, 6, (VEC3) { 100.0f, 100.0f, 0.0f }, 2.0f, 1.0f);
    const BULLET *const other =
        M_AddBullet(1, 2, (VEC3) { 100.0f, 100.0f, 0.0f }, 2.0f);
    M_Run(ECL_FUNC_FANS_BACK_FROM_BULLETS, 0);
    CHECK_EQ_INT(source->state, BULLET_FREE);
    CHECK_EQ_INT(other->state, BULLET_FLYING);
    M_CheckFansBack(
        15, BULLET_FLAG_STAY_OUTSIDE | BULLET_FLAG_SPAWN_1,
        BULLET_FLAG_STAY_OUTSIDE);
    const float back = Angle_AddNormalize(1.0f, MATH_PI);
    CHECK(M_Fired(6)->angle == Angle_AddNormalize(back, 0.0f));
    M_TearDown();
}

TEST(fans_back_from_bullets_drop_their_command_flag_but_on_lunatic)
{
    M_SetUp("fans_back_flags");
    M_AddBullet(0, 15, (VEC3) { 100.0f, 100.0f, 0.0f }, 2.0f);
    M_Run(ECL_FUNC_FANS_BACK_FROM_BULLETS, 1);
    M_CheckFansBack(2, BULLET_FLAG_SPAWN_1, 0);
    M_FreeBullets();
    Session_SetDifficulty(3);
    M_AddBullet(0, 15, (VEC3) { 100.0f, 100.0f, 0.0f }, 2.0f);
    M_Run(ECL_FUNC_FANS_BACK_FROM_BULLETS, 1);
    M_CheckFansBack(
        2, BULLET_FLAG_STAY_OUTSIDE | BULLET_FLAG_SPAWN_1,
        BULLET_FLAG_STAY_OUTSIDE);
    M_FreeBullets();
    M_AddBullet(0, 2, (VEC3) { 100.0f, 100.0f, 0.0f }, 2.0f);
    M_Run(ECL_FUNC_FANS_BACK_FROM_BULLETS, 2);
    M_CheckFansBack(10, BULLET_FLAG_SPAWN_1, 0);
    M_TearDown();
}

TEST(turn_at_laser_edges_turns_the_bullets_on_a_laser)
{
    M_SetUp("laser_edges");
    // Along x from 110 to 210 at y 100, 20 wide.
    M_AddLaser((VEC3) { 100.0f, 100.0f, 0.0f }, 0.0f, 20.0f);
    const BULLET *const counting =
        M_AddBullet(2, 3, (VEC3) { 120.0f, 95.0f, 0.0f }, 0.4f);
    M_MarkAimed(counting);
    const BULLET *const inside =
        M_AddAngled(0, 3, (VEC3) { 200.0f, 109.0f, 0.0f }, 2.0f, -MATH_HALF_PI);
    const BULLET *const outside =
        M_AddBullet(1, 3, (VEC3) { 200.0f, 111.0f, 0.0f }, 2.0f);
    GameTime_SlowDown(0.5f);
    M_Run(ECL_FUNC_TURN_AT_LASER_EDGES, 0);
    CHECK(inside->speed == 2.0f - 0.1f);
    CHECK(inside->angle == -MATH_HALF_PI);
    const VEC3 v = M_Polar(-MATH_HALF_PI, 0.5f * (2.0f - 0.1f));
    CHECK(inside->velocity.x == v.x && inside->velocity.y == v.y);
    CHECK_EQ_INT(inside->pattern_state, 10);
    CHECK_EQ_INT(
        inside->sprites.flying.sprite,
        g_BulletPool->types[5].flying.sprite + 3);
    CHECK_EQ_INT(outside->pattern_state, 0);
    CHECK_EQ_INT(counting->pattern_state, 1);
    M_Run(ECL_FUNC_TURN_AT_LASER_EDGES, 0);
    CHECK_EQ_INT(inside->pattern_state, 9);
    CHECK_EQ_INT(counting->pattern_state, 10);
    CHECK(counting->speed == 0.4f);
    CHECK(counting->angle == MATH_HALF_PI);
    M_TearDown();
}

TEST(turn_at_laser_edges_only_ever_matches_lasers_0_and_1)
{
    M_SetUp("laser_edges_index");
    // Laser 0 lies far from every bullet.
    M_AddLaser((VEC3) { 1000.0f, 1000.0f, 0.0f }, 0.0f, 20.0f);
    // A laser turned to point down: along y from 110 to 210 at x 100.
    LASER *const down =
        M_AddLaser((VEC3) { 100.0f, 100.0f, 0.0f }, MATH_HALF_PI, 20.0f);
    CHECK(down == &g_BulletPool->lasers[1]);
    M_AddLaser((VEC3) { 100.0f, 100.0f, 0.0f }, 0.0f, 20.0f);
    const BULLET *const on_two =
        M_AddBullet(0, 3, (VEC3) { 200.0f, 100.0f, 0.0f }, 2.0f);
    const BULLET *const on_one =
        M_AddBullet(1, 3, (VEC3) { 105.0f, 200.0f, 0.0f }, 2.0f);
    for (int32_t frame = 0; frame < 4; frame++) {
        m_Enemy.callbacks.timer.current = frame;
        M_Run(ECL_FUNC_TURN_AT_LASER_EDGES, 0);
    }
    CHECK_EQ_INT(on_two->pattern_state, 0);
    CHECK_EQ_INT(on_one->pattern_state, 9);
    down->state = LASER_ENDING;
    const BULLET *const fresh =
        M_AddBullet(2, 3, (VEC3) { 105.0f, 200.0f, 0.0f }, 2.0f);
    m_Enemy.callbacks.timer.current = 1;
    M_Run(ECL_FUNC_TURN_AT_LASER_EDGES, 0);
    CHECK_EQ_INT(fresh->pattern_state, 0);
    M_TearDown();
}

TEST(deflect_off_lasers_sends_bullets_along_its_normal)
{
    M_SetUp("deflect");
    GameTime_SlowDown(0.5f);
    M_AddLaser((VEC3) { 100.0f, 100.0f, 0.0f }, 0.0f, 20.0f);
    // Inside 1.5 times the width only.
    const BULLET *const bullet = M_AddAngled(
        0, 3, (VEC3) { 200.0f, 114.0f, 0.0f }, 2.0f, MATH_QUARTER_PI);
    const BULLET *const up = M_AddAngled(
        1, 3, (VEC3) { 200.0f, 90.0f, 0.0f }, 2.0f, -MATH_QUARTER_PI);
    const BULLET *const outside =
        M_AddBullet(2, 3, (VEC3) { 200.0f, 116.0f, 0.0f }, 2.0f);
    RANDOM_STATE expected = *g_Random;
    M_Run(ECL_FUNC_DEFLECT_OFF_LASERS, 0);
    const float speed = 2.0f * (RandomReference_F32(&expected) * 0.3f + 0.7f);
    CHECK(bullet->speed == speed);
    const float angle = X87_Atan2(1.0f, -0.0f);
    CHECK(bullet->angle == angle);
    const VEC3 v = M_Polar(angle, speed);
    CHECK(bullet->velocity.x == v.x && bullet->velocity.y == v.y);
    CHECK_EQ_INT(bullet->pattern_state, -1);
    CHECK_EQ_INT(
        bullet->sprites.flying.sprite,
        g_BulletPool->types[5].flying.sprite + 3);
    RandomReference_F32(&expected);
    CHECK(up->angle == X87_Atan2(-1.0f, 0.0f));
    CHECK_EQ_INT(outside->pattern_state, 0);
    CHECK_EQ_INT(g_Random->seed, expected.seed);
    M_Run(ECL_FUNC_DEFLECT_OFF_LASERS, 0);
    CHECK(bullet->speed == speed);
    M_TearDown();
}

TEST(deflect_off_lasers_on_hard_marks_the_laser)
{
    M_SetUp("deflect_hard");
    Session_SetDifficulty(2);
    for (int32_t i = 0; i < 4; i++) {
        M_AddLaser((VEC3) { 100.0f, 100.0f, 0.0f }, 0.0f, 20.0f);
    }
    const BULLET *const bullet =
        M_AddAngled(0, 3, (VEC3) { 200.0f, 100.0f, 0.0f }, 2.0f, MATH_HALF_PI);
    RANDOM_STATE expected = *g_Random;
    m_Enemy.callbacks.timer.current = 4;
    M_Run(ECL_FUNC_DEFLECT_OFF_LASERS, 0);
    // Of lasers 0 to 3, only laser 1 matches frame 4.
    CHECK_EQ_INT(bullet->pattern_state, 2);
    CHECK(
        bullet->speed == 2.0f * (RandomReference_F32(&expected) * 0.4f + 0.8f));
    CHECK_EQ_INT(g_Random->seed, expected.seed);
    m_Enemy.callbacks.timer.current = 0;
    M_Run(ECL_FUNC_DEFLECT_OFF_LASERS, 0);
    CHECK_EQ_INT(bullet->pattern_state, 4);
    M_TearDown();
}

TEST(start_petals_falling_shakes_and_drops_the_petals)
{
    M_SetUp("petals");
    EFFECT *const petal =
        EffectPool_Spawn(EFFECT_PETAL_DRIFT, (VEC3) {}, 1, COLOR_WHITE);
    petal->acceleration.z = 0.0f;
    M_Run(ECL_FUNC_START_PETALS_FALLING, 0);
    CHECK(M_ScreenIs(0, FAKE_SHAKE, 80, 8, 0));
    CHECK(petal->acceleration.z == -0.01f);
    M_TearDown();
}

TEST(slow_down_and_end_slow_down_scale_the_bullets)
{
    M_SetUp("slow");
    const BULLET *const fading = M_AddBullet(1, 0, (VEC3) {}, 1.0f);
    M_FadeBullets();
    const BULLET *const slow =
        M_AddShowing(0, M_SLOW_SPRITE - 4, (VEC3) {}, 3.0f, 0.0f);
    const BULLET *const freed = M_AddBullet(2, 0, (VEC3) {}, 1.0f);
    Bullet_Free(freed);
    const int16_t sprite = fading->sprites.flying.sprite;
    M_Run(ECL_FUNC_SLOW_DOWN, 3);
    const float speed = 1.0f / 3.0f;
    CHECK(GameTime_GetSpeed() == speed);
    CHECK_EQ_INT(g_Stage->spell_background.sprites[0].pending_interrupt, 2);
    CHECK_EQ_INT(g_Stage->spell_background.sprites[1].pending_interrupt, 2);
    CHECK(slow->velocity.x == 3.0f * speed);
    CHECK_EQ_INT(slow->sprites.flying.sprite, M_SLOW_SPRITE);
    CHECK_EQ_INT(slow->sprites.flying.base_sprite, M_SLOW_SPRITE - 4);
    CHECK(fading->velocity.x == speed);
    CHECK_EQ_INT(fading->sprites.flying.sprite, sprite);
    CHECK(freed->velocity.x == 1.0f);
    M_Run(ECL_FUNC_END_SLOW_DOWN, 1);
    CHECK(GameTime_GetSpeed() == 1.0f);
    CHECK_EQ_INT(g_Stage->spell_background.sprites[0].pending_interrupt, 1);
    CHECK_EQ_INT(g_Stage->spell_background.sprites[1].pending_interrupt, 1);
    const float back = 1.0f / speed;
    CHECK(slow->velocity.x == 3.0f * speed * back);
    CHECK_EQ_INT(slow->sprites.flying.sprite, M_SLOW_SPRITE - 4);
    CHECK(fading->velocity.x == speed * back);
    M_TearDown();
}

// Checks that bursts fired count bullets from source in RNG order, each
// with the colors of the three small types and the turn, as pattern
// functions 12 and 21 do.
static void M_CheckBurst(
    RANDOM_STATE *const expected, const int32_t first, const VEC3 source,
    const int32_t count, const int16_t colors[3], const bool alternate,
    const int32_t arg)
{
    static const int16_t types[3] = { 0, 3, 7 };
    for (int32_t j = 0; j < count; j++) {
        const BULLET *const fired = M_Fired(first + j);
        const float x =
            source.x + (RandomReference_F32(expected) * 32.0f - 16.0f);
        const float y =
            source.y + (RandomReference_F32(expected) * 32.0f - 16.0f);
        const uint16_t pick = RandomReference_U16InRange(expected, 3);
        const float angle = arg == 0
            ? RandomReference_F32(expected) * MATH_PI_RATIO(3, 2) - MATH_HALF_PI
            : Angle_AddNormalize(
                  RandomReference_F32(expected) * MATH_PI_RATIO(3, 2),
                  MATH_QUARTER_PI);
        const float turn = RandomReference_F32(expected) * 0.008f + 0.01f;
        const bool spawn = alternate && (j & 1) != 0;
        CHECK_EQ_INT(fired->color, colors[pick]);
        CHECK_EQ_INT(
            fired->sprites.flying.base_sprite,
            g_BulletPool->types[types[pick]].flying.base_sprite);
        CHECK(fired->angle == Angle_AddNormalize(angle, 0.0f));
        CHECK(fired->speed == 0.1f);
        CHECK(M_CommandIs(
            &fired->commands[0], BULLET_FLAG_CURVE, 100, turn, 0.0f));
        CHECK_EQ_INT(
            fired->flags,
            BULLET_FLAG_CURVE | (spawn ? BULLET_FLAG_SPAWN_1 : 0));
        if (!spawn) {
            CHECK(fired->pos.x == x && fired->pos.y == y);
        }
    }
}

TEST(burst_tall_bullets_bursts_those_near_the_enemy)
{
    static const int16_t colors[3] = { 2, 2, 1 };
    M_SetUp("burst");
    Session_SetDifficulty(0);
    m_Enemy.move.pos = (VEC3) { 0.0f, 100.0f, 0.0f };
    const VEC3 pos = { 50.0f, 163.0f, 0.0f };
    const BULLET *const near = M_AddTall(0, 0, pos);
    M_FadeBullets();
    const BULLET *const far = M_AddTall(1, 0, (VEC3) { 0.0f, 165.0f, 0.0f });
    const BULLET *const edge =
        M_AddHigh(2, 0, (VEC3) { 0.0f, 100.0f, 0.0f }, 48.0f);
    RANDOM_STATE expected = *g_Random;
    M_Run(ECL_FUNC_BURST_TALL_BULLETS, 0);
    CHECK(M_ScreenIs(0, FAKE_FLASH, 8, 1, COLOR_ARGB(0x50, 0xcf, 0xcf, 0xff)));
    CHECK_EQ_INT(near->state, BULLET_FREE);
    CHECK_EQ_INT(far->state, BULLET_FLYING);
    CHECK_EQ_INT(edge->state, BULLET_FLYING);
    CHECK_EQ_INT(M_FiredCount(), 10);
    M_CheckBurst(&expected, 0, pos, 10, colors, true, 0);
    CHECK_EQ_INT(g_Random->seed, expected.seed);
    M_TearDown();
}

TEST(burst_tall_bullets_counts_and_reach_by_difficulty)
{
    static const int16_t colors[3] = { 2, 2, 1 };
    static const int32_t counts[4] = { 10, 18, 22, 25 };
    M_SetUp("burst_difficulty");
    m_Enemy.move.pos = (VEC3) { 0.0f, 100.0f, 0.0f };
    for (int32_t difficulty = 0; difficulty < 4; difficulty++) {
        M_FreeBullets();
        Session_SetDifficulty(difficulty);
        const VEC3 pos = { 0.0f, 147.0f, 0.0f };
        M_AddTall(0, 0, pos);
        const BULLET *const far =
            M_AddTall(1, 0, (VEC3) { 0.0f, 150.0f, 0.0f });
        RANDOM_STATE expected = *g_Random;
        M_Run(ECL_FUNC_BURST_TALL_BULLETS, 1);
        CHECK_EQ_INT(
            M_FiredCount(), counts[difficulty] * (difficulty < 2 ? 2 : 1));
        CHECK_EQ_INT(far->state, difficulty < 2 ? BULLET_FREE : BULLET_FLYING);
        M_CheckBurst(&expected, 0, pos, counts[difficulty], colors, true, 1);
    }
    M_TearDown();
}

TEST(turn_bullets_below_curves_the_bullets_in_a_column)
{
    M_SetUp("turn_below");
    m_Enemy.move.pos = (VEC3) { 100.0f, 100.0f, 0.0f };
    const BULLET *const turned =
        M_AddBullet(5, 0, (VEC3) { 100.0f, 200.0f, 0.0f }, 2.0f);
    M_MarkAimed(turned);
    const BULLET_COMMAND aim = turned->commands[0];
    const BULLET *const even =
        M_AddBullet(0, 0, (VEC3) { 85.0f, 351.0f, 0.0f }, 2.0f);
    const BULLET *const odd =
        M_AddBullet(1, 0, (VEC3) { 115.0f, 101.0f, 0.0f }, 2.0f);
    const BULLET *const above =
        M_AddBullet(2, 0, (VEC3) { 100.0f, 100.0f, 0.0f }, 2.0f);
    const BULLET *const low =
        M_AddBullet(3, 0, (VEC3) { 100.0f, 352.0f, 0.0f }, 2.0f);
    const BULLET *const side =
        M_AddBullet(4, 0, (VEC3) { 116.0f, 200.0f, 0.0f }, 2.0f);
    M_Run(ECL_FUNC_TURN_BULLETS_BELOW, 0);
    CHECK(M_CommandIs(
        &even->commands[0], BULLET_FLAG_CURVE, 160, -2.0f / 180.0f,
        -0.05235988f));
    CHECK(M_CommandIs(
        &odd->commands[0], BULLET_FLAG_CURVE, 160, -2.0f / 180.0f,
        0.05235988f));
    CHECK_EQ_INT(even->pattern_state, 1);
    CHECK_EQ_INT(above->pattern_state, 0);
    CHECK_EQ_INT(low->pattern_state, 0);
    CHECK_EQ_INT(side->pattern_state, 0);
    CHECK(M_SameCommand(&turned->commands[0], aim));
    M_TearDown();
}

TEST(aim_turned_bullets_accelerates_them_at_the_player)
{
    M_SetUp("aim_turned");
    fake_Player.angle_from = 0.75f;
    BULLET_SHOOTER shooter =
        M_Shooter(M_SMALL_TYPE, 0, (VEC3) { 10.0f, 20.0f, 0.0f }, 2.0f, 0.0f);
    BulletPool_SetShooterCommand(
        &shooter, 1, (BULLET_COMMAND) { .flag = BULLET_FLAG_TURN });
    const BULLET *const bullet = M_FireAt(0, &shooter);
    M_MarkTurned(bullet);
    const BULLET *const other =
        M_AddBullet(1, 0, (VEC3) { 10.0f, 20.0f, 0.0f }, 2.0f);
    M_Run(ECL_FUNC_AIM_TURNED_BULLETS, 0);
    CHECK(M_ScreenIs(0, FAKE_FLASH, 16, 1, COLOR_ARGB(0x50, 0xcf, 0xcf, 0xff)));
    CHECK(M_CommandIs(
        &bullet->commands[0], BULLET_FLAG_ACCELERATE, 90, 0.026666667f, 0.75f));
    CHECK(
        fake_Player.angle_from_pos.x == 10.0f
        && fake_Player.angle_from_pos.y == 20.0f);
    CHECK_EQ_INT(bullet->commands[1].flag, 0);
    CHECK_EQ_INT(bullet->pattern_state, 2);
    CHECK_EQ_INT(other->commands[0].flag, 0);
    M_TearDown();
}

TEST(flash_flashes_for_arg_frames)
{
    M_SetUp("flash");
    M_Run(ECL_FUNC_FLASH, 33);
    CHECK_EQ_INT(fake_ScreenEffect.call_count, 1);
    CHECK(M_ScreenIs(0, FAKE_FLASH, 33, 1, COLOR_ARGB(0xd0, 0xcf, 0xcf, 0xff)));
    M_TearDown();
}

TEST(fire_back_from_unturned_fires_a_fan_from_each)
{
    M_SetUp("fire_back");
    m_Enemy.script.state.vars.floats[1] = 1.5f;
    const BULLET *const turned = M_AddShowing(1, 0x27f, (VEC3) {}, 2.0f, 0.0f);
    M_MarkTurned(turned);
    const BULLET *const bullet =
        M_AddShowing(0, 0x278, (VEC3) { 10.0f, 20.0f, 0.0f }, 2.0f, 0.5f);
    M_AddShowing(2, 0x280, (VEC3) {}, 2.0f, 0.0f);
    M_Run(ECL_FUNC_FIRE_BACK_FROM_UNTURNED, 0);
    CHECK_EQ_INT(M_FiredCount(), 5);
    CHECK_EQ_INT(bullet->state, BULLET_FLYING);
    CHECK_EQ_INT(M_Fired(0)->color, 6);
    CHECK(M_Fired(0)->speed == 1.5f);
    CHECK_EQ_INT(M_Fired(0)->flags, BULLET_FLAG_SPAWN_1);
    CHECK(
        M_Fired(0)->angle
        == Angle_AddNormalize(Angle_AddNormalize(0.5f, MATH_PI), 0.0f));
    M_TearDown();
}

TEST(bullets_to_enemies_spawns_the_next_subroutine_on_each)
{
    M_SetUp("to_enemies");
    m_Enemy.script.state.vars.ints[3] = 9;
    const BULLET *const turned =
        M_AddShowing(2, M_UNTURNED_SPRITE, (VEC3) {}, 2.0f, 0.0f);
    M_MarkTurned(turned);
    const BULLET *const first = M_AddShowing(
        0, M_UNTURNED_SPRITE, (VEC3) { 10.0f, 20.0f, 0.0f }, 2.0f, 0.5f);
    M_AddShowing(
        1, M_UNTURNED_SPRITE, (VEC3) { 30.0f, 40.0f, 0.0f }, 2.0f, 0.25f);
    const BULLET *const near = M_AddShowing(3, 0x278, (VEC3) {}, 2.0f, 0.0f);
    const BULLET *const other = M_AddShowing(4, 0x277, (VEC3) {}, 2.0f, 0.0f);
    M_Run(ECL_FUNC_BULLETS_TO_ENEMIES, 0);
    CHECK(M_ScreenIs(0, FAKE_FLASH, 12, 1, COLOR_ARGB(0x80, 0xcf, 0xcf, 0xff)));
    CHECK_EQ_INT(m_SpawnCount, 2);
    CHECK_EQ_INT(m_Spawns[0].sub, 6);
    CHECK(m_Spawns[0].vars.floats[0] == 0.5f);
    CHECK(m_Spawns[0].vars.floats[7] == -MATH_PI);
    CHECK_EQ_INT(m_Spawns[0].vars.ints[3], 9);
    CHECK(m_Spawns[0].pos.x == 10.0f && m_Spawns[0].pos.y == 20.0f);
    CHECK(m_Spawns[1].vars.floats[0] == 0.25f);
    CHECK(m_Spawns[1].vars.floats[7] == -MATH_PI + MATH_QUARTER_PI);
    const ENEMY *const spawned = &g_EnemyPool->enemies[0];
    CHECK(spawned->flags.active);
    CHECK_EQ_INT(spawned->life, 1);
    CHECK_EQ_INT(spawned->score, 10);
    CHECK_EQ_INT(spawned->death.item, -2);
    CHECK_EQ_INT(first->state, BULLET_FREE);
    CHECK_EQ_INT(turned->state, BULLET_FREE);
    CHECK_EQ_INT(near->state, BULLET_FREE);
    CHECK_EQ_INT(other->state, BULLET_FLYING);
    M_TearDown();
}

TEST(count_unturned_counts_into_ints_0)
{
    M_SetUp("count");
    m_Enemy.script.state.vars.ints[0] = 50;
    M_MarkTurned(M_AddShowing(
        1, M_UNTURNED_SPRITE, (VEC3) { 50.0f, 0.0f, 0.0f }, 1.0f, 0.0f));
    M_AddShowing(0, M_UNTURNED_SPRITE, (VEC3) {}, 1.0f, 0.0f);
    M_AddShowing(2, M_UNTURNED_SPRITE, (VEC3) {}, 1.0f, 0.0f);
    M_AddShowing(3, 0x27b, (VEC3) {}, 1.0f, 0.0f);
    M_Run(ECL_FUNC_COUNT_UNTURNED, 0);
    CHECK_EQ_INT(m_Enemy.script.state.vars.ints[0], 2);
    M_TearDown();
}

TEST(music_functions_fade_out_and_play_song_2)
{
    M_SetUp("music");
    M_Run(ECL_FUNC_FADE_OUT_MUSIC, 0);
    CHECK(g_SoundEvents->fade_out);
    CHECK_EQ_INT(g_SoundEvents->fade_seconds, 3);
    Sound_Reset();
    char path[] = "bgm/th07_02.mid";
    char stage_path[] = "bgm/th07_01.mid";
    fake_Stage.state.data.song_paths[1] = stage_path;
    fake_Stage.state.data.song_paths[2] = path;
    M_Run(ECL_FUNC_PLAY_BOSS_MUSIC, 0);
    CHECK_EQ_INT(g_SoundEvents->music, SOUND_MUSIC_PLAY);
    CHECK_EQ_STR(g_SoundEvents->music_path, "bgm/th07_02.wav");
    memset(
        fake_Stage.state.data.song_paths, 0,
        sizeof(fake_Stage.state.data.song_paths));
    M_TearDown();
}

TEST(burst_tall_bullets_fixed_fires_15_by_reach)
{
    static const int16_t colors[3] = { 4, 4, 2 };
    M_SetUp("burst_fixed");
    m_Enemy.move.pos = (VEC3) { 0.0f, 100.0f, 0.0f };
    const VEC3 pos = { 0.0f, 279.0f, 0.0f };
    const BULLET *const near = M_AddTall(0, 0, pos);
    RANDOM_STATE expected = *g_Random;
    M_Run(ECL_FUNC_BURST_TALL_BULLETS_FIXED, 0);
    CHECK(M_ScreenIs(0, FAKE_FLASH, 8, 1, COLOR_ARGB(0x50, 0xcf, 0xcf, 0xff)));
    CHECK_EQ_INT(near->state, BULLET_FREE);
    CHECK_EQ_INT(M_FiredCount(), 15);
    M_CheckBurst(&expected, 0, pos, 15, colors, false, 0);
    M_FreeBullets();
    Session_SetDifficulty(2);
    const BULLET *const far = M_AddTall(0, 0, (VEC3) { 0.0f, 228.0f, 0.0f });
    M_Run(ECL_FUNC_BURST_TALL_BULLETS_FIXED, 0);
    CHECK_EQ_INT(far->state, BULLET_FLYING);
    M_TearDown();
}

// Puts the bullets that fire from tall bullets picks from in slots 0 to 4:
// one of color in reach, one that turns, one at y 320, one 60 high and one
// of color 0 in reach.
static void M_AddTallSources(const int16_t color)
{
    M_AddTall(0, color, (VEC3) { 10.0f, 319.0f, 0.0f });
    BULLET_SHOOTER turning =
        M_Shooter(M_TALL_TYPE, color, (VEC3) {}, 0.0f, 0.0f);
    BulletPool_SetShooterCommand(
        &turning, 0, (BULLET_COMMAND) { .flag = BULLET_FLAG_TURN });
    CHECK(M_FireAt(1, &turning)->running == BULLET_FLAG_TURN);
    M_AddTall(2, color, (VEC3) { 0.0f, 320.0f, 0.0f });
    M_AddHigh(3, color, (VEC3) {}, M_TALL_HEIGHT - 1.0f);
    M_AddTall(4, 0, (VEC3) { 20.0f, 0.0f, 0.0f });
}

TEST(fire_from_tall_bullets_skips_every_third_frame)
{
    M_SetUp("fire_tall");
    M_AddTallSources(1);
    m_Enemy.callbacks.timer.current = 3;
    M_Run(ECL_FUNC_FIRE_FROM_TALL_BULLETS, 0);
    CHECK_EQ_INT(M_FiredCount(), 0);
    RANDOM_STATE expected = *g_Random;
    m_Enemy.callbacks.timer.current = 4;
    M_Run(ECL_FUNC_FIRE_FROM_TALL_BULLETS, 0);
    CHECK_EQ_INT(M_FiredCount(), 4);
    const float angle = RandomReference_F32(&expected) * MATH_TWO_PI - MATH_PI;
    CHECK(M_Fired(0)->angle == Angle_AddNormalize(angle, 0.0f));
    CHECK_EQ_INT(M_Fired(0)->color, 6);
    CHECK_EQ_INT(M_Fired(2)->color, 2);
    CHECK(M_Fired(0)->speed == 0.8f);
    CHECK_EQ_INT(M_Fired(0)->sound, 0x19);
    CHECK_EQ_INT(M_Fired(0)->flags, BULLET_FLAG_SOUND | BULLET_FLAG_SPAWN_3);
    CHECK_EQ_INT(M_Fired(0)->commands[0].flag, 0);
    CHECK_EQ_INT(g_SoundEvents->queue[0], 0);
    m_Enemy.callbacks.timer.current = 5;
    M_Run(ECL_FUNC_FIRE_FROM_TALL_BULLETS, 0);
    CHECK_EQ_INT(M_FiredCount(), 6);
    const BULLET *const turning = M_Fired(4);
    CHECK(turning->speed == 1.2f);
    CHECK_EQ_INT(turning->commands[0].count, 1);
    CHECK(M_CommandIs(
        &turning->commands[0], BULLET_FLAG_TURN_AT_PLAYER, 60, 0.0f, 3.1f));
    M_TearDown();
}

TEST(fire_from_tall_bullets_2_skips_the_frames_after_every_third)
{
    M_SetUp("fire_tall_2");
    M_AddTallSources(2);
    m_Enemy.callbacks.timer.current = 2;
    M_Run(ECL_FUNC_FIRE_FROM_TALL_BULLETS_2, 0);
    CHECK_EQ_INT(M_FiredCount(), 0);
    m_Enemy.callbacks.timer.current = 3;
    M_Run(ECL_FUNC_FIRE_FROM_TALL_BULLETS_2, 0);
    CHECK_EQ_INT(M_FiredCount(), 2);
    CHECK_EQ_INT(M_Fired(0)->color, 10);
    CHECK_EQ_INT(M_Fired(1)->color, 13);
    CHECK(M_Fired(0)->speed == 0.8f);
    CHECK_EQ_INT(M_Fired(0)->commands[0].flag, 0);
    m_Enemy.callbacks.timer.current = 4;
    M_Run(ECL_FUNC_FIRE_FROM_TALL_BULLETS_2, 0);
    CHECK_EQ_INT(M_FiredCount(), 4);
    CHECK(M_Fired(2)->speed == 1.2f);
    CHECK(M_CommandIs(
        &M_Fired(2)->commands[0], BULLET_FLAG_TURN_AT_PLAYER, 40, 0.0f, 2.9f));
    M_TearDown();
}
