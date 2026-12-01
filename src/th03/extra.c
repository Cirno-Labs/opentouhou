#include "th03/extra.h"

#include "th03/audio.h"
#include "th03/bullets.h"
#include "th03/collision.h"
#include "th03/display/draw.h"
#include "th03/effects.h"
#include "th03/player.h"
#include "th03/session.h"

#include "core/base/assert.h"

#include <string.h>

typedef struct {
    MATH16_VECTOR center;
    MATH16_VECTOR velocity;
    int16_t target_x;
    int16_t boundary_x;
    int16_t duration;
    int16_t radius;
    uint8_t state;
    uint8_t frame;
    uint8_t player;
    uint8_t mode;
    uint8_t angle;
    uint8_t speed;
    bool homing_disabled;
} EXTRA;

typedef struct {
    EXTRA slots[2][16];
    MATH16_VECTOR ellen_history[2][12][7];
    uint8_t characters[2];
} EXTRAS;

static const uint8_t m_Counts[9] = { 8, 6, 14, 12, 10, 8, 14, 16, 16 };
static EXTRAS m_Extras;

static int16_t M_ScreenX(
    const int16_t x, const uint8_t player, const int16_t shifts[2])
{
    return Math16_Wrap(16 + player * 320 + Math16_ToPixel(x) + shifts[player]);
}

static void M_Advance(MATH16_VECTOR *const p, const MATH16_VECTOR v)
{
    p->x = Math16_Wrap(p->x + v.x);
    p->y = Math16_Wrap(p->y + v.y);
}

static bool M_Outside(const MATH16_VECTOR p, const int16_t radius)
{
    return p.x <= -radius || p.x >= 4608 + radius || p.y <= -radius
        || p.y >= 5888 + radius;
}

static void M_FlyInit(
    EXTRA *const e, const MATH16_VECTOR from, const MATH16_VECTOR target,
    const uint8_t player, const int16_t speed,
    const PLAYFIELD_FRAME *const frame)
{
    e->state = 2;
    e->frame = 0;
    e->center = from;
    e->player = player;
    e->target_x = target.x;
    const int16_t source_x = M_ScreenX(from.x, player, frame->foreground_shift);
    const int16_t target_x =
        M_ScreenX(target.x, player ^ 1, frame->foreground_shift);
    e->velocity = Math16_Aim(
        (MATH16_VECTOR) { Math16_Wrap(source_x * 16), from.y },
        (MATH16_VECTOR) { Math16_Wrap(target_x * 16), target.y },
        frame->speed / 4 + speed, 0);
    e->boundary_x = Math16_Wrap((target_x - 16 - player * 320) * 16);
}

static bool M_FlyUpdate(EXTRA *const e, const uint8_t owner)
{
    const int16_t next = Math16_Wrap(e->center.x + e->velocity.x);
    if (e->player != 0 ? e->boundary_x >= next : e->boundary_x <= next) {
        e->center.x = e->target_x;
        e->state = 3;
        e->player = owner ^ 1;
        return true;
    }
    e->center.x = next;
    e->center.y = Math16_Wrap(e->center.y + e->velocity.y);
    return false;
}

static uint8_t M_Hit(
    const uint8_t player, const MATH16_VECTOR center,
    const MATH16_VECTOR radius, RANDOM *const random,
    const EXTRA_INPUT *const input)
{
    return Player_HitAttack(
        player, center, radius, input->bombs[player], input->banner, random,
        &input->frame);
}

static void M_Clover(const uint8_t player, MATH16_VECTOR center)
{
    Collision_MarkRectangle(player, center, 8, 16);
    center.x = Math16_Wrap(center.x - 192);
    Collision_MarkRectangle(player, center, 4, 8);
    center.x = Math16_Wrap(center.x + 384);
    Collision_MarkRectangle(player, center, 4, 8);
}

static void M_AddBullets(
    const uint8_t owner, RANDOM *const random, const EXTRA_INPUT *const input)
{
    Bullets_Add(
        owner, random, input->bullet_speed, input->frame.speed,
        input->frame.foreground_shift);
}

static void M_KotohimeRing(
    const uint8_t owner, const uint8_t count, const int8_t delta,
    RANDOM *const random, const EXTRA_INPUT *const input)
{
    const EXTRA_PATTERN pattern = input->pattern;
    Bullets_SetType(pattern.type);
    Bullets_SetCount(pattern.count);
    uint8_t speed = 16;
    // Add retains its changes to the shared angle.
    for (uint8_t i = 0; i < count; i++) {
        Bullets_SetSpeed(speed);
        M_AddBullets(owner, random, input);
        speed += 2;
        Bullets_AdvanceAngle(delta);
    }
    Bullets_SetSpeed(speed);
}

static void M_KotohimeUpdate(
    const uint8_t owner, RANDOM *const random, const EXTRA_INPUT *const input)
{
    const uint8_t other = owner ^ 1;
    for (size_t i = 0; i < 10; i++) {
        EXTRA *const e = &m_Extras.slots[owner][i];
        if (e->state == 0) {
            continue;
        }
        if (e->state == 1) {
            if (e->center.y >= e->duration) {
                if (e->angle == 4 || e->angle == 8 || e->angle == 12
                    || e->angle == 16) {
                    Audio_PlayEffect(3);
                    Effects_AddExplosion(
                        other, e->center, input->frame.foreground_shift[other]);
                }
                if ((e->angle == 4 && e->mode != 0) || e->angle == 16) {
                    Bullets_SetSpeed(e->angle == 4 ? 28 : 24);
                    Bullets_SetAngle((uint8_t)Random_RingU16(random));
                    Bullets_SetPattern(BULLET_RING);
                    Bullets_SetOrigin(other, e->center);
                    if (e->mode != 0) {
                        const bool reverse = input->pattern.reverse;
                        const int8_t delta = e->angle == 4
                            ? (reverse ? -12 : 12)
                            : (reverse ? 7 : -7);
                        M_KotohimeRing(
                            owner, e->angle == 4 ? 4 : 10, delta, random,
                            input);
                    } else {
                        Bullets_SetType(BULLET_STANDARD);
                        Bullets_SetCount(10);
                        M_AddBullets(owner, random, input);
                    }
                }
                if (e->angle == 16) {
                    e->state = 0;
                }
                e->angle++;
            } else {
                e->center.y = Math16_Wrap(e->center.y + e->radius);
                M_Hit(
                    other, e->center, (MATH16_VECTOR) { 256, 256 }, random,
                    input);
                Collision_MarkRectangle(other, e->center, 6, 6);
            }
        } else if (e->state == 2) {
            M_FlyUpdate(e, owner);
        } else if (e->state <= 28) {
            e->state++;
        } else {
            e->frame = 0;
            e->state = 1;
        }
        e->frame++;
    }
}

static void M_ChiyuriUpdate(const uint8_t owner, const EXTRA_INPUT *const input)
{
    const uint8_t other = owner ^ 1;
    for (size_t i = 0; i < 16; i += 2) {
        EXTRA *const a = &m_Extras.slots[owner][i];
        EXTRA *const b = &m_Extras.slots[owner][i + 1];
        if (a->state == 0) {
            continue;
        }
        if (a->state == 1) {
            a->frame++;
            if (a->frame == 4) {
                Effects_AddConvergence(
                    a->player, (MATH16_VECTOR) { a->center.x, 0 },
                    input->frame.foreground_shift[a->player]);
                Effects_AddConvergence(
                    b->player, (MATH16_VECTOR) { b->center.x, 5888 },
                    input->frame.foreground_shift[b->player]);
            } else if (a->frame == 16) {
                Audio_PlayEffect(20);
            } else if (a->frame > 40 && a->frame < 112) {
                Collision_MarkSlope(other, a->center.x, b->center.x, 2);
            } else if (a->frame > 136) {
                a->state = b->state = 0;
            }
            continue;
        }
        bool arrived = false;
        if (a->state == 2) {
            if (M_FlyUpdate(a, owner)) {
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
            if (M_FlyUpdate(b, owner)) {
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

static void M_Sprite(
    const PI_IMAGE *const picture, const uint16_t source_x,
    const uint16_t source_y, const uint16_t width, const uint16_t height,
    const int16_t left, const int16_t top, const CLIP *const clip)
{
    ASSERT(source_x + width <= picture->width);
    ASSERT(source_y + height * 2 <= picture->height);
    const SPRITE_VIEW sprite = {
        .pixels = picture->pixels + source_y * picture->width + source_x,
        .width = width,
        .height = height,
        .stride = picture->width * 2,
    };
    Draw_BattleSprite(&sprite, clip, left, top, -1, DRAW_REPLACE, 0xffff);
}

static MATH16_VECTOR M_Position(
    const EXTRA *const e, const int16_t foreground_shift[2])
{
    return (MATH16_VECTOR) {
        M_ScreenX(e->center.x, e->player, foreground_shift),
        Math16_Wrap(Math16_ToPixel(e->center.y) + 16),
    };
}

static void M_Transition(
    const EXTRA *const e, const uint8_t character, const uint8_t appear_frame,
    const PI_IMAGE *const frame, const int16_t foreground_shift[2])
{
    const MATH16_VECTOR p = M_Position(e, foreground_shift);
    if (e->state == 2) {
        const uint8_t age =
            character == CHARACTER_MIMA ? (uint8_t)e->duration : e->frame;
        if ((age & 1) == 0) {
            M_Sprite(
                frame, (age & 7) <= 3 ? 352 : 320, 0, 32, 16, p.x - 16,
                p.y - 16, nullptr);
        }
    } else {
        M_Sprite(
            frame, 384 + (appear_frame / 4 % 3) * 48, 0, 48, 24, p.x - 24,
            p.y - 24, nullptr);
    }
}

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

static void M_YumemiDraw(
    const EXTRA *const e, const MATH16_VECTOR p, const uint8_t other,
    const PI_IMAGE *const extra, const CLIP *const sprite_clip)
{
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
    M_Sprite(extra, 0, 0, 32, 8, left, p.y - e->radius, sprite_clip);
    for (int16_t y = p.y - e->radius + 16; y < p.y - 16; y += 16) {
        M_Sprite(extra, 16, 32, 32, 8, left, y, sprite_clip);
    }
    const int16_t bottom = e->radius / 2 + e->radius + p.y - 16;
    M_Sprite(extra, 0, 16, 32, 8, left, bottom, sprite_clip);
    for (int16_t y = bottom - 16; y > p.y; y -= 16) {
        M_Sprite(extra, 16, 32, 32, 8, left, y, sprite_clip);
    }
    const int16_t top = p.y - 16;
    const int16_t first = left - e->radius + 16;
    const int16_t last = e->radius + left;
    M_Sprite(extra, 0, 0, 16, 16, first, top, sprite_clip);
    for (int16_t x = first + 16; x < left; x += 16) {
        M_Sprite(extra, 0, 32, 16, 16, x, top, sprite_clip);
    }
    M_Sprite(extra, 16, 0, 16, 16, last, top, sprite_clip);
    for (int16_t x = last - 16; x > left + 16; x -= 16) {
        M_Sprite(extra, 0, 32, 16, 16, x, top, sprite_clip);
    }
    if (e->radius > 24) {
        M_Sprite(extra, 32, 0, 32, 16, left, top, sprite_clip);
    }
}

void Extra_Init(const uint8_t characters[2])
{
    ASSERT(characters[0] < CHARACTER_COUNT && characters[1] < CHARACTER_COUNT);
    memset(&m_Extras, 0, sizeof(m_Extras));
    memcpy(m_Extras.characters, characters, sizeof(m_Extras.characters));
}

void Extra_BeginRound(void)
{
    for (size_t p = 0; p < 2; p++) {
        for (size_t i = 0; i < 16; i++) {
            m_Extras.slots[p][i].state = 0;
        }
    }
}

void Extra_Add(
    const uint8_t owner, const MATH16_VECTOR center, RANDOM *const random,
    const PLAYFIELD_FRAME *const frame)
{
    ASSERT(owner < 2);
    const uint8_t character = m_Extras.characters[owner];
    MATH16_VECTOR target = {};
    uint8_t angle = 0;
    uint8_t spin = 0;
    if (character == CHARACTER_ELLEN) {
        target.x = Random_RingU16(random) % 3200 + 704;
        target.y = Random_RingU16(random) % 3200 + 1280;
        spin = (Random_RingU16(random) & 1) != 0 ? 1 : 255;
        angle = (uint8_t)Random_RingU16(random);
    } else if (character == CHARACTER_KANA) {
        target.x = Random_RingU16(random) % 4608;
    }
    const uint8_t count = character == CHARACTER_KOTOHIME
            || character == CHARACTER_RIKAKO || character == CHARACTER_YUMEMI
        ? 8
        : m_Counts[character];
    const uint8_t step = character == CHARACTER_CHIYURI ? 2 : 1;
    uint8_t added = 0;
    for (size_t i = 0; i < count; i += step) {
        EXTRA *const e = &m_Extras.slots[owner][i];
        if (e->state != 0) {
            continue;
        }
        switch (character) {
        case CHARACTER_REIMU:
            target.x = Random_RingU16(random) % 4608;
            target.y = Random_RingU16(random) & 2047;
            M_FlyInit(e, center, target, owner, 90, frame);
            return;
        case CHARACTER_MIMA:
            target.x = Random_RingU16(random) % 4608;
            target.y = Random_RingU16(random) % 4608;
            M_FlyInit(e, center, target, owner, 90, frame);
            e->duration = 0;
            e->frame = 3;
            return;
        case CHARACTER_MARISA:
            target.x = Random_RingU16(random) % 4608;
            target.y = 5888;
            M_FlyInit(e, center, target, owner, 110, frame);
            return;
        case CHARACTER_ELLEN:
            M_FlyInit(e, center, target, owner, 70, frame);
            e->radius = 0;
            e->mode = spin;
            e->angle = angle + added * 128;
            if (added++ != 0) {
                return;
            }
            break;
        case CHARACTER_KOTOHIME:
            target.x = Random_RingU16(random) % 4608;
            target.y = Random_RingU16(random) % 1024;
            M_FlyInit(e, center, target, owner, 90, frame);
            e->duration = (Random_RingU16(random) & 4095) + 1536;
            e->radius = (Random_RingU16(random) & 31) + 16;
            e->angle = 0;
            e->mode = 0;
            return;
        case CHARACTER_KANA:
            target.y = Random_RingU16(random) % 2048;
            M_FlyInit(e, center, target, owner, 90, frame);
            e->angle = (Random_RingU16(random) & 31) - 15
                + (target.x >= 2304 ? 128 : 0);
            return;
        case CHARACTER_RIKAKO:
            target.x = Random_RingU16(random) % 4608;
            target.y = 256;
            M_FlyInit(e, center, target, owner, 100, frame);
            e->homing_disabled = (Random_RingU16(random) & 1) != 0;
            e->angle = 64;
            e->speed = (Random_RingU16(random) & 15) + 32;
            return;
        case CHARACTER_CHIYURI:
            target.x = Random_RingU16(random) % 4416 + 96;
            target.y = 0;
            M_FlyInit(e, center, target, owner, 80, frame);
            target.x = Random_RingU16(random) % 4416 + 96;
            target.y = 6016;
            M_FlyInit(
                &m_Extras.slots[owner][i + 1], center, target, owner, 80,
                frame);
            return;
        case CHARACTER_YUMEMI:
            target.x = Random_RingU16(random) % 4608;
            target.y = Random_RingU16(random) % 4096 + 1536;
            M_FlyInit(e, center, target, owner, 70, frame);
            e->radius = 0;
            e->duration = 96;
            return;
        }
    }
}

void Extra_AddSpecial(
    const uint8_t owner, const MATH16_VECTOR center, const uint8_t angle,
    const uint8_t mode, const PLAYFIELD_FRAME *const frame)
{
    ASSERT(owner < 2);
    const uint8_t character = m_Extras.characters[owner];
    if (character == CHARACTER_KOTOHIME) {
        EXTRA *const e =
            &m_Extras.slots[owner][m_Extras.slots[owner][8].state != 0 ? 9 : 8];
        M_FlyInit(e, Player_GetCenter(owner), center, owner, 120, frame);
        e->duration = 3072;
        e->radius = 32;
        e->angle = 0;
        e->mode = 1;
        return;
    }
    ASSERT(character != CHARACTER_MIMA && character != CHARACTER_CHIYURI);
    for (size_t i = character == CHARACTER_YUMEMI ? 8 : 0;
         i < m_Counts[character]; i++) {
        EXTRA *const e = &m_Extras.slots[owner][i];
        if (e->state != 0) {
            continue;
        }
        e->center = center;
        e->frame = 0;
        switch (character) {
        case CHARACTER_REIMU:
            e->state = 1;
            e->player = owner ^ 1;
            e->velocity = Math16_Vector(80, angle);
            break;
        case CHARACTER_MARISA:
            e->state = 3;
            e->player = owner ^ 1;
            break;
        case CHARACTER_ELLEN:
            e->state = 1;
            e->radius = 0;
            e->mode = mode;
            e->angle = angle;
            e->player = owner ^ 1;
            break;
        case CHARACTER_KANA:
            e->state = 1;
            e->angle = angle;
            e->speed = 8;
            break;
        case CHARACTER_RIKAKO:
            e->state = 1;
            e->homing_disabled = true;
            e->frame = 64;
            e->angle = angle;
            e->speed = 32;
            e->player = owner ^ 1;
            break;
        case CHARACTER_YUMEMI:
            e->state = 3;
            e->player = owner ^ 1;
            e->radius = 0;
            e->duration = 32;
            break;
        }
        return;
    }
}

void Extra_Update(
    const uint8_t owner, RANDOM *const random, const EXTRA_INPUT *const input)
{
    ASSERT(owner < 2);
    const uint8_t character = m_Extras.characters[owner];
    const uint8_t other = owner ^ 1;
    if (character == CHARACTER_KOTOHIME) {
        M_KotohimeUpdate(owner, random, input);
        return;
    }
    if (character == CHARACTER_CHIYURI) {
        M_ChiyuriUpdate(owner, input);
        return;
    }
    for (size_t i = 0; i < m_Counts[character]; i++) {
        EXTRA *const e = &m_Extras.slots[owner][i];
        if (e->state == 0) {
            continue;
        }
        switch (character) {
        case CHARACTER_REIMU:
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
                    continue;
                }
                e->velocity.y = Math16_Wrap(e->velocity.y + 1);
                M_Hit(
                    other, e->center, (MATH16_VECTOR) { 256, 256 }, random,
                    input);
                M_Clover(other, e->center);
            } else if (e->state == 2) {
                if (M_FlyUpdate(e, owner)) {
                    uint8_t angle = Random_RingU16(random) & 31;
                    angle += (Random_RingU16(random) & 1) * 96 + 128;
                    e->velocity =
                        Math16_Vector(input->frame.speed / 8 + 50, angle);
                }
            } else if (e->state <= 20) {
                e->state++;
            } else {
                e->state = 1;
            }
            break;
        case CHARACTER_MIMA:
            if (e->state == 1) {
                MATH16_VECTOR next = e->center;
                M_Advance(&next, e->velocity);
                if (next.x <= 0 || next.x >= 4608) {
                    if (e->frame == 0) {
                        e->state = 0;
                        continue;
                    }
                    e->frame--;
                    e->velocity.x = Math16_Wrap(-e->velocity.x);
                    e->angle = Math16_Angle(e->velocity.y, e->velocity.x);
                } else if (next.y <= 0 || next.y >= 5888) {
                    if (e->frame == 0) {
                        e->state = 0;
                        continue;
                    }
                    e->frame--;
                    e->velocity.y = Math16_Wrap(-e->velocity.y);
                    e->angle = Math16_Angle(e->velocity.y, e->velocity.x);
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
                    e->velocity = Math16_Vector(e->speed, e->angle);
                }
                if (M_Hit(
                        other, next, (MATH16_VECTOR) { 256, 256 }, random,
                        input)
                    != 0) {
                    e->velocity.y = Math16_Wrap(e->velocity.y - 8);
                }
                Collision_MarkRectangle(other, next, 8, 8);
            } else if (e->state == 2) {
                if (M_FlyUpdate(e, owner)) {
                    e->angle = (uint8_t)Random_RingU16(random);
                    e->speed = 0;
                    e->velocity = (MATH16_VECTOR) { 0, 0 };
                    continue;
                }
            } else if (e->state <= 28) {
                e->state++;
            } else {
                e->duration = 0;
                e->state = 1;
                Audio_PlayEffect(10);
            }
            e->duration = Math16_Wrap(e->duration + 1);
            break;
        case CHARACTER_MARISA:
            if (e->state == 1) {
                if (e->frame < 48) {
                    e->center.y = Math16_Wrap(e->center.y - 256);
                    if (e->center.y < -256) {
                        e->frame = 48;
                        e->center.y = -256;
                    }
                } else if (e->frame >= 120) {
                    e->state = 0;
                    continue;
                }
                const int16_t bottom = e->center.y < 0 ? 0 : e->center.y;
                const int16_t height = 5888 - bottom;
                if (e->frame < 100) {
                    Collision_MarkRectangle(
                        other,
                        (MATH16_VECTOR) { e->center.x,
                                          Math16_Wrap(bottom + height / 2) },
                        2, height / 32);
                }
            } else if (e->state == 2) {
                if (M_FlyUpdate(e, owner)) {
                    e->center.y = 5888;
                    continue;
                }
            } else if (e->state <= 28) {
                e->state++;
                if (e->state == 12) {
                    Effects_AddConvergence(
                        e->player, (MATH16_VECTOR) { e->center.x, 6176 },
                        input->frame.foreground_shift[e->player]);
                }
            } else {
                e->frame = 0;
                e->state = 1;
                Audio_PlayEffect(20);
            }
            e->frame++;
            break;
        case CHARACTER_ELLEN: {
            MATH16_VECTOR *const history = m_Extras.ellen_history[owner][i];
            if (e->state == 1) {
                memmove(history + 1, history, 6 * sizeof(*history));
                if (e->radius <= 3328) {
                    const MATH16_VECTOR v = Math16_Vector(e->radius, e->angle);
                    history[0] =
                        (MATH16_VECTOR) { Math16_Wrap(e->center.x + v.x),
                                          Math16_Wrap(e->center.y + v.y) };
                    e->velocity = (MATH16_VECTOR) {
                        Math16_Wrap(history[0].x - history[1].x),
                        Math16_Wrap(history[0].y - history[1].y)
                    };
                    e->radius = Math16_Wrap(e->radius + 24);
                    e->angle += e->mode;
                } else {
                    if (M_Outside(history[0], 384)
                        && M_Outside(history[6], 384)) {
                        e->state = 0;
                        continue;
                    }
                    M_Advance(&history[0], e->velocity);
                }
                M_Hit(
                    other, history[0], (MATH16_VECTOR) { 256, 256 }, random,
                    input);
                Collision_MarkRectangle(other, history[0], 6, 6);
            } else if (e->state == 2) {
                if (M_FlyUpdate(e, owner)) {
                    for (size_t j = 0; j < 7; j++) {
                        history[j] = e->center;
                    }
                }
            } else if (e->state <= 28) {
                e->state++;
            } else {
                e->frame = 0;
                e->state = 1;
                Audio_PlayEffect(10);
            }
            e->frame++;
            break;
        }
        case CHARACTER_KANA:
            if (e->state == 1) {
                M_Advance(&e->center, Math16_Vector(e->speed, e->angle));
                e->speed++;
                if (e->frame % 16 == 0) {
                    Bullets_SetType(BULLET_ACCELERATING_CUSTOM);
                    Bullets_SetAngle(64);
                    Bullets_SetPattern(BULLET_SINGLE);
                    Bullets_SetGravity();
                    Bullets_SetImage(owner, BULLET_IMAGE_FALLING);
                    Bullets_SetSpeed(16);
                    Bullets_SetOrigin(other, e->center);
                    M_AddBullets(owner, random, input);
                }
                if (M_Outside(e->center, 384)) {
                    e->state = 0;
                    continue;
                }
            } else if (e->state == 2) {
                M_FlyUpdate(e, owner);
            } else if (e->state <= 28) {
                e->state++;
            } else {
                e->frame = 0;
                e->state = 1;
                e->speed = 8;
            }
            e->frame++;
            break;
        case CHARACTER_RIKAKO:
            if (e->state == 1) {
                M_Advance(&e->center, Math16_Vector(e->speed, e->angle));
                if (!e->homing_disabled && e->frame >= 64 && e->frame <= 80) {
                    const MATH16_VECTOR target = Player_GetCenter(other);
                    const uint8_t angle = Math16_Angle(
                        Math16_Wrap(target.y - e->center.y),
                        Math16_Wrap(target.x - e->center.x));
                    e->speed++;
                    const uint8_t raw = angle - e->angle;
                    const int16_t delta = raw < 128 ? raw : raw - 256;
                    e->angle += delta / 8;
                }
                if (M_Outside(e->center, 512)) {
                    e->state = 0;
                    continue;
                }
                M_Hit(
                    other, e->center, (MATH16_VECTOR) { 256, 256 }, random,
                    input);
                M_Clover(other, e->center);
            } else if (e->state == 2) {
                M_FlyUpdate(e, owner);
            } else if (e->state <= 28) {
                e->state++;
            } else {
                e->frame = 0;
                e->state = 1;
            }
            e->frame++;
            break;
        case CHARACTER_YUMEMI:
            if (e->state == 1) {
                if (e->frame <= 8) {
                    e->radius = Math16_Wrap(e->radius + 6);
                } else if (
                    e->frame >= e->duration && e->frame < e->duration + 8) {
                    e->radius = Math16_Wrap(e->radius - 6);
                } else if (e->frame >= e->duration + 8) {
                    e->state = 0;
                }
                const int16_t radius = Math16_Wrap(e->radius * 8);
                M_Hit(
                    other, e->center, (MATH16_VECTOR) { radius, 64 }, random,
                    input);
                M_Hit(
                    other, e->center, (MATH16_VECTOR) { 64, radius }, random,
                    input);
                Collision_MarkRectangle(other, e->center, e->radius, 8);
                Collision_MarkRectangle(
                    other,
                    (MATH16_VECTOR) {
                        e->center.x, Math16_Wrap(e->center.y + e->radius * 4) },
                    8, e->radius / 4 + e->radius);
            } else if (e->state == 2) {
                if (M_FlyUpdate(e, owner)) {
                    continue;
                }
            } else if (e->state <= 40) {
                e->state++;
            } else {
                e->radius = 16;
                e->frame = 0;
                e->state = 1;
                Audio_PlayEffect(7);
            }
            e->frame++;
            break;
        }
    }
}

void Extra_Draw(
    const uint8_t owner, const PI_IMAGE *const normal,
    const PI_IMAGE *const extra, const PI_IMAGE *const frame,
    const int16_t foreground_shift[2])
{
    ASSERT(owner < 2);
    ASSERT(normal->width == 320 && normal->height == 16);
    ASSERT(
        extra->width == 320 && (extra->height == 128 || extra->height == 144));
    ASSERT(frame->width == 640 && frame->height == 48);
    const uint8_t character = m_Extras.characters[owner];
    const uint8_t other = owner ^ 1;
    const CLIP clip = { other * 320, 0, other * 320 + 319, 399 };
    for (size_t i = 0; i < m_Counts[character];
         i += character == CHARACTER_CHIYURI ? 2 : 1) {
        const EXTRA *const e = &m_Extras.slots[owner][i];
        if (e->state == 0) {
            continue;
        }
        const MATH16_VECTOR p = M_Position(e, foreground_shift);
        if (e->state != 1) {
            M_Transition(
                e, character,
                character <= CHARACTER_ELLEN ? e->state : e->frame, frame,
                foreground_shift);
            if (character == CHARACTER_CHIYURI) {
                const EXTRA *const b = &m_Extras.slots[owner][i + 1];
                M_Transition(b, character, b->frame, frame, foreground_shift);
            }
            continue;
        }
        switch (character) {
        case CHARACTER_REIMU: {
            const uint8_t phase = e->frame / 4;
            const uint8_t cel = (phase & 3) == 0 ? 0
                : (phase & 3) == 1               ? 1
                                                 : 2 + (phase & 1);
            M_Sprite(
                extra, (cel & 1) * 48, (cel / 2) * 48, 48, 24, p.x - 24,
                p.y - 24, &clip);
            break;
        }
        case CHARACTER_MIMA: {
            const uint8_t cel = e->frame == 0 ? 3
                : e->frame == 1               ? 2
                : e->frame == 2               ? 1
                                              : 0;
            M_Sprite(
                extra, (cel & 1) * 48, (cel / 2) * 48, 48, 24, p.x - 24,
                p.y - 24, &clip);
            break;
        }
        case CHARACTER_MARISA: {
            uint8_t cel = 0;
            if (e->frame < 48) {
                M_Sprite(normal, 208, 0, 16, 8, p.x - 8, p.y - 8, &clip);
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
                M_Sprite(normal, 208 + cel * 16, 0, 16, 8, p.x - 8, y, &clip);
            }
            break;
        }
        case CHARACTER_ELLEN:
            for (int16_t j = 6; j >= 0; j -= 2) {
                const MATH16_VECTOR point = m_Extras.ellen_history[owner][i][j];
                const int16_t x =
                    M_ScreenX(point.x, e->player, foreground_shift);
                const int16_t y = Math16_ToPixel(point.y);
                const CLIP trail_clip = { e->player * 320, 0,
                                          e->player * 320 + 319, 399 };
                M_Sprite(extra, j * 16, 0, 32, 16, x - 16, y, &trail_clip);
            }
            break;
        case CHARACTER_KOTOHIME: {
            const uint8_t y = Math16_Wrap(e->duration - e->center.y) <= 1536
                    && e->frame % 4 < 2
                ? 64
                : 0;
            if (e->mode == 0) {
                M_Sprite(
                    extra, 16, y + 16, 32, 16, p.x - 16, p.y - 16, nullptr);
            } else {
                M_Sprite(extra, 0, y, 64, 32, p.x - 32, p.y - 32, nullptr);
            }
            break;
        }
        case CHARACTER_KANA:
            M_Sprite(
                extra, 32, e->frame / 4 % 4 * 32, 32, 16, p.x - 16, p.y - 16,
                &clip);
            break;
        case CHARACTER_RIKAKO:
            M_Sprite(
                extra, 0, (e->frame & 1) != 0 ? 80 : 32, 48, 24, p.x - 24,
                p.y - 24, &clip);
            break;
        case CHARACTER_CHIYURI: {
            const MATH16_VECTOR b =
                M_Position(&m_Extras.slots[owner][i + 1], foreground_shift);
            const CLIP screen = { 0, 0, 639, 199 };
            if (e->frame >= 40 && e->frame < 112) {
                Draw_Trapezoid(
                    &screen, 8, p.x - 6, p.x + 6, 192, b.x - 6, b.x + 6, 9);
                Draw_Trapezoid(
                    &screen, 8, p.x - 3, p.x + 3, 192, b.x - 3, b.x + 3, 10);
                Draw_Trapezoid(
                    &screen, 8, p.x - 1, p.x + 1, 192, b.x - 1, b.x + 1, 15);
            } else if (e->frame < 136) {
                if (e->frame >= 16) {
                    const int16_t radius =
                        (e->frame < 40 ? e->frame - 16 : 136 - e->frame) / 4;
                    Draw_Trapezoid(
                        &screen, 8, p.x - radius, p.x + radius, 192,
                        b.x - radius, b.x + radius, 9);
                    Draw_Trapezoid(
                        &screen, 8, p.x - radius / 2, p.x + radius / 2, 192,
                        b.x - radius / 2, b.x + radius / 2, 10);
                }
                Draw_Line(
                    &screen, (MATH16_VECTOR) { p.x, 8 },
                    (MATH16_VECTOR) { b.x, 192 }, 15);
            }
            break;
        }
        case CHARACTER_YUMEMI:
            M_YumemiDraw(e, p, other, extra, &clip);
            break;
        }
    }
    if (character == CHARACTER_REIMU) {
        for (size_t i = 0; i < 8; i++) {
            EXTRA *const e = &m_Extras.slots[owner][i];
            if (e->state != 0) {
                e->frame++;
            }
        }
    }
}
