#include "th06/anm.h"
#include "th06/bullet_pool.h"
#include "th06/effect_pool.h"
#include "th06/enemy/ecl/vm.h"
#include "th06/enemy/pool.h"
#include "th06/game_time.h"
#include "th06/item_pool.h"
#include "th06/player.h"
#include "th06/session.h"
#include "th06/sound.h"

#include "core/base/assert.h"
#include "core/base/color.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/random.h"

static const int32_t m_ShotTypeValues[2][2][3] = {
    { { 0, 3, 1 }, { 2, 3, 4 } },
    { { 1, 4, 0 }, { 4, 2, 3 } },
};

// Holds the star of ECL_FUNC_STAR_PATTERN: its corners, and where its
// center moves from and to. It lasts across loads.
static struct {
    float angles[6];
    VEC3 from;
    VEC3 to;
} m_Star;

// Returns the argument of a pattern function, opcode 121's second word.
// A frame function has no instruction, so a function that reads it is
// fatal there.
static int32_t M_FuncArg(const int32_t *const arg)
{
    ASSERT(arg != nullptr);
    return *arg;
}

static void M_SinCosScale(VEC3 *const v, const float angle, const float radius)
{
    X87_SinCosScale(angle, radius, &v->x, &v->y);
}

static bool M_IsShown(const BULLET *const bullet)
{
    return bullet->state != BULLET_FREE && bullet->state != BULLET_FADING;
}

static void M_FreezeBullets(ENEMY *const enemy, const int32_t *const arg)
{
    const int32_t choice = M_FuncArg(arg);
    EffectPool_Spawn(EFFECT_SHOCKWAVE, enemy->move.pos, 1, COLOR_WHITE);
    BulletPool_StopAll(choice);
}

static void M_ShootFromRandomPoint(ENEMY *const enemy, const int32_t *const arg)
{
    float range = (float)M_FuncArg(arg);
    BULLET_SHOOTER *const shooter = &enemy->shots.shooter;
    shooter->pos = Vec3_Add(enemy->move.pos, enemy->shots.offset);
    shooter->pos.x =
        Random_F32InRange(range) + enemy->move.pos.x - range / 2.0f;
    range *= 0.75f;
    shooter->pos.y =
        Random_F32InRange(range) + enemy->move.pos.y - range / 2.0f;
    BulletPool_FirePattern(shooter);
}

// Every sixth frame until int_vars[2] reaches int_vars[3], fires five
// patterns from points on a star of radius float_vars[3], whose center
// moves from the enemy towards where the player was.
static void M_StarPattern(ENEMY *const enemy, const int32_t *const arg)
{
    ECL_STATE *const state = &enemy->script.state;
    BULLET_SHOOTER *const shooter = &enemy->shots.shooter;
    if (state->int_vars[2] >= state->int_vars[3]) {
        state->frame_func = ECL_FUNC_NONE;
        return;
    }
    if (state->int_vars[2] == 0) {
        m_Star.from = enemy->move.pos;
        m_Star.to = g_Player->pos;
        m_Star.angles[0] = Random_F32InRange(MATH_TWO_PI) - MATH_PI;
        m_Star.angles[1] =
            Angle_AddNormalize(m_Star.angles[0], MATH_PI_RATIO(4, 5));
    }
    if (state->int_vars[2] % 30 == 0) {
        m_Star.angles[0] = m_Star.angles[1];
        for (int32_t i = 1; i < 6; i++) {
            m_Star.angles[i] =
                Angle_AddNormalize(m_Star.angles[i - 1], MATH_PI_RATIO(4, 5));
        }
    }
    if (state->int_vars[2] % 6 == 0) {
        float progress = (float)state->int_vars[2] / (float)state->int_vars[3];
        const float t = progress * 0.1f;
        VEC3 center = Vec3_Add(
            Vec3_Scale(Vec3_Sub(m_Star.to, m_Star.from), t), m_Star.from);
        center.z = 0.0f;
        progress += 0.5f;
        shooter->angle1 = MATH_PI_RATIO(1, 3) * progress;
        for (int32_t i = 0; i < 5; i++) {
            const float s = (float)(state->int_vars[2] % 30) / 30.0f;
            VEC3 from = {};
            VEC3 to = {};
            M_SinCosScale(&from, m_Star.angles[i], state->float_vars[3]);
            M_SinCosScale(&to, m_Star.angles[i + 1], state->float_vars[3]);
            from = Vec3_Add(Vec3_Scale(Vec3_Sub(to, from), s), from);
            from.z = 0.0f;
            shooter->pos = Vec3_Add(center, from);
            const float speed = shooter->speed1;
            shooter->speed1 += Random_F32InRange(shooter->speed2);
            BulletPool_FirePattern(shooter);
            shooter->speed1 = speed;
            shooter->angle1 -= MATH_PI_RATIO(1, 6) * progress;
        }
        Sound_PlayEffect(SOUND_EFFECT_SHOT_0_QUIET);
    }
    state->int_vars[2]++;
}

static void M_GetShotTypeValues(ENEMY *const enemy, const int32_t *const arg)
{
    const uint8_t character = g_Session->run.character;
    const uint8_t shot_type = g_Session->run.shot_type;
    ASSERT(character < CHARACTER_COUNT && shot_type < SHOT_TYPE_COUNT);
    const int32_t *const values = m_ShotTypeValues[character][shot_type];
    enemy->script.state.int_vars[1] = values[0];
    enemy->script.state.int_vars[2] = values[1];
    enemy->script.state.int_vars[3] = values[2];
}

static void M_FreezeOrSendOff(ENEMY *const enemy, const int32_t *const arg)
{
    const int32_t mode = M_FuncArg(arg);
    if (mode < 2) {
        EffectPool_Spawn(EFFECT_SHOCKWAVE, enemy->move.pos, 1, COLOR_WHITE);
        GameTime_Freeze((int8_t)mode != 0);
    } else if (g_Session->run.difficulty <= DIFFICULTY_NORMAL) {
        BulletPool_SendOffLarge(14, MATH_PI_RATIO(3, 4), MATH_QUARTER_PI);
    } else {
        BulletPool_SendOffLarge(52, MATH_TWO_PI, 0.0f);
    }
    enemy->script.state.int_vars[2] = 0;
}

// Every ninth frame, fires a fan of nine bullets from an arc to one side
// of the enemy, the side alternating, on the way towards the player.
static void M_SideArcFans(ENEMY *const enemy, const int32_t *const arg)
{
    ECL_STATE *const state = &enemy->script.state;
    if (state->int_vars[2] % 9 == 0) {
        const int32_t count = state->int_vars[2] / 9;
        BULLET_SHOOTER shooter = {};
        shooter.type = 8;
        shooter.aim = BULLET_AIM_FAN_AT_PLAYER;
        shooter.columns =
            g_Session->run.difficulty <= DIFFICULTY_NORMAL ? 1 : 3;
        shooter.rows = 1;
        shooter.angle2 = MATH_PI_RATIO(1, 6);
        shooter.flags = 0;
        const float scale = 0.5f - (float)count * 0.5f / 9.0f;
        VEC3 to_player = Vec3_Sub(g_Player->pos, enemy->move.pos);
        VEC3 perp = Vec3_Normalize(to_player);
        const float side = (count & 1) != 0 ? -256.0f : 256.0f;
        perp = Vec3_Scale(perp, side);
        to_player = Vec3_Scale(to_player, scale);
        const VEC3 offset = Vec3_Add(to_player, perp);
        perp = (VEC3) { -perp.x, -perp.y, -perp.z };
        float c = X87_Cos(MATH_QUARTER_PI);
        float s = X87_Sin(MATH_QUARTER_PI);
        VEC3 old = perp;
        perp.x = old.x * c + old.y * s;
        perp.y = -old.x * s + old.y * c;
        c = X87_Cos(-0.17453294f);
        s = X87_Sin(-0.17453294f);
        shooter.angle1 = 0.0f;
        float angle = -MATH_QUARTER_PI;
        for (int32_t i = 0; i < 9; i++, angle += 0.17453294f) {
            old = perp;
            perp.x = old.x * c + old.y * s;
            perp.y = -old.x * s + old.y * c;
            shooter.pos = Vec3_Add(Vec3_Add(enemy->move.pos, perp), offset);
            shooter.speed1 = 2.0f;
            if ((count & 1) != 0
                && g_Session->run.difficulty <= DIFFICULTY_NORMAL) {
                shooter.angle1 = angle;
            }
            shooter.color = 3;
            BulletPool_FirePattern(&shooter);
        }
        Sound_PlayEffect(SOUND_EFFECT_SHOT_0);
    }
    state->int_vars[2]++;
}

static void M_SpawnSpark(const VEC3 pos, const int32_t k)
{
    EFFECT *const effect = EffectPool_Spawn(
        EFFECT_SPARK, pos, 1, COLOR_ARGB(0xff, 0x30, 0x30, 0xff));
    effect->velocity.x = (Random_F32() * 40.0f - 20.0f) / 60.0f;
    effect->velocity.y = 8.0f * (float)k / 60.0f - 0.26666668f;
    effect->velocity.z = 0.0f;
    const VEC3 back = {
        -effect->velocity.x,
        -effect->velocity.y,
        -effect->velocity.z,
    };
    effect->acceleration = Vec3_Scale(back, 1.0f / 120.0f);
}

// While the enemy is shown, spawns pairs of sparks on a turning circle
// around it, more often as sparks.timer counts up. Releases the orbits of
// a hidden enemy.
static void M_SparkCircle(ENEMY *const enemy, const int32_t *const arg)
{
    if (enemy->flags.hidden) {
        Enemy_FadeOutOrbits(enemy);
        return;
    }
    enemy->sparks.angle += 0.017453292f;
    if (enemy->sparks.angle >= MATH_QUARTER_PI) {
        enemy->sparks.angle -= MATH_HALF_PI;
    }
    const TIMER *const timer = &enemy->sparks.timer;
    if (Timer_HasTicked(timer)
        && (timer->current > 120
            || (timer->current > 60 && timer->current % 2 == 0)
            || (timer->current > 30 && timer->current % 4 == 0)
            || timer->current % 8 == 0)) {
        int32_t k = timer->current % 16;
        k = Random_U16InRange((uint16_t)(k / 2)) + k / 2;
        float r = (float)k * 160.0f / 16.0f + 32.0f;
        const float angle = enemy->sparks.angle - (float)k * MATH_PI / 40.0f;
        if (r < -MATH_QUARTER_PI) {
            r += MATH_HALF_PI;
        }
        VEC3 pos = enemy->move.pos;
        pos.x += X87_Cos(angle) * r;
        pos.y += X87_Sin(angle) * r;
        M_SpawnSpark(pos, k);
        pos = enemy->move.pos;
        pos.x -= X87_Cos(angle) * r;
        pos.y += X87_Sin(angle) * r;
        M_SpawnSpark(pos, k);
    }
    Timer_Tick(&enemy->sparks.timer);
}

// From two rings of eight points around the enemy, turning opposite ways,
// fires lasers (argument 0) or the shooter of the enemy outwards, three
// times.
static void M_TwoRingShots(ENEMY *const enemy, const int32_t *const arg)
{
    const int32_t mode = M_FuncArg(arg);
    BULLET_SHOOTER shooter = {};
    VEC3 at[8];
    const float origin = Random_F32InRange(MATH_TWO_PI);
    for (int32_t half = 0; half < 2; half++) {
        const float start =
            // raw pi: 7/8 of the float pi, an ulp above 7/8 pi.
            half == 0 ? -MATH_PI + origin : -2.7488937f + origin;
        const float step = half == 0 ? MATH_QUARTER_PI : -MATH_QUARTER_PI;
        float angle = start;
        float radius = 32.0f;
        for (int32_t i = 0; i < 8; i++) {
            at[i] = enemy->move.pos;
            at[i].x += X87_Cos(angle) * radius;
            at[i].y += X87_Sin(angle) * radius;
            angle += MATH_QUARTER_PI;
        }
        angle = start;
        for (int32_t k = 0; k < 3; k++) {
            radius = k < 2 ? 112.0f : 480.0f;
            for (int32_t i = 0; i < 8; i++) {
                shooter.pos = at[i];
                shooter.type = 1;
                if (mode == 0) {
                    const bool easy =
                        g_Session->run.difficulty <= DIFFICULTY_NORMAL;
                    shooter.color = easy ? 2 : 8;
                    shooter.angle1 = angle;
                    shooter.speed1 = 0.0f;
                    shooter.ex_floats[0] = 0.0f;
                    shooter.ex_floats[1] = easy ? radius : 440.0f;
                    shooter.ex_floats[2] = easy ? radius : 440.0f;
                    shooter.ex_floats[3] = easy ? 28.0f : 20.0f;
                    shooter.ex_ints[0] = k * 16 + 60;
                    shooter.ex_ints[1] = 90 - k * 16;
                    shooter.ex_ints[2] = 16;
                    shooter.ex_ints[3] = 50;
                    shooter.laser_end_hit_frames = 16;
                    shooter.flags = BULLET_FLAG_SPAWN_1;
                    shooter.aim = BULLET_AIM_FAN;
                    BulletPool_SpawnLaser(&shooter);
                } else {
                    enemy->shots.shooter.pos = shooter.pos;
                    BulletPool_FirePattern(&enemy->shots.shooter);
                }
                at[i].x += X87_Cos(angle) * radius;
                at[i].y += X87_Sin(angle) * radius;
                angle += MATH_QUARTER_PI;
            }
            angle += step - MATH_TWO_PI;
        }
    }
}

// Fires one bullet in a random direction from every large bullet, and
// counts them in int_vars[3]. The bullets it fires are tested too.
static void M_ShootFromLargeBullets(
    ENEMY *const enemy, const int32_t *const arg)
{
    int32_t count = 0;
    BULLET_SHOOTER shooter = {};
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        const BULLET *const bullet = &g_BulletPool->bullets[i];
        if (!M_IsShown(bullet) || !Bullet_IsLarge(bullet)) {
            continue;
        }
        shooter.pos = bullet->pos;
        shooter.type = 3;
        shooter.color = 1;
        shooter.angle1 = Random_F32InRange(MATH_TWO_PI) - MATH_PI;
        shooter.speed1 = 0.0f;
        shooter.columns = 1;
        shooter.rows = 1;
        shooter.flags = BULLET_FLAG_SPAWN_3;
        shooter.aim = BULLET_AIM_FAN;
        BulletPool_FirePattern(&shooter);
        count++;
    }
    enemy->script.state.int_vars[3] = count;
}

static void M_SwirlStoppedBullets(ENEMY *const enemy, const int32_t *const arg)
{
    const float base = Random_F32InRange(MATH_TWO_PI) - MATH_PI;
    EffectPool_Spawn(EFFECT_SHOCKWAVE, enemy->move.pos, 1, COLOR_WHITE);
    BulletPool_SwirlStopped(enemy->move.pos, base);
}

// Is like M_SwirlStoppedBullets, each bullet accelerating in a random
// direction. It draws the base angle of the swirl all the same.
static void M_ScatterStoppedBullets(
    ENEMY *const enemy, const int32_t *const arg)
{
    Random_F32InRange(MATH_TWO_PI);
    EffectPool_Spawn(EFFECT_SHOCKWAVE, enemy->move.pos, 1, COLOR_WHITE);
    BulletPool_ScatterStopped();
}

// Runs M_SparkCircle while the enemy has life. A bomb makes the enemy
// unable to be shot until 60 frames after it ends.
static void M_SparksAndBombShield(ENEMY *const enemy, const int32_t *const arg)
{
    if (enemy->life <= 0) {
        return;
    }
    M_SparkCircle(enemy, arg);
    if (Player_IsBombing()) {
        if (enemy->turns.left >= 0) {
            Anm_StartScript(&enemy->vm, 0x1a5);
            enemy->turns.left = -1;
        }
        enemy->flags.shootable = false;
        Timer_Set(&enemy->shield_timer, 60);
    } else if (enemy->shield_timer.current > 0) {
        enemy->shield_timer.current -= 1;
        if (enemy->shield_timer.current == 0) {
            if (enemy->turns.left < 0) {
                Anm_StartScript(&enemy->vm, 0x1a0);
                enemy->turns.left = 0xa1;
            }
            enemy->flags.shootable = true;
        }
    }
}

static void M_ShootFromLasers(ENEMY *const enemy, const int32_t *const arg)
{
    BULLET_SHOOTER *const shooter = &enemy->shots.shooter;
    for (int32_t i = 0; i < 8; i++) {
        const LASER *const laser = enemy->shots.lasers[i];
        if (laser != nullptr && laser->active) {
            shooter->pos = (VEC3) { 64.0f, 0.0f, 0.0f };
            Angle_Rotate2D(&shooter->pos, &shooter->pos, laser->angle);
            shooter->pos = Vec3_Add(shooter->pos, enemy->move.pos);
            BulletPool_FirePattern(shooter);
        }
    }
}

// Every sixth frame of int_vars[3], fires a copy of the shooter from
// points on a circle of radius float_vars[3] around the center of the
// play area, from angle float_vars[2], each aimed outwards and turned by
// float_vars[1].
static void M_ArenaCircleShots(ENEMY *const enemy, const int32_t *const arg)
{
    ECL_STATE *const state = &enemy->script.state;
    BULLET_SHOOTER shooter = enemy->shots.shooter;
    const int32_t count = M_FuncArg(arg);
    float angle = state->float_vars[2];
    if (state->int_vars[3] % 6 == 0) {
        for (int32_t i = 0; i < count;
             i++, angle += MATH_TWO_PI / (float)count) {
            M_SinCosScale(&shooter.pos, angle, state->float_vars[3]);
            shooter.pos.x += 192.0f;
            shooter.pos.y += 224.0f;
            shooter.angle1 = angle + state->float_vars[1];
            BulletPool_FirePattern(&shooter);
        }
    }
    state->int_vars[3]++;
}

static void M_ShootAlongLasers(ENEMY *const enemy, const int32_t *const arg)
{
    enemy->script.state.int_vars[3] = 0;
    for (int32_t i = 0; i < 8; i++) {
        const LASER *const laser = enemy->shots.lasers[i];
        if (laser == nullptr || !laser->active) {
            continue;
        }
        float r = laser->start_offset;
        float s;
        float c;
        X87_SinCos(laser->angle, &s, &c);
        while (laser->end_offset > r) {
            enemy->shots.shooter.pos = (VEC3) {
                c * r + laser->pos.x,
                s * r + laser->pos.y,
                0.0f,
            };
            BulletPool_FirePattern(&enemy->shots.shooter);
            r += 48.0f;
        }
        enemy->script.state.int_vars[3]++;
    }
}

// Around every large bullet, starts the small stopped bullets within 64
// accelerating away from the enemy, bent towards the direction of the
// large one, and moves them to the next color. Then runs
// M_SparksAndBombShield, and counts the large bullets in int_vars[3].
static void M_BurstAroundLargeBullets(
    ENEMY *const enemy, const int32_t *const arg)
{
    const int32_t count = BulletPool_BurstAroundLarge(enemy->move.pos);
    M_SparksAndBombShield(enemy, arg);
    enemy->script.state.int_vars[3] = count;
}

// Sets values that follow the life of the enemy, which counts as 0 from
// frame 7200 of callbacks.timer: with argument 0, float_vars[3] and
// int_vars[5]; else a random point in float_vars[2] and float_vars[3], in
// a box that widens as the life falls.
static void M_FollowLife(ENEMY *const enemy, const int32_t *const arg)
{
    ECL_STATE *const state = &enemy->script.state;
    int32_t life = enemy->life;
    if (enemy->callbacks.timer.current >= 7200) {
        life = 0;
    }
    if (M_FuncArg(arg) == 0) {
        state->float_vars[3] = 2.0f - (float)life * 1.0f / 6000.0f;
        state->int_vars[5] = life * 240 / 6000 + 40;
    } else {
        float range = 320.0f - (float)life * 160.0f / 6000.0f;
        state->float_vars[2] = 192.0f - range / 2.0f + Random_F32InRange(range);
        range = 128.0f - (float)life * 64.0f / 6000.0f;
        state->float_vars[3] = 96.0f - range / 2.0f + Random_F32InRange(range);
    }
}

const ECL_PATTERN g_EnemyEclPatterns[ECL_FUNC_COUNT] = {
    [ECL_FUNC_FREEZE_BULLETS] = { .run = M_FreezeBullets },
    [ECL_FUNC_SHOOT_FROM_RANDOM_POINT] = { .run = M_ShootFromRandomPoint },
    [ECL_FUNC_STAR_PATTERN] = { .run = M_StarPattern },
    [ECL_FUNC_GET_SHOT_TYPE_VALUES] = { .run = M_GetShotTypeValues },
    [ECL_FUNC_FREEZE_OR_SEND_OFF] = { .run = M_FreezeOrSendOff },
    [ECL_FUNC_SIDE_ARC_FANS] = { .run = M_SideArcFans },
    [ECL_FUNC_SPARK_CIRCLE] = { .run = M_SparkCircle },
    [ECL_FUNC_TWO_RING_SHOTS] = { .run = M_TwoRingShots },
    [ECL_FUNC_SHOOT_FROM_LARGE_BULLETS] = { .run = M_ShootFromLargeBullets },
    [ECL_FUNC_SWIRL_STOPPED_BULLETS] = { .run = M_SwirlStoppedBullets },
    [ECL_FUNC_SPARKS_AND_BOMB_SHIELD] = { .run = M_SparksAndBombShield },
    [ECL_FUNC_SCATTER_STOPPED_BULLETS] = { .run = M_ScatterStoppedBullets },
    [ECL_FUNC_SHOOT_FROM_LASERS] = { .run = M_ShootFromLasers },
    [ECL_FUNC_ARENA_CIRCLE_SHOTS] = { .run = M_ArenaCircleShots },
    [ECL_FUNC_SHOOT_ALONG_LASERS] = { .run = M_ShootAlongLasers },
    [ECL_FUNC_BURST_AROUND_LARGE_BULLETS] = {
        .run = M_BurstAroundLargeBullets,
    },
    [ECL_FUNC_FOLLOW_LIFE] = { .run = M_FollowLife },
};
