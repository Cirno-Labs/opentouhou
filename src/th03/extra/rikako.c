#include "th03/extra.h"
#include "th03/player.h"

#include "pc98/zun/random.h"

static bool M_Add(EXTRA *const e, const size_t i, EXTRA_ADD *const add)
{
    add->target.x = Random_RingU16() % 4608;
    add->target.y = 256;
    Extra_FlyInit(e, add->center, add->target, add->owner, 100, add->frame);
    e->homing_disabled = (Random_RingU16() & 1) != 0;
    e->angle = 64;
    e->speed = (Random_RingU16() & 15) + 32;
    return true;
}

static void M_AddSpecial(
    EXTRA *const e, const uint8_t owner, const uint8_t angle,
    const uint8_t mode)
{
    e->state = 1;
    e->homing_disabled = true;
    e->frame = 64;
    e->angle = angle;
    e->speed = 32;
    e->player = owner ^ 1;
}

static void M_Update(
    EXTRA *const e, const size_t i, const uint8_t owner,
    const EXTRA_INPUT *const input)
{
    const uint8_t other = owner ^ 1;
    if (e->state == 1) {
        Extra_Advance(&e->center, Math16_ToVector(e->speed, e->angle));
        if (!e->homing_disabled && e->frame >= 64 && e->frame <= 80) {
            const MATH16_VECTOR target = Player_GetCenter(other);
            const uint8_t angle = Math16_AngleAbs32(
                Math16_Wrap(target.y - e->center.y),
                Math16_Wrap(target.x - e->center.x));
            e->speed++;
            const uint8_t raw = angle - e->angle;
            const int16_t delta = raw < 128 ? raw : raw - 256;
            e->angle += delta / 8;
        }
        if (Extra_Outside(e->center, 512)) {
            e->state = 0;
            return;
        }
        Extra_Hit(other, e->center, (MATH16_VECTOR) { 256, 256 }, input);
        Extra_Clover(other, e->center);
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

static void M_Draw(
    const EXTRA_DRAW *const draw, const EXTRA *const e, const size_t i,
    const MATH16_VECTOR p)
{
    const CLIP *const clip = &draw->clip;
    const PI_IMAGE *const extra = draw->extra;
    Extra_Sprite(
        extra, 0, (e->frame & 1) != 0 ? 80 : 32, 48, 24, p.x - 24, p.y - 24,
        clip);
}

const EXTRA_STRATEGY g_ExtraRikako = {
    .count = 14,
    .add_count = 8,
    .step = 1,
    .add = M_Add,
    .add_special = M_AddSpecial,
    .update = M_Update,
    .draw = M_Draw,
};
