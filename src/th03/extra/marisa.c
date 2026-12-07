#include "th03/audio.h"
#include "th03/collision.h"
#include "th03/effect_pool.h"
#include "th03/extra.h"

#include "pc98/zun/random.h"

static bool M_Add(EXTRA *const e, const size_t i, EXTRA_ADD *const add)
{
    add->target.x = Random_RingU16() % 4608;
    add->target.y = 5888;
    Extra_FlyInit(e, add->center, add->target, add->owner, 110, add->frame);
    return true;
}

static void M_AddSpecial(
    EXTRA *const e, const uint8_t owner, const uint8_t angle,
    const uint8_t mode)
{
    e->state = 3;
    e->player = owner ^ 1;
}

static void M_Update(
    EXTRA *const e, const size_t i, const uint8_t owner,
    const EXTRA_INPUT *const input)
{
    const uint8_t other = owner ^ 1;
    if (e->state == 1) {
        if (e->frame < 48) {
            e->center.y = Math16_Wrap(e->center.y - 256);
            if (e->center.y < -256) {
                e->frame = 48;
                e->center.y = -256;
            }
        } else if (e->frame >= 120) {
            e->state = 0;
            return;
        }
        const int16_t bottom = e->center.y < 0 ? 0 : e->center.y;
        const int16_t height = 5888 - bottom;
        if (e->frame < 100) {
            Collision_MarkRectangle(
                other,
                (MATH16_VECTOR) {
                    e->center.x,
                    Math16_Wrap(bottom + height / 2),
                },
                2, height / 32);
        }
    } else if (e->state == 2) {
        if (Extra_FlyUpdate(e, owner)) {
            e->center.y = 5888;
            return;
        }
    } else if (e->state <= 28) {
        e->state++;
        if (e->state == 12) {
            EffectPool_AddConvergence(
                e->player, (MATH16_VECTOR) { e->center.x, 6176 },
                input->frame.foreground_shift[e->player]);
        }
    } else {
        e->frame = 0;
        e->state = 1;
        Audio_PlayEffect(AUDIO_EFFECT_LASER);
    }
    e->frame++;
}

static void M_Draw(
    const EXTRA_DRAW *const draw, const EXTRA *const e, const size_t i,
    const MATH16_VECTOR p)
{
    const CLIP *const clip = &draw->clip;
    const PI_IMAGE *const normal = draw->normal;
    uint8_t cel = 0;
    if (e->frame < 48) {
        Extra_Sprite(normal, 208, 0, 16, 8, p.x - 8, p.y - 8, clip);
        cel = 1;
    } else if (e->frame < 96) {
        cel = 1;
    } else if (e->frame < 102) {
        cel = 2;
    } else if (e->frame < 108) {
        cel = 3;
    } else if (e->frame < 114) {
        cel = 4;
    } else {
        cel = 5;
    }
    for (int16_t y = p.y + 8; y < 400; y += 16) {
        Extra_Sprite(normal, 208 + cel * 16, 0, 16, 8, p.x - 8, y, clip);
    }
}

const EXTRA_STRATEGY g_ExtraMarisa = {
    .count = 14,
    .add_count = 14,
    .step = 1,
    .appear_by_state = true,
    .add = M_Add,
    .add_special = M_AddSpecial,
    .update = M_Update,
    .draw = M_Draw,
};
