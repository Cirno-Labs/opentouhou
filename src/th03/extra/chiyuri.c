#include "th03/audio.h"
#include "th03/collision.h"
#include "th03/effect_pool.h"
#include "th03/extra.h"

#include "pc98/zun/random.h"

static void M_UpdateAll(
    EXTRA slots[16], const uint8_t owner, const EXTRA_INPUT *const input)
{
    const uint8_t other = owner ^ 1;
    for (size_t i = 0; i < 16; i += 2) {
        EXTRA *const a = &slots[i];
        EXTRA *const b = &slots[i + 1];
        if (a->state == 0) {
            continue;
        }
        if (a->state == 1) {
            a->frame++;
            if (a->frame == 4) {
                EffectPool_AddConvergence(
                    a->player, (MATH16_VECTOR) { a->center.x, 0 },
                    input->frame.foreground_shift[a->player]);
                EffectPool_AddConvergence(
                    b->player, (MATH16_VECTOR) { b->center.x, 5888 },
                    input->frame.foreground_shift[b->player]);
            } else if (a->frame == 16) {
                Audio_PlayEffect(AUDIO_EFFECT_LASER);
            } else if (a->frame > 40 && a->frame < 112) {
                Collision_MarkSlope(other, a->center.x, b->center.x, 2);
            } else if (a->frame > 136) {
                a->state = b->state = 0;
            }
            continue;
        }
        bool arrived = false;
        if (a->state == 2) {
            if (Extra_FlyUpdate(a, owner)) {
                a->center.y = 0;
            }
        } else if (a->state <= 28) {
            a->state++;
        } else {
            a->frame = 0;
            arrived = true;
        }
        a->frame++;
        if (b->state == 2) {
            if (Extra_FlyUpdate(b, owner)) {
                b->center.y = 5888;
            }
        } else if (b->state <= 28) {
            b->state++;
        } else {
            b->frame = 0;
            if (arrived) {
                a->state = 1;
                a->frame++;
                continue;
            }
        }
        b->frame++;
    }
}

// One attack takes two slots: e for its top end and e[1] for its bottom.
static bool M_Add(EXTRA *const e, const size_t i, EXTRA_ADD *const add)
{
    add->target.x = Random_RingU16() % 4416 + 96;
    add->target.y = 0;
    Extra_FlyInit(e, add->center, add->target, add->owner, 80, add->frame);
    add->target.x = Random_RingU16() % 4416 + 96;
    add->target.y = 6016;
    Extra_FlyInit(&e[1], add->center, add->target, add->owner, 80, add->frame);
    return true;
}

static void M_Draw(
    const EXTRA_DRAW *const draw, const EXTRA *const e, const size_t i,
    const MATH16_VECTOR p)
{
    const int16_t *const foreground_shift = draw->foreground_shift;
    const MATH16_VECTOR b = Extra_Position(&e[1], foreground_shift);
    const CLIP screen = { 0, 0, 639, 199 };
    if (e->frame >= 40 && e->frame < 112) {
        Draw_Trapezoid(&screen, 8, p.x - 6, p.x + 6, 192, b.x - 6, b.x + 6, 9);
        Draw_Trapezoid(&screen, 8, p.x - 3, p.x + 3, 192, b.x - 3, b.x + 3, 10);
        Draw_Trapezoid(&screen, 8, p.x - 1, p.x + 1, 192, b.x - 1, b.x + 1, 15);
    } else if (e->frame < 136) {
        if (e->frame >= 16) {
            const int16_t radius =
                (e->frame < 40 ? e->frame - 16 : 136 - e->frame) / 4;
            Draw_Trapezoid(
                &screen, 8, p.x - radius, p.x + radius, 192, b.x - radius,
                b.x + radius, 9);
            Draw_Trapezoid(
                &screen, 8, p.x - radius / 2, p.x + radius / 2, 192,
                b.x - radius / 2, b.x + radius / 2, 10);
        }
        Draw_Line(
            &screen, (MATH16_VECTOR) { p.x, 8 }, (MATH16_VECTOR) { b.x, 192 },
            15);
    }
}

const EXTRA_STRATEGY g_ExtraChiyuri = {
    .count = 16,
    .add_count = 16,
    .step = 2,
    .add = M_Add,
    .update_all = M_UpdateAll,
    .draw = M_Draw,
};
