#include "th03/audio.h"
#include "th03/bullet_pool.h"
#include "th03/collision.h"
#include "th03/effect_pool.h"
#include "th03/extra.h"
#include "th03/player.h"

#include "pc98/zun/random.h"

static void M_Ring(
    const uint8_t owner, const uint8_t count, const int8_t delta,
    const EXTRA_INPUT *const input)
{
    const EXTRA_PATTERN pattern = input->pattern;
    BulletPool_SetType(pattern.type);
    BulletPool_SetCount(pattern.count);
    uint8_t speed = 16;
    // Add retains its changes to the shared angle.
    for (uint8_t i = 0; i < count; i++) {
        BulletPool_SetSpeed(speed);
        Extra_AddBullets(owner, input);
        speed += 2;
        BulletPool_AdvanceAngle(delta);
    }
    BulletPool_SetSpeed(speed);
}

static void M_UpdateAll(
    EXTRA slots[16], const uint8_t owner, const EXTRA_INPUT *const input)
{
    const uint8_t other = owner ^ 1;
    for (size_t i = 0; i < 10; i++) {
        EXTRA *const e = &slots[i];
        if (e->state == 0) {
            continue;
        }
        if (e->state == 1) {
            if (e->center.y >= e->duration) {
                if (e->angle == 4 || e->angle == 8 || e->angle == 12
                    || e->angle == 16) {
                    Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
                    EffectPool_AddExplosion(
                        other, e->center, input->frame.foreground_shift[other]);
                }
                if ((e->angle == 4 && e->mode != 0) || e->angle == 16) {
                    BulletPool_SetSpeed(e->angle == 4 ? 28 : 24);
                    BulletPool_SetAngle((uint8_t)Random_RingU16());
                    BulletPool_SetPattern(BULLET_RING);
                    BulletPool_SetOrigin(other, e->center);
                    if (e->mode != 0) {
                        const bool reverse = input->pattern.reverse;
                        const int8_t delta = e->angle == 4
                            ? (reverse ? -12 : 12)
                            : (reverse ? 7 : -7);
                        M_Ring(owner, e->angle == 4 ? 4 : 10, delta, input);
                    } else {
                        BulletPool_SetType(BULLET_STANDARD);
                        BulletPool_SetCount(10);
                        Extra_AddBullets(owner, input);
                    }
                }
                if (e->angle == 16) {
                    e->state = 0;
                }
                e->angle++;
            } else {
                e->center.y = Math16_Wrap(e->center.y + e->radius);
                Extra_Hit(
                    other, e->center, (MATH16_VECTOR) { 256, 256 }, input);
                Collision_MarkRectangle(other, e->center, 6, 6);
            }
        } else if (e->state == 2) {
            Extra_FlyUpdate(e, owner);
        } else if (e->state <= 28) {
            e->state++;
        } else {
            e->frame = 0;
            e->state = 1;
        }
        e->frame++;
    }
}

static bool M_Add(EXTRA *const e, const size_t i, EXTRA_ADD *const add)
{
    add->target.x = Random_RingU16() % 4608;
    add->target.y = Random_RingU16() % 1024;
    Extra_FlyInit(e, add->center, add->target, add->owner, 90, add->frame);
    e->duration = (Random_RingU16() & 4095) + 1536;
    e->radius = (Random_RingU16() & 31) + 16;
    e->angle = 0;
    e->mode = 0;
    return true;
}

static void M_Draw(
    const EXTRA_DRAW *const draw, const EXTRA *const e, const size_t i,
    const MATH16_VECTOR p)
{
    const PI_IMAGE *const extra = draw->extra;
    const CLIP screen = { 0, 0, 639, 399 };
    const bool near = Math16_Wrap(e->duration - e->center.y) <= 1536;
    const uint8_t y = near && e->frame % 4 < 2 ? 64 : 0;
    if (e->mode == 0) {
        Extra_Sprite(extra, 16, y + 16, 32, 16, p.x - 16, p.y - 16, &screen);
    } else {
        Extra_Sprite(extra, 0, y, 64, 32, p.x - 32, p.y - 32, &screen);
    }
}

// Takes slot 8, or slot 9 whether or not it is busy, and flies from the
// player.
static void M_AddSpecialAll(
    EXTRA slots[16], const uint8_t owner, const MATH16_VECTOR center,
    const PLAYFIELD_FRAME *const frame)
{
    EXTRA *const e = &slots[slots[8].state != 0 ? 9 : 8];
    Extra_FlyInit(e, Player_GetCenter(owner), center, owner, 120, frame);
    e->duration = 3072;
    e->radius = 32;
    e->angle = 0;
    e->mode = 1;
}

const EXTRA_STRATEGY g_ExtraKotohime = {
    .count = 10,
    .add_count = 8,
    .step = 1,
    .add = M_Add,
    .add_special_all = M_AddSpecialAll,
    .update_all = M_UpdateAll,
    .draw = M_Draw,
};
