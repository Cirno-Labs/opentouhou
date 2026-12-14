#include "th07/bullet_pool.h"
#include "th07/effect_pool.h"
#include "th07/enemy/ecl/vm.h"
#include "th07/enemy/pool.h"
#include "th07/game_time.h"
#include "th07/screen_effect.h"
#include "th07/session.h"
#include "th07/sound.h"
#include "th07/stage.h"

#include "core/base/assert.h"
#include "core/base/color.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/random.h"

#define M_TALL_HEIGHT 60.0f
#define M_BURST_HEIGHT 48.0f
#define M_BURST_SPREAD MATH_PI_RATIO(3, 2)
#define M_UNTURNED_FIRST_SPRITE 0x278
#define M_UNTURNED_LAST_SPRITE 0x27f
#define M_UNTURNED_SPRITE 0x27c

static const int16_t m_BurstTallColors[3] = { 2, 2, 1 };
static const int16_t m_BurstTallFixedColors[3] = { 4, 4, 2 };
static const int16_t m_FireFromTallColors[2] = { 6, 2 };
static const int16_t m_FireFromTallColors2[2] = { 10, 13 };

static bool M_IsLive(const BULLET *const bullet)
{
    return bullet->state != BULLET_FREE && bullet->state != BULLET_FADING;
}

// The original reads the sprite of a bullet without checking it.
static float M_Height(const BULLET *const bullet)
{
    ASSERT(bullet->sprites.flying.sprite_data != nullptr);
    return bullet->sprites.flying.sprite_data->height;
}

static int32_t M_Difficulty(void)
{
    return g_Session->run.difficulty;
}

static void M_WarpToBoss(ENEMY *const enemy, const int32_t arg)
{
    ASSERT(arg >= 0 && arg < ENEMY_BOSS_COUNT);
    const ENEMY *const boss = g_EnemyPool->bosses[arg];
    ASSERT(boss != nullptr);
    enemy->move.pos = boss->move.pos;
    enemy->move.velocity = boss->move.velocity;
    enemy->move.angle = boss->move.angle;
    enemy->flags.warping_to_boss = true;
}

static void M_SpinBullets(ENEMY *const enemy, const int32_t arg)
{
    ScreenEffect_Shake(30, 12, 0);
    ScreenEffect_Flash(4, 3, COLOR_ARGB(0x80, 0xff, 0xcf, 0xcf));
    BulletPool_Spin(arg);
}

static void M_FansFromNearBullets(ENEMY *const enemy, const int32_t arg)
{
    float range;
    switch (arg) {
    case 0:
        ScreenEffect_Shake(32, 12, 0);
        ScreenEffect_Flash(4, 1, COLOR_ARGB(0x80, 0xcf, 0xcf, 0xff));
        range = 128.0f;
        break;
    case 1:
        range = 192.0f;
        break;
    case 2:
        range = 256.0f;
        break;
    case 3:
        range = 999.0f;
        break;
    default:
        // The original compares with an uninitialized range.
        ASSERT(false);
        range = 0.0f;
        break;
    }
    BULLET_SHOOTER shooter;
    BulletPool_ResetShooter(&shooter);
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        const BULLET *const bullet = &g_BulletPool->bullets[i];
        if (!M_IsLive(bullet) || bullet->sprites.flying.sprite_data == nullptr
            || bullet->color != 2) {
            continue;
        }
        const float dx = enemy->move.pos.x - bullet->pos.x;
        const float dy = enemy->move.pos.y - bullet->pos.y;
        if (!(X87_Sqrt(dx * dx + dy * dy) < range)) {
            continue;
        }
        shooter.pos = bullet->pos;
        shooter.type = 0;
        shooter.color = 6;
        shooter.angle1 = 0.0f;
        shooter.angle2 = -MATH_PI;
        shooter.speed1 = 0.7f;
        shooter.columns = 2;
        shooter.rows = 1;
        shooter.flags = BULLET_FLAG_SPAWN_1;
        shooter.aim = BULLET_AIM_RANDOM_ANGLE;
        BulletPool_SetShooterCommand(
            &shooter, 0,
            (BULLET_COMMAND) {
                .args = {
                    Random_F32InRange(0.005f) + 0.013f,
                    MATH_HALF_PI,
                },
                .frames = 180,
                .flag = BULLET_FLAG_ACCELERATE,
            });
        BulletPool_FirePattern(&shooter);
        Bullet_Free(bullet);
    }
}

static void M_TallBulletToEffect(ENEMY *const enemy, const int32_t arg)
{
    enemy->script.state.vars.floats[0] = -999.0f;
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        const BULLET *const bullet = &g_BulletPool->bullets[i];
        if (!M_IsLive(bullet) || !(M_Height(bullet) >= M_TALL_HEIGHT)) {
            continue;
        }
        enemy->script.state.vars.floats[0] = bullet->pos.x;
        enemy->script.state.vars.floats[1] = bullet->pos.y;
        EffectPool_Spawn(EFFECT_EXPLOSION_LARGE, bullet->pos, 1, COLOR_WHITE);
        Bullet_Free(bullet);
        break;
    }
}

static void M_CopyBossCircle(ENEMY *const enemy, const int32_t arg)
{
    const ENEMY *const boss = g_EnemyPool->bosses[0];
    ASSERT(boss != nullptr);
    enemy->move.start = boss->move.pos;
    enemy->move.circle.radius = boss->move.circle.radius;
    enemy->move.circle.angular_velocity = boss->move.circle.angular_velocity;
}

static void M_FansBackFromBullets(ENEMY *const enemy, const int32_t arg)
{
    BULLET_SHOOTER shooter;
    BulletPool_ResetShooter(&shooter);
    const bool lunatic = M_Difficulty() == 3;
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        const BULLET *const bullet = &g_BulletPool->bullets[i];
        if (!M_IsLive(bullet) || bullet->sprites.flying.sprite_data == nullptr
            || !(
                (arg == 0 && bullet->color == 6)
                || (arg == 1 && bullet->color == 15)
                || (arg == 2 && bullet->color == 2))) {
            continue;
        }
        shooter.pos = bullet->pos;
        shooter.type = 6;
        shooter.color = 15;
        shooter.angle1 = Angle_AddNormalize(bullet->angle, MATH_PI);
        shooter.angle2 = MATH_PI_RATIO(1, 6);
        shooter.speed1 = bullet->speed * 1.1f;
        if (M_Difficulty() < 3) {
            shooter.columns = 4;
        } else {
            shooter.columns = 2;
            shooter.angle2 = MATH_HALF_PI;
        }
        shooter.rows = 1;
        shooter.flags = BULLET_FLAG_SPAWN_1;
        BulletPool_SetShooterCommand(
            &shooter, 0,
            (BULLET_COMMAND) {
                .frames = 130,
                .flag = BULLET_FLAG_STAY_OUTSIDE,
            });
        // The flags below drop the command's flag again, except for arg 0
        // and on Lunatic, so that the command does not run.
        if (arg == 0) {
            shooter.flags = BULLET_FLAG_STAY_OUTSIDE | BULLET_FLAG_SPAWN_1;
        } else if (arg == 1) {
            shooter.flags = lunatic
                ? BULLET_FLAG_STAY_OUTSIDE | BULLET_FLAG_SPAWN_1
                : BULLET_FLAG_SPAWN_1;
            shooter.color = 2;
        } else if (arg == 2) {
            shooter.flags = BULLET_FLAG_SPAWN_1;
            shooter.color = 10;
        }
        shooter.aim = BULLET_AIM_FAN;
        BulletPool_FirePattern(&shooter);
        shooter.angle2 = MATH_PI_RATIO(1, 3);
        if (arg == 0) {
            shooter.flags = BULLET_FLAG_STAY_OUTSIDE;
        } else if (arg == 1) {
            shooter.flags = lunatic ? BULLET_FLAG_STAY_OUTSIDE : 0;
        } else {
            shooter.flags = 0;
        }
        shooter.speed1 = bullet->speed * 0.7f;
        shooter.columns = 2;
        BulletPool_FirePattern(&shooter);
        shooter.speed1 = bullet->speed * 0.85f;
        shooter.columns = 1;
        BulletPool_FirePattern(&shooter);
        Bullet_Free(bullet);
    }
}

static void M_TurnAtLaserEdges(ENEMY *const enemy, const int32_t arg)
{
    BulletPool_TurnAtLaserEdges(enemy->callbacks.timer.current);
}

static void M_DeflectOffLasers(ENEMY *const enemy, const int32_t arg)
{
    BulletPool_DeflectOffLasers(enemy->callbacks.timer.current);
}

static void M_StartPetalsFalling(ENEMY *const enemy, const int32_t arg)
{
    ScreenEffect_Shake(80, 8, 0);
    EffectPool_StartPetalsFalling();
}

static void M_SlowDown(ENEMY *const enemy, const int32_t arg)
{
    GameTime_SlowDown(1.0f / (float)arg);
    Stage_InterruptSpellBackgrounds(2);
    BulletPool_SlowDown();
}

static void M_EndSlowDown(ENEMY *const enemy, const int32_t arg)
{
    BulletPool_EndSlowDown();
    // The original sets a flag of the app for a speed 1 / arg below 1,
    // which no script asks for.
    ASSERT(arg == 0 || arg == 1);
    GameTime_Resume();
    Stage_InterruptSpellBackgrounds(1);
}

// Fires count bullets around bullet, each of one of three small types at
// random in its color from colors, speeding up from 0.1.
static void M_Burst(
    BULLET_SHOOTER *const shooter, const BULLET *const bullet,
    const int32_t count, const int16_t colors[3], const bool alternate_spawn,
    const int32_t arg)
{
    for (int32_t j = 0; j < count; j++) {
        shooter->pos = bullet->pos;
        shooter->pos.x += Random_F32() * 32.0f - 16.0f;
        shooter->pos.y += Random_F32() * 32.0f - 16.0f;
        switch (Random_U16InRange(3)) {
        case 0:
            shooter->type = 0;
            shooter->color = colors[0];
            break;
        case 1:
            shooter->type = 3;
            shooter->color = colors[1];
            break;
        case 2:
            shooter->type = 7;
            shooter->color = colors[2];
            break;
        }
        if (arg == 0) {
            shooter->angle1 = Random_F32() * M_BURST_SPREAD - MATH_HALF_PI;
        } else {
            shooter->angle1 = Angle_AddNormalize(
                Random_F32() * M_BURST_SPREAD, MATH_QUARTER_PI);
        }
        shooter->speed1 = 0.1f;
        shooter->columns = 1;
        shooter->rows = 1;
        shooter->flags =
            alternate_spawn && (j & 1) != 0 ? BULLET_FLAG_SPAWN_1 : 0;
        shooter->aim = BULLET_AIM_FAN;
        BulletPool_SetShooterCommand(
            shooter, 0,
            (BULLET_COMMAND) {
                .args = { Random_F32() * 0.008f + 0.01f, 0.0f },
                .frames = 100,
                .flag = BULLET_FLAG_CURVE,
            });
        BulletPool_FirePattern(shooter);
    }
}

static void M_BurstTallBullets(ENEMY *const enemy, const int32_t arg)
{
    BULLET_SHOOTER shooter;
    BulletPool_ResetShooter(&shooter);
    ScreenEffect_Flash(8, 1, COLOR_ARGB(0x50, 0xcf, 0xcf, 0xff));
    const int32_t difficulty = M_Difficulty();
    const int32_t count = difficulty == DIFFICULTY_EASY //
        ? 10
        : difficulty == DIFFICULTY_NORMAL //
            ? 18
            : difficulty == DIFFICULTY_HARD //
                ? 22
                : 25;
    const float reach = difficulty < DIFFICULTY_HARD ? 64.0f : 48.0f;
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        const BULLET *const bullet = &g_BulletPool->bullets[i];
        if (bullet->state == BULLET_FREE) {
            continue;
        }
        if (M_Height(bullet) > M_BURST_HEIGHT
            && enemy->move.pos.y - reach < bullet->pos.y
            && enemy->move.pos.y + reach > bullet->pos.y) {
            M_Burst(&shooter, bullet, count, m_BurstTallColors, true, arg);
            Bullet_Free(bullet);
        }
    }
}

static void M_TurnBulletsBelow(ENEMY *const enemy, const int32_t arg)
{
    BulletPool_TurnBelow(enemy->move.pos);
}

static void M_AimTurnedBullets(ENEMY *const enemy, const int32_t arg)
{
    ScreenEffect_Flash(16, 1, COLOR_ARGB(0x50, 0xcf, 0xcf, 0xff));
    BulletPool_AimTurned();
}

static bool M_IsUnturnedSprite(const BULLET *const bullet)
{
    const int16_t sprite = bullet->sprites.flying.sprite;
    return sprite >= M_UNTURNED_FIRST_SPRITE
        && sprite <= M_UNTURNED_LAST_SPRITE;
}

static void M_FireBackFromUnturned(ENEMY *const enemy, const int32_t arg)
{
    BULLET_SHOOTER shooter;
    BulletPool_ResetShooter(&shooter);
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        const BULLET *const bullet = &g_BulletPool->bullets[i];
        if (bullet->state == BULLET_FREE || bullet->pattern_state != 0
            || !M_IsUnturnedSprite(bullet)) {
            continue;
        }
        shooter.pos = bullet->pos;
        shooter.type = 0;
        shooter.color = 6;
        shooter.angle1 = Angle_AddNormalize(bullet->angle, MATH_PI);
        shooter.angle2 = MATH_PI_RATIO(1, 8);
        shooter.speed1 = enemy->script.state.vars.floats[1];
        shooter.columns = 5;
        shooter.rows = 1;
        shooter.flags = BULLET_FLAG_SPAWN_1;
        shooter.aim = BULLET_AIM_FAN;
        BulletPool_FirePattern(&shooter);
    }
}

static void M_BulletsToEnemies(ENEMY *const enemy, const int32_t arg)
{
    ECL_VARS vars = enemy->script.state.vars;
    const int32_t sub = enemy->script.state.sub + 1;
    float theta = -MATH_PI;
    ScreenEffect_Flash(12, 1, COLOR_ARGB(0x80, 0xcf, 0xcf, 0xff));
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        const BULLET *const bullet = &g_BulletPool->bullets[i];
        if (bullet->state == BULLET_FREE) {
            continue;
        }
        if (bullet->pattern_state == 0
            && bullet->sprites.flying.sprite == M_UNTURNED_SPRITE) {
            vars.floats[0] = bullet->angle;
            vars.floats[7] = theta;
            theta += MATH_QUARTER_PI;
            EnemyPool_SpawnWithVars(sub, bullet->pos, 1, -2, 10, &vars);
            Bullet_Free(bullet);
        } else if (M_IsUnturnedSprite(bullet)) {
            Bullet_Free(bullet);
        }
    }
}

static void M_CountUnturned(ENEMY *const enemy, const int32_t arg)
{
    enemy->script.state.vars.ints[0] = 0;
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        const BULLET *const bullet = &g_BulletPool->bullets[i];
        if (bullet->state != BULLET_FREE && bullet->pattern_state == 0
            && bullet->sprites.flying.sprite == M_UNTURNED_SPRITE) {
            enemy->script.state.vars.ints[0]++;
        }
    }
}

static void M_PlayBossMusic(ENEMY *const enemy, const int32_t arg)
{
    Sound_PlayMusic(g_Stage->data.song_paths[2]);
}

static void M_BurstTallBulletsFixed(ENEMY *const enemy, const int32_t arg)
{
    BULLET_SHOOTER shooter;
    BulletPool_ResetShooter(&shooter);
    const float reach = M_Difficulty() == 2 ? 128.0f : 180.0f;
    ScreenEffect_Flash(8, 1, COLOR_ARGB(0x50, 0xcf, 0xcf, 0xff));
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        const BULLET *const bullet = &g_BulletPool->bullets[i];
        if (bullet->state == BULLET_FREE) {
            continue;
        }
        if (M_Height(bullet) > M_BURST_HEIGHT
            && enemy->move.pos.y - reach < bullet->pos.y
            && reach + enemy->move.pos.y > bullet->pos.y) {
            M_Burst(&shooter, bullet, 15, m_BurstTallFixedColors, false, arg);
            Bullet_Free(bullet);
        }
    }
}

// Fires from each tall bullet above y 320 that does not turn: columns slow
// bullets in variant 0, or one fast one that turns at the player once.
static void M_FireFromTall(
    const int32_t variant, const int16_t colors[2], const int16_t color_from,
    const int16_t columns, const int32_t turn_frames, const float turn_speed)
{
    BULLET_SHOOTER shooter;
    BulletPool_ResetShooter(&shooter);
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        const BULLET *const bullet = &g_BulletPool->bullets[i];
        if (bullet->state == BULLET_FREE
            || !(
                (bullet->running & BULLET_FLAG_TURN) == 0
                && bullet->pos.y < 320.0f
                && M_Height(bullet) > M_TALL_HEIGHT)) {
            continue;
        }
        shooter.pos = bullet->pos;
        shooter.type = variant != 0 ? 1 : 3;
        shooter.color = bullet->color == color_from ? colors[0] : colors[1];
        shooter.angle1 = Random_F32() * MATH_TWO_PI - MATH_PI;
        shooter.angle2 = -MATH_PI;
        shooter.speed1 = variant != 0 ? 1.2f : 0.8f;
        shooter.columns = variant != 0 ? 1 : columns;
        shooter.rows = 1;
        shooter.flags = BULLET_FLAG_SOUND | BULLET_FLAG_SPAWN_3;
        shooter.aim = BULLET_AIM_RING;
        shooter.bullet_sound = 0x19;
        if (variant != 0) {
            BulletPool_SetShooterCommand(
                &shooter, 0,
                (BULLET_COMMAND) {
                    .args = { 0.0f, turn_speed },
                    .frames = turn_frames,
                    .count = 1,
                    .flag = BULLET_FLAG_TURN_AT_PLAYER,
                });
        }
        BulletPool_FirePattern(&shooter);
    }
}

static void M_Nop(ENEMY *const enemy, const int32_t arg)
{
}

static void M_Flash(ENEMY *const enemy, const int32_t arg)
{
    ScreenEffect_Flash(arg, 1, COLOR_ARGB(0xd0, 0xcf, 0xcf, 0xff));
}

static void M_FadeOutMusic(ENEMY *const enemy, const int32_t arg)
{
    Sound_FadeOutMusic(3.0f);
}

static void M_FireFromTallBullets(ENEMY *const enemy, const int32_t arg)
{
    const int32_t frame = enemy->callbacks.timer.current;
    if (frame % 3 != 0) {
        M_FireFromTall(frame % 2, m_FireFromTallColors, 1, 2, 60, 3.1f);
    }
}

static void M_FireFromTallBullets2(ENEMY *const enemy, const int32_t arg)
{
    const int32_t frame = enemy->callbacks.timer.current;
    if (frame % 3 != 2) {
        M_FireFromTall(frame % 3, m_FireFromTallColors2, 2, 1, 40, 2.9f);
    }
}

const ECL_PATTERN g_EnemyEclPatterns[ECL_FUNC_COUNT] = {
    [ECL_FUNC_WARP_TO_BOSS] = { .run = M_WarpToBoss },
    [ECL_FUNC_SPIN_BULLETS] = { .run = M_SpinBullets },
    [ECL_FUNC_FANS_FROM_NEAR_BULLETS] = { .run = M_FansFromNearBullets },
    [ECL_FUNC_NOP] = { .run = M_Nop },
    [ECL_FUNC_TALL_BULLET_TO_EFFECT] = { .run = M_TallBulletToEffect },
    [ECL_FUNC_COPY_BOSS_CIRCLE] = { .run = M_CopyBossCircle },
    [ECL_FUNC_FANS_BACK_FROM_BULLETS] = { .run = M_FansBackFromBullets },
    [ECL_FUNC_TURN_AT_LASER_EDGES] = { .run = M_TurnAtLaserEdges },
    [ECL_FUNC_DEFLECT_OFF_LASERS] = { .run = M_DeflectOffLasers },
    [ECL_FUNC_START_PETALS_FALLING] = { .run = M_StartPetalsFalling },
    [ECL_FUNC_SLOW_DOWN] = { .run = M_SlowDown },
    [ECL_FUNC_END_SLOW_DOWN] = { .run = M_EndSlowDown },
    [ECL_FUNC_BURST_TALL_BULLETS] = { .run = M_BurstTallBullets },
    [ECL_FUNC_TURN_BULLETS_BELOW] = { .run = M_TurnBulletsBelow },
    [ECL_FUNC_AIM_TURNED_BULLETS] = { .run = M_AimTurnedBullets },
    [ECL_FUNC_FLASH] = { .run = M_Flash },
    [ECL_FUNC_FIRE_BACK_FROM_UNTURNED] = { .run = M_FireBackFromUnturned },
    [ECL_FUNC_BULLETS_TO_ENEMIES] = { .run = M_BulletsToEnemies },
    [ECL_FUNC_COUNT_UNTURNED] = { .run = M_CountUnturned },
    [ECL_FUNC_FADE_OUT_MUSIC] = { .run = M_FadeOutMusic },
    [ECL_FUNC_PLAY_BOSS_MUSIC] = { .run = M_PlayBossMusic },
    [ECL_FUNC_BURST_TALL_BULLETS_FIXED] = { .run = M_BurstTallBulletsFixed },
    [ECL_FUNC_FIRE_FROM_TALL_BULLETS] = { .run = M_FireFromTallBullets },
    [ECL_FUNC_FIRE_FROM_TALL_BULLETS_2] = { .run = M_FireFromTallBullets2 },
};
