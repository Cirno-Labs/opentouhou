#include "th03/audio.h"
#include "th03/collision.h"
#include "th03/extra.h"

#include "pc98/zun/random.h"

#include <string.h>

static MATH16_VECTOR m_History[2][12][7];

static void M_Init(void)
{
    memset(m_History, 0, sizeof(m_History));
}

static bool M_Add(EXTRA *const e, const size_t i, EXTRA_ADD *const add)
{
    Extra_FlyInit(e, add->center, add->target, add->owner, 70, add->frame);
    e->radius = 0;
    e->mode = add->spin;
    e->angle = add->angle + add->added * 128;
    if (add->added++ != 0) {
        return true;
    }
    return false;
}

static void M_AddSpecial(
    EXTRA *const e, const uint8_t owner, const uint8_t angle,
    const uint8_t mode)
{
    e->state = 1;
    e->radius = 0;
    e->mode = mode;
    e->angle = angle;
    e->player = owner ^ 1;
}

static void M_Update(
    EXTRA *const e, const size_t i, const uint8_t owner,
    const EXTRA_INPUT *const input)
{
    const uint8_t other = owner ^ 1;
    MATH16_VECTOR *const history = m_History[owner][i];
    if (e->state == 1) {
        memmove(history + 1, history, 6 * sizeof(*history));
        if (e->radius <= 3328) {
            const MATH16_VECTOR v = Math16_ToVector(e->radius, e->angle);
            history[0] = (MATH16_VECTOR) {
                Math16_Wrap(e->center.x + v.x),
                Math16_Wrap(e->center.y + v.y),
            };
            e->velocity = (MATH16_VECTOR) {
                Math16_Wrap(history[0].x - history[1].x),
                Math16_Wrap(history[0].y - history[1].y),
            };
            e->radius = Math16_Wrap(e->radius + 24);
            e->angle += e->mode;
        } else {
            if (Extra_Outside(history[0], 384)
                && Extra_Outside(history[6], 384)) {
                e->state = 0;
                return;
            }
            Extra_Advance(&history[0], e->velocity);
        }
        Extra_Hit(other, history[0], (MATH16_VECTOR) { 256, 256 }, input);
        Collision_MarkRectangle(other, history[0], 6, 6);
    } else if (e->state == 2) {
        if (Extra_FlyUpdate(e, owner)) {
            for (size_t j = 0; j < 7; j++) {
                history[j] = e->center;
            }
        }
    } else if (e->state <= 28) {
        e->state++;
    } else {
        e->frame = 0;
        e->state = 1;
        Audio_PlayEffect(AUDIO_EFFECT_ATTACK_RELEASE);
    }
    e->frame++;
}

static void M_Draw(
    const EXTRA_DRAW *const draw, const EXTRA *const e, const size_t i,
    const MATH16_VECTOR p)
{
    const uint8_t owner = draw->owner;
    const PI_IMAGE *const extra = draw->extra;
    const int16_t *const foreground_shift = draw->foreground_shift;
    for (int16_t j = 6; j >= 0; j -= 2) {
        const MATH16_VECTOR point = m_History[owner][i][j];
        const int16_t x = Extra_ScreenX(point.x, e->player, foreground_shift);
        const int16_t y = Math16_ToPixel(point.y);
        const CLIP trail_clip = {
            e->player * 320,
            0,
            e->player * 320 + 319,
            399,
        };
        Extra_Sprite(extra, j * 16, 0, 32, 16, x - 16, y, &trail_clip);
    }
}

static void M_Prepare(EXTRA_ADD *const add)
{
    add->target.x = Random_RingU16() % 3200 + 704;
    add->target.y = Random_RingU16() % 3200 + 1280;
    add->spin = (Random_RingU16() & 1) != 0 ? 1 : 255;
    add->angle = (uint8_t)Random_RingU16();
}

const EXTRA_STRATEGY g_ExtraEllen = {
    .count = 12,
    .add_count = 12,
    .step = 1,
    .appear_by_state = true,
    .init = M_Init,
    .prepare = M_Prepare,
    .add = M_Add,
    .add_special = M_AddSpecial,
    .update = M_Update,
    .draw = M_Draw,
};
