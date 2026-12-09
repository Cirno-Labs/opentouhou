#include "th03/audio.h"
#include "th03/collision.h"
#include "th03/extra.h"

#include "pc98/zun/random.h"

static bool M_Add(EXTRA *const e, const size_t i, EXTRA_ADD *const add)
{
    add->target.x = Random_RingU16() % 4608;
    add->target.y = Random_RingU16() % 4608;
    Extra_FlyInit(e, add->center, add->target, add->owner, 90, add->frame);
    e->duration = 0;
    e->frame = 3;
    return true;
}

static void M_Update(
    EXTRA *const e, const size_t i, const uint8_t owner,
    const EXTRA_INPUT *const input)
{
    const uint8_t other = owner ^ 1;
    if (e->state == 1) {
        MATH16_VECTOR next = e->center;
        Extra_Advance(&next, e->velocity);
        if (next.x <= 0 || next.x >= 4608) {
            if (e->frame == 0) {
                e->state = 0;
                return;
            }
            e->frame--;
            e->velocity.x = Math16_Wrap(-e->velocity.x);
            e->angle = Math16_AngleAbs32(e->velocity.y, e->velocity.x);
        } else if (next.y <= 0 || next.y >= 5888) {
            if (e->frame == 0) {
                e->state = 0;
                return;
            }
            e->frame--;
            e->velocity.y = Math16_Wrap(-e->velocity.y);
            e->angle = Math16_AngleAbs32(e->velocity.y, e->velocity.x);
        } else {
            e->center = next;
        }
        if (e->duration >= 16) {
            if (e->duration < 32) {
                e->speed += (uint16_t)e->duration % 2;
            } else if (e->duration < 80) {
                e->speed++;
            }
        }
        if (e->duration < 80) {
            e->velocity = Math16_ToVector(e->speed, e->angle);
        }
        if (Extra_Hit(other, next, (MATH16_VECTOR) { 256, 256 }, input) != 0) {
            e->velocity.y = Math16_Wrap(e->velocity.y - 8);
        }
        Collision_MarkRectangle(other, next, 8, 8);
    } else if (e->state == 2) {
        if (Extra_FlyUpdate(e, owner)) {
            e->angle = (uint8_t)Random_RingU16();
            e->speed = 0;
            e->velocity = (MATH16_VECTOR) { 0, 0 };
            return;
        }
    } else if (e->state <= 28) {
        e->state++;
    } else {
        e->duration = 0;
        e->state = 1;
        Audio_PlayEffect(AUDIO_EFFECT_ATTACK_RELEASE);
    }
    e->duration = Math16_Wrap(e->duration + 1);
}

static void M_Draw(
    const EXTRA_DRAW *const draw, const EXTRA *const e, const size_t i,
    const MATH16_VECTOR p)
{
    const CLIP *const clip = &draw->clip;
    const PI_IMAGE *const extra = draw->extra;
    const uint8_t cel = e->frame == 0 //
        ? 3
        : e->frame == 1 //
            ? 2
            : e->frame == 2 //
                ? 1
                : 0;
    Extra_Sprite(
        extra, (cel & 1) * 48, (cel / 2) * 48, 48, 24, p.x - 24, p.y - 24,
        clip);
}

const EXTRA_STRATEGY g_ExtraMima = {
    .count = 6,
    .add_count = 6,
    .step = 1,
    .appear_by_state = true,
    .fade_by_duration = true,
    .add = M_Add,
    .update = M_Update,
    .draw = M_Draw,
};
