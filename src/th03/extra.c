#include "th03/extra.h"

#include "th03/bullets.h"
#include "th03/collision.h"
#include "th03/display/draw.h"
#include "th03/player.h"
#include "th03/session.h"

#include "core/base/assert.h"
#include "pc98/zun/random.h"

#include <string.h>

typedef struct {
    EXTRA slots[2][16];
    uint8_t characters[2];
} EXTRAS;

static EXTRAS m_Extras;

// Each character's Extra attacks, indexed by character.
static const EXTRA_STRATEGY *const m_Strategies[CHARACTER_COUNT] = {
    [CHARACTER_REIMU] = &g_ExtraReimu,
    [CHARACTER_MIMA] = &g_ExtraMima,
    [CHARACTER_MARISA] = &g_ExtraMarisa,
    [CHARACTER_ELLEN] = &g_ExtraEllen,
    [CHARACTER_KOTOHIME] = &g_ExtraKotohime,
    [CHARACTER_KANA] = &g_ExtraKana,
    [CHARACTER_RIKAKO] = &g_ExtraRikako,
    [CHARACTER_CHIYURI] = &g_ExtraChiyuri,
    [CHARACTER_YUMEMI] = &g_ExtraYumemi,
};

int16_t Extra_ScreenX(
    const int16_t x, const uint8_t player, const int16_t shifts[2])
{
    return Math16_Wrap(16 + player * 320 + Math16_ToPixel(x) + shifts[player]);
}

void Extra_Advance(MATH16_VECTOR *const p, const MATH16_VECTOR v)
{
    p->x = Math16_Wrap(p->x + v.x);
    p->y = Math16_Wrap(p->y + v.y);
}

bool Extra_Outside(const MATH16_VECTOR p, const int16_t radius)
{
    return p.x <= -radius || p.x >= 4608 + radius || p.y <= -radius
        || p.y >= 5888 + radius;
}

void Extra_FlyInit(
    EXTRA *const e, const MATH16_VECTOR from, const MATH16_VECTOR target,
    const uint8_t player, const int16_t speed,
    const PLAYFIELD_FRAME *const frame)
{
    e->state = 2;
    e->frame = 0;
    e->center = from;
    e->player = player;
    e->target_x = target.x;
    const int16_t source_x =
        Extra_ScreenX(from.x, player, frame->foreground_shift);
    const int16_t target_x =
        Extra_ScreenX(target.x, player ^ 1, frame->foreground_shift);
    e->velocity = Math16_Aim(
        (MATH16_VECTOR) { Math16_Wrap(source_x * 16), from.y },
        (MATH16_VECTOR) { Math16_Wrap(target_x * 16), target.y },
        frame->speed / 4 + speed, 0);
    e->boundary_x = Math16_Wrap((target_x - 16 - player * 320) * 16);
}

bool Extra_FlyUpdate(EXTRA *const e, const uint8_t owner)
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

uint8_t Extra_Hit(
    const uint8_t player, const MATH16_VECTOR center,
    const MATH16_VECTOR radius, const EXTRA_INPUT *const input)
{
    return Player_HitAttack(
        player, center, radius, input->bombs[player], input->banner,
        &input->frame);
}

void Extra_Clover(const uint8_t player, MATH16_VECTOR center)
{
    Collision_MarkRectangle(player, center, 8, 16);
    center.x = Math16_Wrap(center.x - 192);
    Collision_MarkRectangle(player, center, 4, 8);
    center.x = Math16_Wrap(center.x + 384);
    Collision_MarkRectangle(player, center, 4, 8);
}

void Extra_AddBullets(const uint8_t owner, const EXTRA_INPUT *const input)
{
    Bullets_Add(
        owner, input->bullet_speed, input->frame.speed,
        input->frame.foreground_shift);
}

void Extra_Sprite(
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

MATH16_VECTOR Extra_Position(
    const EXTRA *const e, const int16_t foreground_shift[2])
{
    return (MATH16_VECTOR) {
        Extra_ScreenX(e->center.x, e->player, foreground_shift),
        Math16_Wrap(Math16_ToPixel(e->center.y) + 16),
    };
}

static void M_Transition(
    const EXTRA *const e, const uint8_t character, const uint8_t appear_frame,
    const PI_IMAGE *const frame, const int16_t foreground_shift[2])
{
    const MATH16_VECTOR p = Extra_Position(e, foreground_shift);
    const CLIP screen = { 0, 0, 639, 399 };
    if (e->state == 2) {
        const uint8_t age =
            character == CHARACTER_MIMA ? (uint8_t)e->duration : e->frame;
        if ((age & 1) == 0) {
            Extra_Sprite(
                frame, (age & 7) <= 3 ? 352 : 320, 0, 32, 16, p.x - 16,
                p.y - 16, &screen);
        }
    } else {
        Extra_Sprite(
            frame, 384 + (appear_frame / 4 % 3) * 48, 0, 48, 24, p.x - 24,
            p.y - 24, &screen);
    }
}

void Extra_Init(const uint8_t characters[2])
{
    ASSERT(characters[0] < CHARACTER_COUNT && characters[1] < CHARACTER_COUNT);
    memset(&m_Extras, 0, sizeof(m_Extras));
    memcpy(m_Extras.characters, characters, sizeof(m_Extras.characters));
    for (size_t i = 0; i < CHARACTER_COUNT; i++) {
        if (m_Strategies[i]->init != nullptr) {
            m_Strategies[i]->init();
        }
    }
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
    const uint8_t owner, const MATH16_VECTOR center,
    const PLAYFIELD_FRAME *const frame)
{
    ASSERT(owner < 2);
    const uint8_t character = m_Extras.characters[owner];
    MATH16_VECTOR target = {};
    uint8_t angle = 0;
    uint8_t spin = 0;
    if (character == CHARACTER_ELLEN) {
        target.x = Random_RingU16() % 3200 + 704;
        target.y = Random_RingU16() % 3200 + 1280;
        spin = (Random_RingU16() & 1) != 0 ? 1 : 255;
        angle = (uint8_t)Random_RingU16();
    } else if (character == CHARACTER_KANA) {
        target.x = Random_RingU16() % 4608;
    }
    const EXTRA_STRATEGY *const strategy = m_Strategies[character];
    EXTRA_ADD add = {
        .center = center,
        .target = target,
        .frame = frame,
        .owner = owner,
        .angle = angle,
        .spin = spin,
    };
    for (size_t i = 0; i < strategy->add_count; i += strategy->step) {
        EXTRA *const e = &m_Extras.slots[owner][i];
        if (e->state == 0 && strategy->add(e, i, &add)) {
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
        Extra_FlyInit(e, Player_GetCenter(owner), center, owner, 120, frame);
        e->duration = 3072;
        e->radius = 32;
        e->angle = 0;
        e->mode = 1;
        return;
    }
    const EXTRA_STRATEGY *const strategy = m_Strategies[character];
    ASSERT(strategy->add_special != nullptr);
    const size_t first = character == CHARACTER_YUMEMI ? 8 : 0;
    for (size_t i = first; i < strategy->count; i++) {
        EXTRA *const e = &m_Extras.slots[owner][i];
        if (e->state != 0) {
            continue;
        }
        e->center = center;
        e->frame = 0;
        strategy->add_special(e, owner, angle, mode);
        return;
    }
}

void Extra_Update(const uint8_t owner, const EXTRA_INPUT *const input)
{
    ASSERT(owner < 2);
    const uint8_t character = m_Extras.characters[owner];
    const EXTRA_STRATEGY *const strategy = m_Strategies[character];
    if (strategy->update_all != nullptr) {
        strategy->update_all(m_Extras.slots[owner], owner, input);
        return;
    }
    for (size_t i = 0; i < strategy->count; i++) {
        EXTRA *const e = &m_Extras.slots[owner][i];
        if (e->state != 0) {
            strategy->update(e, i, owner, input);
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
    const EXTRA_STRATEGY *const strategy = m_Strategies[character];
    const EXTRA_DRAW draw = {
        .clip = { other * 320, 0, other * 320 + 319, 399 },
        .normal = normal,
        .extra = extra,
        .frame = frame,
        .foreground_shift = foreground_shift,
        .owner = owner,
        .other = other,
    };
    for (size_t i = 0; i < strategy->count; i += strategy->step) {
        const EXTRA *const e = &m_Extras.slots[owner][i];
        if (e->state == 0) {
            continue;
        }
        const MATH16_VECTOR p = Extra_Position(e, foreground_shift);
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
        strategy->draw(&draw, e, i, p);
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
