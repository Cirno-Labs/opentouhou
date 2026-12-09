#include "th03/extra.h"

#include "pc98/zun/random.h"

static bool M_Add(EXTRA *const e, const size_t i, EXTRA_ADD *const add)
{
    add->target.x = Random_RingU16() % 4608;
    add->target.y = Random_RingU16() & 2047;
    Extra_FlyInit(e, add->center, add->target, add->owner, 90, add->frame);
    return true;
}

static void M_AddSpecial(
    EXTRA *const e, const uint8_t owner, const uint8_t angle,
    const uint8_t mode)
{
    e->state = 1;
    e->player = owner ^ 1;
    e->velocity = Math16_ToVector(80, angle);
}

static void M_Update(
    EXTRA *const e, const size_t i, const uint8_t owner,
    const EXTRA_INPUT *const input)
{
    const uint8_t other = owner ^ 1;
    if (e->state == 1) {
        e->center.x = Math16_Wrap(e->center.x + e->velocity.x);
        if (e->center.x <= 0 || e->center.x >= 4608) {
            e->velocity.x = Math16_Wrap(-e->velocity.x);
            e->center.x = Math16_Wrap(e->center.x + e->velocity.x);
        }
        e->center.y = Math16_Wrap(e->center.y + e->velocity.y);
        if (e->center.y < -384) {
            e->velocity.y = Math16_Wrap(-e->velocity.y);
            e->center.y = -384;
        }
        if (e->center.y >= 5888) {
            e->state = 0;
            return;
        }
        e->velocity.y = Math16_Wrap(e->velocity.y + 1);
        Extra_Hit(other, e->center, (MATH16_VECTOR) { 256, 256 }, input);
        Extra_Clover(other, e->center);
    } else if (e->state == 2) {
        if (Extra_FlyUpdate(e, owner)) {
            uint8_t angle = Random_RingU16() & 31;
            angle += (Random_RingU16() & 1) * 96 + 128;
            e->velocity = Math16_ToVector(input->frame.speed / 8 + 50, angle);
        }
    } else if (e->state <= 20) {
        e->state++;
    } else {
        e->state = 1;
    }
}

static void M_Draw(
    const EXTRA_DRAW *const draw, const EXTRA *const e, const size_t i,
    const MATH16_VECTOR p)
{
    const CLIP *const clip = &draw->clip;
    const PI_IMAGE *const extra = draw->extra;
    const uint8_t phase = e->frame / 4;
    const uint8_t cel = (phase & 3) == 0 //
        ? 0
        : (phase & 3) == 1 //
            ? 1
            : 2 + (phase & 1);
    Extra_Sprite(
        extra, (cel & 1) * 48, (cel / 2) * 48, 48, 24, p.x - 24, p.y - 24,
        clip);
}

const EXTRA_STRATEGY g_ExtraReimu = {
    .count = 8,
    .add_count = 8,
    .step = 1,
    .appear_by_state = true,
    .age_on_draw = true,
    .add = M_Add,
    .add_special = M_AddSpecial,
    .update = M_Update,
    .draw = M_Draw,
};
