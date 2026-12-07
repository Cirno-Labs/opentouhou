#include "th03/audio.h"
#include "th03/collision.h"
#include "th03/extra.h"

#include "pc98/zun/random.h"

static void M_Outline(
    const CLIP *const clip, int16_t left, int16_t right, int16_t top,
    int16_t bottom, const uint8_t color)
{
    if (left > right) {
        const int16_t swap = left;
        left = right;
        right = swap;
    }
    if (top > bottom) {
        const int16_t swap = top;
        top = bottom;
        bottom = swap;
    }
    Draw_BoxFill(clip, left, top, right, top, color);
    Draw_BoxFill(clip, left, bottom, right, bottom, color);
    Draw_BoxFill(clip, left, top, left, bottom, color);
    Draw_BoxFill(clip, right, top, right, bottom, color);
}

static bool M_Add(EXTRA *const e, const size_t i, EXTRA_ADD *const add)
{
    add->target.x = Random_RingU16() % 4608;
    add->target.y = Random_RingU16() % 4096 + 1536;
    Extra_FlyInit(e, add->center, add->target, add->owner, 70, add->frame);
    e->radius = 0;
    e->duration = 96;
    return true;
}

static void M_AddSpecial(
    EXTRA *const e, const uint8_t owner, const uint8_t angle,
    const uint8_t mode)
{
    e->state = 3;
    e->player = owner ^ 1;
    e->radius = 0;
    e->duration = 32;
}

static void M_Update(
    EXTRA *const e, const size_t i, const uint8_t owner,
    const EXTRA_INPUT *const input)
{
    const uint8_t other = owner ^ 1;
    if (e->state == 1) {
        if (e->frame <= 8) {
            e->radius = Math16_Wrap(e->radius + 6);
        } else if (e->frame >= e->duration && e->frame < e->duration + 8) {
            e->radius = Math16_Wrap(e->radius - 6);
        } else if (e->frame >= e->duration + 8) {
            e->state = 0;
        }
        const int16_t radius = Math16_Wrap(e->radius * 8);
        Extra_Hit(other, e->center, (MATH16_VECTOR) { radius, 64 }, input);
        Extra_Hit(other, e->center, (MATH16_VECTOR) { 64, radius }, input);
        Collision_MarkRectangle(other, e->center, e->radius, 8);
        Collision_MarkRectangle(
            other,
            (MATH16_VECTOR) {
                e->center.x,
                Math16_Wrap(e->center.y + e->radius * 4),
            },
            8, e->radius / 4 + e->radius);
    } else if (e->state == 2) {
        if (Extra_FlyUpdate(e, owner)) {
            return;
        }
    } else if (e->state <= 40) {
        e->state++;
    } else {
        e->radius = 16;
        e->frame = 0;
        e->state = 1;
        Audio_PlayEffect(AUDIO_EFFECT_BURST);
    }
    e->frame++;
}

static void M_Draw(
    const EXTRA_DRAW *const draw, const EXTRA *const e, const size_t i,
    const MATH16_VECTOR p)
{
    const uint8_t other = draw->other;
    const PI_IMAGE *const extra = draw->extra;
    const CLIP *const sprite_clip = &draw->clip;
    const CLIP clip = { other * 320 + 16, 8, other * 320 + 303, 191 };
    const int16_t mid = p.y / 2;
    if (e->frame <= 16) {
        const int16_t extent = e->frame;
        const int16_t half = extent / 2;
        M_Outline(
            &clip, p.x + extent - 32, p.x + 32 - extent, mid + half - 40,
            mid + 52 - half, 6);
        M_Outline(
            &clip, p.x + extent - 80, p.x + 80 - extent, mid + half - 16,
            mid + 16 - half, 6);
    } else {
        const uint8_t raw = e->duration - 8 - e->frame;
        const int16_t extent = raw < 128 ? raw : raw - 256;
        const int16_t half = extent / 2;
        const uint8_t color = extent > 16 ? 5 : 6;
        M_Outline(
            &clip, p.x + extent - 16, p.x + 16 - extent, mid + half - 32,
            mid + 44 - half, color);
        M_Outline(
            &clip, p.x + extent - 64, p.x + 64 - extent, mid + half - 8,
            mid + 8 - half, color);
    }
    const int16_t left = p.x - 16;
    Extra_Sprite(extra, 0, 0, 32, 8, left, p.y - e->radius, sprite_clip);
    for (int16_t y = p.y - e->radius + 16; y < p.y - 16; y += 16) {
        Extra_Sprite(extra, 16, 32, 32, 8, left, y, sprite_clip);
    }
    const int16_t bottom = e->radius / 2 + e->radius + p.y - 16;
    Extra_Sprite(extra, 0, 16, 32, 8, left, bottom, sprite_clip);
    for (int16_t y = bottom - 16; y > p.y; y -= 16) {
        Extra_Sprite(extra, 16, 32, 32, 8, left, y, sprite_clip);
    }
    const int16_t top = p.y - 16;
    const int16_t first = left - e->radius + 16;
    const int16_t last = e->radius + left;
    Extra_Sprite(extra, 0, 0, 16, 16, first, top, sprite_clip);
    for (int16_t x = first + 16; x < left; x += 16) {
        Extra_Sprite(extra, 0, 32, 16, 16, x, top, sprite_clip);
    }
    Extra_Sprite(extra, 16, 0, 16, 16, last, top, sprite_clip);
    for (int16_t x = last - 16; x > left + 16; x -= 16) {
        Extra_Sprite(extra, 0, 32, 16, 16, x, top, sprite_clip);
    }
    if (e->radius > 24) {
        Extra_Sprite(extra, 32, 0, 32, 16, left, top, sprite_clip);
    }
}

const EXTRA_STRATEGY g_ExtraYumemi = {
    .count = 16,
    .add_count = 8,
    .step = 1,
    .special_first = 8,
    .add = M_Add,
    .add_special = M_AddSpecial,
    .update = M_Update,
    .draw = M_Draw,
};
