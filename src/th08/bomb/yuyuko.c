#include "th08/anm.h"
#include "th08/bomb.h"
#include "th08/effect_pool.h"
#include "th08/player.h"
#include "th08/playfield.h"
#include "th08/screen_effect.h"
#include "th08/sound.h"

#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/random.h"
#include "stg/timer.h"

#define M_FLOCK_COUNT 4
#define M_FLOCK_SIZE 16
#define M_DRAWN_BOMB_COUNT 0x60 // the bomb draws the first 96 parts only
#define M_AREA_FRAMES 500
#define M_GONE_RADIUS 500.0f
#define M_NO_ITEM 6
#define M_SPEED_SCALE 0.8f
#define M_SWARM_SCRIPT (PLAYER_FIRST_SCRIPT + 0x14)
#define M_SWARM_START 60 // of the Last Word's swarms
#define M_SWARM_END 200
#define M_SWARM_INTERVAL 20

// Holds a flock of 16 butterflies: their script, how far they turn and
// how much faster they fly out each frame.
typedef struct {
    int32_t script;
    float turn;
    float speed_step;
} M_FLOCK;

static const M_FLOCK m_Flocks[M_FLOCK_COUNT] = {
    { PLAYER_FIRST_SCRIPT + 0x12, 0.01308997f, 2.0f },
    { PLAYER_FIRST_SCRIPT + 0x13, -0.01308997f, 2.0f },
    { PLAYER_FIRST_SCRIPT + 0x12, 0.015707964f, 1.5f },
    { PLAYER_FIRST_SCRIPT + 0x13, -0.015707964f, 1.5f },
};

// Releases butterfly from the player on script, with a hitbox and a hit
// area of radius that follow it for 500 frames, the hitbox dealing damage
// up to max_damage. Its speed is the distance it flew out, along its
// angle.
static void M_Release(
    const BOMB *const bomb, BOMB_PART *const butterfly, const int32_t script,
    const float radius, const int32_t damage, const int32_t max_damage)
{
    butterfly->state = BOMB_PART_FLYING;
    Anm_StartScript(&butterfly->vms[0], script);
    butterfly->pos = bomb->player_pos;
    butterfly->trail[0] = butterfly->pos;
    butterfly->hitbox = Player_AddBombHitboxCircle(
        butterfly->pos, radius, 0.0f, damage, M_AREA_FRAMES);
    butterfly->hitbox->max_damage = max_damage;
    butterfly->hit_area = Player_AddHitAreaCircle(
        butterfly->pos, radius, 0.0f, M_AREA_FRAMES, M_NO_ITEM);
    butterfly->speed = 0.0f;
}

// Releases four flocks of butterflies in rings from the player, turning
// as they fly out, slows the player and shakes the screen for
// shake_frames from shake.
static void M_Start(
    BOMB *const bomb, const int32_t shake_frames, const int32_t shake)
{
    Bomb_SetUp(bomb, 300, 350);
    BOMB_PART *butterfly = bomb->parts;
    for (int32_t f = 0; f < M_FLOCK_COUNT; f++) {
        const M_FLOCK *const flock = &m_Flocks[f];
        for (int32_t i = 0; i < M_FLOCK_SIZE; i++, butterfly++) {
            M_Release(bomb, butterfly, flock->script, 24.0f, 50, 800);
            butterfly->angle = (float)i * MATH_PI / 8.0f - MATH_PI;
            butterfly->acceleration.x = flock->turn;
            butterfly->speed_step = flock->speed_step;
        }
    }
    bomb->speed_scale = M_SPEED_SCALE;
    bomb->parts[0].effect =
        EffectPool_Spawn(EFFECT_SPARK, bomb->player_pos, 1, 0xffffffffu);
    Sound_PlayEffect(SOUND_EFFECT_POWER_0);
    ScreenEffect_Shake(shake_frames, shake, 0);
}

static void M_End(BOMB_PART *const butterfly)
{
    butterfly->state = BOMB_PART_FREE;
    butterfly->hitbox->active = false;
    butterfly->hit_area->active = false;
}

// Moves each butterfly out from where it started by acceleration.x and
// speed_step, its areas following it, until it is 500 out or its script
// ends.
static void M_Fly(BOMB *const bomb)
{
    for (int32_t i = 0; i < BOMB_PART_COUNT; i++) {
        BOMB_PART *const butterfly = &bomb->parts[i];
        if (butterfly->state == BOMB_PART_FREE) {
            continue;
        }
        const VEC3 old = butterfly->pos;
        butterfly->speed += butterfly->speed_step;
        butterfly->angle =
            Angle_AddNormalize(butterfly->angle, butterfly->acceleration.x);
        X87_SinCosScale(
            butterfly->angle, butterfly->speed, &butterfly->pos.x,
            &butterfly->pos.y);
        butterfly->pos = Vec3_Add(butterfly->pos, butterfly->trail[0]);
        butterfly->velocity = Vec3_Sub(butterfly->pos, old);
        if (butterfly->speed >= M_GONE_RADIUS) {
            M_End(butterfly);
            continue;
        }
        butterfly->hitbox->x = butterfly->pos.x;
        butterfly->hitbox->y = butterfly->pos.y;
        butterfly->hit_area->x = butterfly->pos.x;
        butterfly->hit_area->y = butterfly->pos.y;
        if (Anm_Step(&butterfly->vms[0])) {
            M_End(butterfly);
        }
    }
}

// Releases up to 16 large butterflies into free parts, each at the angle
// of its part's index from a random turn, flying out 8 faster each frame.
static void M_Swarm(BOMB *const bomb)
{
    const float base = Random_F32SignedInRange(MATH_PI);
    int32_t count = 0;
    for (int32_t i = 0; i < BOMB_PART_COUNT && count < M_FLOCK_SIZE; i++) {
        BOMB_PART *const butterfly = &bomb->parts[i];
        if (butterfly->state != BOMB_PART_FREE) {
            continue;
        }
        M_Release(bomb, butterfly, M_SWARM_SCRIPT, 64.0f, 100, 1200);
        butterfly->angle = Angle_AddNormalize((float)i * MATH_PI / 8.0f, base);
        butterfly->speed_step = 8.0f;
        count++;
    }
    Sound_PlayEffectAt(SOUND_EFFECT_SHOT_0_ALT, bomb->player_pos.x);
    ScreenEffect_Shake(30, 8, 0);
    ScreenEffect_Flash(8, 1, 0xe0f0f0f0u);
}

// Tints the stage and draws the first count butterflies, each turned the
// way it flies.
static void M_Draw(
    BOMB *const bomb, const int32_t count, const uint32_t tint,
    const ANM_DRAW *const draw)
{
    Bomb_Tint(bomb, tint);
    for (int32_t i = 0; i < count; i++) {
        BOMB_PART *const butterfly = &bomb->parts[i];
        if (butterfly->state == BOMB_PART_FREE) {
            continue;
        }
        ANM_VM *const vm = &butterfly->vms[0];
        Bomb_Turn(vm, X87_Atan2(butterfly->velocity.y, butterfly->velocity.x));
        vm->pos = butterfly->pos;
        vm->pos.x += g_Playfield->area.x;
        vm->pos.y += g_Playfield->area.y;
        vm->pos.z = 0.0f;
        Anm_Draw(vm, draw);
    }
}

static void M_UpdateBomb(BOMB *const bomb)
{
    if (Bomb_IsStarting(bomb)) {
        M_Start(bomb, 120, 12);
    }
    M_Fly(bomb);
}

static void M_DrawBomb(BOMB *const bomb, const ANM_DRAW *const draw)
{
    M_Draw(bomb, M_DRAWN_BOMB_COUNT, 0x80404040u, draw);
}

// Is the bomb, with a swarm of large butterflies every 20 frames from
// frame 60 to 200.
static void M_UpdateLastWord(BOMB *const bomb)
{
    if (Bomb_IsStarting(bomb)) {
        M_Start(bomb, 60, 16);
    }
    const int32_t frame = bomb->timer.current;
    if (frame >= M_SWARM_START && frame < M_SWARM_END
        && Bomb_HasTickedEvery(bomb, M_SWARM_INTERVAL)) {
        M_Swarm(bomb);
    }
    M_Fly(bomb);
}

static void M_DrawLastWord(BOMB *const bomb, const ANM_DRAW *const draw)
{
    M_Draw(bomb, BOMB_PART_COUNT, 0x80802020u, draw);
}

const BOMB_STRATEGY g_BombYuyuko = {
    .bomb = {
        .update = M_UpdateBomb,
        .draw = M_DrawBomb,
        .name = STRING_BOMB_YUYUKO,
    },
    .last_word = {
        .update = M_UpdateLastWord,
        .draw = M_DrawLastWord,
        .name = STRING_BOMB_YUYUKO_LAST_WORD,
        .banner_sprite = 1,
    },
    .face = 1,
};
