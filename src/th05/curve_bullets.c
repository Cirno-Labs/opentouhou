#include "th05/curve_bullets.h"

#include "th05/display/draw.h"

#include "core/base/assert.h"

#include <stddef.h>
#include <string.h>

// Positions are the subpixel centers of the cels. A turn divides the angle
// difference by a divisor and steps by 1 whenever the quotient is below
// the divisor, which holds unless the speed-up divisor wraps.

#define M_TRAIL_HIT_BOX 192
#define M_HEAD_HIT_BOX 256
#define M_SLOWEST_SPEED 4
#define M_DECELERATE_DIVISOR 16
#define M_SPEED_UP_DIVISOR_BASE 32
#define M_SNAP_ANGLE 2

static_assert(sizeof(CURVE_BULLET_TEMPLATE) == 26);
static_assert(sizeof(CURVE_BULLET_HEAD) == 26);
static_assert(offsetof(CURVE_BULLET_TEMPLATE, color) == 18);
static_assert(offsetof(CURVE_BULLET_TEMPLATE, speed) == 24);
static_assert(offsetof(CURVE_BULLET_HEAD, age) == 14);
static_assert(offsetof(CURVE_BULLET_HEAD, sprite) == 18);
static_assert(offsetof(CURVE_BULLET_HEAD, speed) == 24);

typedef struct {
    uint8_t state;
    uint8_t color;
    MATH16_VECTOR nodes[CURVE_BULLET_TRAIL_NODES];
    uint8_t sprites[CURVE_BULLET_TRAIL_NODES];
} TRAIL;

static TRAIL m_Trails[CURVE_BULLET_COUNT];
static const CURVE_BULLET_SPRITES *m_Sprites;

static bool M_Overlap(
    const MATH16_VECTOR a, const MATH16_VECTOR b, const uint16_t size)
{
    const uint16_t half = size / 2;
    return (uint16_t)(a.x - b.x + half) <= size
        && (uint16_t)(a.y - b.y + half) <= size;
}

static bool M_InPlayfield(const MATH16_VECTOR point)
{
    return point.x > -256 && point.x < 6400 && point.y > -256 && point.y < 6144;
}

static uint8_t M_AimAt(const MATH16_VECTOR player, const MATH16_VECTOR from)
{
    return Math16_AngleAbs32(
        Math16_Wrap(player.y - from.y), Math16_Wrap(player.x - from.x));
}

static int16_t M_SpriteForAngle(const uint8_t angle)
{
    return (int16_t)((uint8_t)((angle + 3) & 0x7f) / 8);
}

static uint8_t M_Turn(
    const uint8_t angle, const uint8_t aim, const uint8_t divisor)
{
    uint8_t delta = (uint8_t)(angle - aim);
    if (delta >= 0x80) {
        if (delta >= (uint8_t)-M_SNAP_ANGLE) {
            return aim;
        }
        ASSERT(divisor != 0);
        delta = (uint8_t)((0x100 - delta) / divisor);
        if (delta < divisor) {
            delta = 1;
        }
        return (uint8_t)(angle + delta);
    }
    if (delta <= M_SNAP_ANGLE) {
        return aim;
    }
    ASSERT(divisor != 0);
    delta = (uint8_t)(delta / divisor);
    if (delta < divisor) {
        delta = 1;
    }
    return (uint8_t)(angle - delta);
}

static void M_Draw(
    const MATH16_VECTOR center, const int16_t sprite, const uint8_t color)
{
    int16_t top = Math16_ToPixel(center.y);
    const int16_t left = (int16_t)(Math16_ToPixel(center.x) + 16);
    if (top < -16 || top >= 384 || left < 0 || left >= 416) {
        return;
    }
    if (top < 0) {
        top += 400;
    }
    ASSERT(sprite >= 0 && sprite < CURVE_BULLET_CELS);
    Draw_CurveBullet(m_Sprites->bytes[sprite], left, top, color);
}

static void M_Update(
    CURVE_BULLET_HEAD *const head, TRAIL *const trail,
    const MATH16_VECTOR player, const uint16_t frame, bool *const player_hit)
{
    head->age++;
    for (size_t i = CURVE_BULLET_TRAIL_NODES - 1; i > 0; i--) {
        trail->nodes[i] = trail->nodes[i - 1];
        if (M_Overlap(trail->nodes[i], player, M_TRAIL_HIT_BOX)) {
            *player_hit = true;
        }
        trail->sprites[i] = trail->sprites[i - 1];
    }
    trail->nodes[0] = head->position;
    trail->sprites[0] = (uint8_t)head->sprite;
    if (!M_InPlayfield(trail->nodes[CURVE_BULLET_TRAIL_NODES - 1])) {
        trail->state = CURVE_BULLET_FREE;
        head->state = CURVE_BULLET_FREE;
        return;
    }
    head->previous = head->position;
    head->position.x = Math16_Wrap(head->position.x + head->velocity.x);
    head->position.y = Math16_Wrap(head->position.y + head->velocity.y);
    if (M_Overlap(head->position, player, M_HEAD_HIT_BOX)) {
        *player_hit = true;
    }
    uint8_t divisor = M_DECELERATE_DIVISOR;
    if (trail->state == CURVE_BULLET_DECELERATE) {
        head->speed--;
        if (head->speed <= M_SLOWEST_SPEED) {
            trail->state = CURVE_BULLET_SPEED_UP;
        }
    } else {
        head->speed = (uint8_t)(head->speed + (frame & 1) + 1);
        divisor = (uint8_t)(head->speed + M_SPEED_UP_DIVISOR_BASE);
    }
    head->angle = M_Turn(head->angle, M_AimAt(player, head->position), divisor);
    head->velocity = Math16_ToVector(head->speed, head->angle);
    head->sprite = M_SpriteForAngle(head->angle);
}

RESULT CurveBullets_Load(VFS *const files, CURVE_BULLET_SPRITES *const out)
{
    READER reader;
    MUST(Vfs_Open(files, "main/LS00.BB", VFS_STREAM, &reader));
    Reader_ReadBytes(&reader, out->bytes, sizeof(out->bytes));
    Reader_Close(&reader);
    return Reader_Result(&reader);
}

void CurveBullets_Begin(const CURVE_BULLET_SPRITES *const sprites)
{
    ASSERT(m_Sprites == nullptr && sprites != nullptr);
    memset(m_Trails, 0, sizeof(m_Trails));
    m_Sprites = sprites;
}

void CurveBullets_End(void)
{
    memset(m_Trails, 0, sizeof(m_Trails));
    m_Sprites = nullptr;
}

void CurveBullets_Add(CURVE_BULLET_SLOTS *const slots)
{
    ASSERT(m_Sprites != nullptr);
    const CURVE_BULLET_TEMPLATE *const value = &slots->template;
    for (size_t i = 0; i < CURVE_BULLET_COUNT; i++) {
        CURVE_BULLET_HEAD *const head = &slots->heads[i];
        TRAIL *const trail = &m_Trails[i];
        if (head->state != CURVE_BULLET_FREE
            || trail->state != CURVE_BULLET_FREE) {
            continue;
        }
        trail->state = CURVE_BULLET_DECELERATE;
        head->angle = value->angle;
        head->speed = value->speed;
        head->velocity = Math16_ToVector(head->speed, head->angle);
        trail->color = (uint8_t)value->color;
        head->sprite = M_SpriteForAngle(head->angle);
        head->position = value->origin;
        for (size_t node = 0; node < CURVE_BULLET_TRAIL_NODES; node++) {
            trail->nodes[node] = value->origin;
            trail->sprites[node] = (uint8_t)head->sprite;
        }
        return;
    }
}

void CurveBullets_Update(
    CURVE_BULLET_SLOTS *const slots, const MATH16_VECTOR player,
    const uint16_t frame, bool *const player_hit)
{
    ASSERT(m_Sprites != nullptr);
    for (size_t i = 0; i < CURVE_BULLET_COUNT; i++) {
        if (m_Trails[i].state != CURVE_BULLET_FREE) {
            M_Update(&slots->heads[i], &m_Trails[i], player, frame, player_hit);
        }
    }
}

void CurveBullets_Draw(const CURVE_BULLET_SLOTS *const slots)
{
    ASSERT(m_Sprites != nullptr);
    for (size_t i = 0; i < CURVE_BULLET_COUNT; i++) {
        const TRAIL *const trail = &m_Trails[i];
        if (trail->state == CURVE_BULLET_FREE) {
            continue;
        }
        for (int32_t node = CURVE_BULLET_TRAIL_NODES - 1; node > 0; node -= 2) {
            M_Draw(trail->nodes[node], trail->sprites[node], trail->color);
        }
        const CURVE_BULLET_HEAD *const head = &slots->heads[i];
        M_Draw(head->position, head->sprite, trail->color);
    }
}
