#include "th03/bullet_pool.h"
#include "th03/extra.h"

#include "pc98/zun/random.h"

static bool M_Add(EXTRA *const e, const size_t i, EXTRA_ADD *const add)
{
    add->target.y = Random_RingU16() % 2048;
    Extra_FlyInit(e, add->center, add->target, add->owner, 90, add->frame);
    e->angle = (Random_RingU16() & 31) - 15 + (add->target.x >= 2304 ? 128 : 0);
    return true;
}

static void M_AddSpecial(
    EXTRA *const e, const uint8_t owner, const uint8_t angle,
    const uint8_t mode)
{
    e->state = 1;
    e->angle = angle;
    e->speed = 8;
}

static void M_Update(
    EXTRA *const e, const size_t i, const uint8_t owner,
    const EXTRA_INPUT *const input)
{
    const uint8_t other = owner ^ 1;
    if (e->state == 1) {
        Extra_Advance(&e->center, Math16_ToVector(e->speed, e->angle));
        e->speed++;
        if (e->frame % 16 == 0) {
            BulletPool_SetType(BULLET_ACCELERATING_CUSTOM);
            BulletPool_SetAngle(64);
            BulletPool_SetPattern(BULLET_SINGLE);
            BulletPool_SetGravity();
            BulletPool_SetImage(owner, BULLET_IMAGE_FALLING);
            BulletPool_SetSpeed(16);
            BulletPool_SetOrigin(other, e->center);
            Extra_AddBullets(owner, input);
        }
        if (Extra_Outside(e->center, 384)) {
            e->state = 0;
            return;
        }
    } else if (e->state == 2) {
        Extra_FlyUpdate(e, owner);
    } else if (e->state <= 28) {
        e->state++;
    } else {
        e->frame = 0;
        e->state = 1;
        e->speed = 8;
    }
    e->frame++;
}

static void M_Draw(
    const EXTRA_DRAW *const draw, const EXTRA *const e, const size_t i,
    const MATH16_VECTOR p)
{
    const CLIP *const clip = &draw->clip;
    const PI_IMAGE *const extra = draw->extra;
    Extra_Sprite(
        extra, 32, e->frame / 4 % 4 * 32, 32, 16, p.x - 16, p.y - 16, clip);
}

static void M_Prepare(EXTRA_ADD *const add)
{
    add->target.x = Random_RingU16() % 4608;
}

const EXTRA_STRATEGY g_ExtraKana = {
    .count = 8,
    .add_count = 8,
    .step = 1,
    .prepare = M_Prepare,
    .add = M_Add,
    .add_special = M_AddSpecial,
    .update = M_Update,
    .draw = M_Draw,
};
