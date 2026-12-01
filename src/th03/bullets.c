#include "th03/bullets.h"

#include "th03/collision.h"
#include "th03/combat.h"
#include "th03/display/draw.h"
#include "th03/player.h"

#include "core/base/assert.h"

#include <string.h>

typedef struct {
    BULLET_IMAGE kind;
    uint8_t player;
} BULLET_PICTURE;

typedef struct {
    MATH16_VECTOR center;
    MATH16_VECTOR velocity;
    BULLET_PICTURE picture;
    uint8_t speed;
    uint8_t angle;
    uint8_t player;
    uint8_t pattern;
    uint8_t acceleration;
    uint8_t count;
    uint8_t type;
    bool animated;
    bool collidable;
    bool trail;
} BULLET_SPAWN;

typedef struct {
    MATH16_VECTOR center;
    MATH16_VECTOR velocity;
    BULLET_PICTURE picture;
    int16_t target_x;
    int16_t target_origin_x;
    uint8_t state;
    uint8_t age;
    uint8_t speed_next;
    uint8_t angle_next;
    uint8_t player;
    uint8_t pattern_next;
    uint8_t acceleration;
    uint8_t trail_index;
    uint8_t cloud_cel;
    bool animated;
    bool collidable;
    bool trail;
} BULLET;

typedef struct {
    MATH16_VECTOR points[6];
} BULLET_TRAIL;

typedef struct {
    BULLET slots[320];
    BULLET_TRAIL trails[48];
    BULLET_SPAWN spawn;
    uint8_t trail_cursor;
    uint8_t group_angle;
} BULLETS;

static BULLETS m_Bullets;

static bool M_Group(RANDOM *const random, const int16_t index)
{
    BULLET_SPAWN *const spawn = &m_Bullets.spawn;
    const uint8_t group = spawn->pattern;
    int16_t offset = 0;
    uint8_t speed = spawn->speed;
    bool done = false;
    bool aimed = true;
    if (group >= BULLET_FAN2 && group <= BULLET_FAN5_WIDE_AIMED) {
        const uint8_t family = (group - BULLET_FAN2) / 6;
        const uint8_t variant = (group - BULLET_FAN2) % 6;
        const uint8_t width = variant % 3;
        aimed = variant >= 3;
        if (family == 0) {
            offset = (3 + width * 3) * (index == 0 ? 1 : -1);
            done = index == 1;
        } else if (family == 1) {
            offset = index == 0 ? 0 : (8 + width * 8) * (index == 1 ? 1 : -1);
            done = index == 2;
        } else if (family == 2) {
            offset = (index < 2 ? 3 + width * 6 : 9 + width * 18)
                * ((index & 1) == 0 ? 1 : -1);
            done = index == 3;
        } else {
            offset = index == 0 ? 0
                                : (index < 3 ? 6 + width * 6 : 12 + width * 12)
                    * ((index & 1) != 0 ? 1 : -1);
            done = index == 4;
        }
    } else if (
        group == BULLET_RING4 || group == BULLET_RING2
        || (group >= BULLET_RING8 && group <= BULLET_RING32)
        || (group >= BULLET_RING2_AIMED && group <= BULLET_RING32_AIMED)) {
        const uint8_t count =
            group == BULLET_RING2 || group == BULLET_RING2_AIMED     ? 2
            : group == BULLET_RING4 || group == BULLET_RING4_AIMED   ? 4
            : group == BULLET_RING8 || group == BULLET_RING8_AIMED   ? 8
            : group == BULLET_RING16 || group == BULLET_RING16_AIMED ? 16
                                                                     : 32;
        offset = index * (256 / count);
        done = index >= count - 1;
        aimed = group >= BULLET_RING2_AIMED;
    } else {
        switch (group) {
        case BULLET_SINGLE:
            aimed = false;
            done = true;
            break;
        case BULLET_AIMED:
            done = true;
            break;
        case BULLET_RANDOM_SINGLE:
        case BULLET_RANDOM:
        case BULLET_RANDOM_SPEED:
            offset = Math16_Wrap(Random_RingU16(random));
            if (group == BULLET_RANDOM_SPEED) {
                speed += Random_RingU16(random) & 31;
            }
            aimed = false;
            done = group == BULLET_RANDOM_SINGLE || index >= spawn->count;
            break;
        case BULLET_RANDOM_AIMED:
            offset = (Random_RingU16(random) & 31) - 16;
            done = index >= spawn->count;
            break;
        case BULLET_MIRROR:
            aimed = false;
            if (index != 0) {
                offset = 128 - spawn->angle * 2;
                done = true;
            }
            break;
        case BULLET_RING:
        case BULLET_RING_AIMED:
            ASSERT(spawn->count != 0);
            offset = Math16_Wrap(index * 256) / spawn->count;
            aimed = group == BULLET_RING_AIMED;
            done = index >= spawn->count - 1;
            break;
        default:
            LOG_FATAL("Invalid bullet pattern %u", group);
        }
    }
    m_Bullets.group_angle = (uint8_t)(offset + spawn->angle);
    spawn->velocity = aimed
        ? Math16_Aim(
              spawn->center, Player_GetCenter(spawn->player), speed,
              m_Bullets.group_angle)
        : Math16_Vector(speed, m_Bullets.group_angle);
    return done;
}

static SPRITE_VIEW M_Sprite(
    const BULLET_IMAGES *const images, const BULLET_PICTURE picture,
    const uint8_t cel)
{
    const PI_IMAGE *const image = picture.kind == BULLET_IMAGE_STANDARD
        ? images->normal[picture.player]
        : images->extra[picture.player];
    ASSERT(image->width == 320);
    const uint16_t x = picture.kind == BULLET_IMAGE_STANDARD ? 64 : 0;
    const uint16_t y = picture.kind == BULLET_IMAGE_STANDARD ? 0 : 128;
    ASSERT(image->height >= y + 16);
    return (SPRITE_VIEW) {
        .pixels = image->pixels + y * 320 + x + cel * 16,
        .width = 16,
        .height = 8,
        .stride = 640,
    };
}

static int16_t M_Left(
    const BULLET *const bullet, const MATH16_VECTOR center,
    const int16_t foreground_shift[2], const int16_t half)
{
    return Math16_Wrap(
        16 + bullet->player * 320 + Math16_ToPixel(center.x)
        + foreground_shift[bullet->player] - half);
}

static int16_t *M_Coordinate(
    BULLET_TRAIL *const trail, const uint8_t index, const bool horizontal)
{
    return horizontal ? &trail->points[index].x : &trail->points[index].y;
}

static bool M_Trail(
    BULLET_TRAIL *const trail, const bool horizontal, const int16_t previous,
    const int16_t maximum)
{
    const int16_t tail = *M_Coordinate(trail, 4, horizontal);
    *M_Coordinate(trail, 5, horizontal) = tail;
    if (tail <= -128 || tail >= maximum) {
        return true;
    }
    for (uint8_t i = 4; i > 0; i--) {
        *M_Coordinate(trail, i, horizontal) =
            *M_Coordinate(trail, i - 1, horizontal);
    }
    *M_Coordinate(trail, 0, horizontal) = previous;
    return false;
}

static void M_AddNext(
    const BULLET *const bullet, RANDOM *const random,
    const BULLET_INPUT *const input)
{
    BULLET_SPAWN *const spawn = &m_Bullets.spawn;
    spawn->type = bullet->state;
    spawn->center = bullet->center;
    spawn->speed = bullet->speed_next;
    spawn->angle = bullet->angle_next;
    spawn->player = bullet->player;
    spawn->pattern = bullet->pattern_next;
    Bullets_Add(
        1, random, input->base_speed, input->frame.speed,
        input->frame.foreground_shift);
}

void Bullets_Init(void)
{
    memset(&m_Bullets, 0, sizeof(m_Bullets));
}

void Bullets_BeginRound(void)
{
    for (size_t i = 0; i < ARRAY_SIZE(m_Bullets.slots); i++) {
        m_Bullets.slots[i].state = 0;
    }
    m_Bullets.trail_cursor = 0;
}

void Bullets_BeginUpdate(void)
{
    m_Bullets.spawn.angle = 0;
    m_Bullets.spawn.count = 0;
    m_Bullets.spawn.animated = true;
    m_Bullets.spawn.collidable = true;
    m_Bullets.spawn.trail = false;
}

void Bullets_SetOrigin(const uint8_t player, const MATH16_VECTOR center)
{
    ASSERT(player < 2);
    m_Bullets.spawn.player = player;
    m_Bullets.spawn.center = center;
}

void Bullets_SetPlayer(const uint8_t player)
{
    ASSERT(player < 2);
    m_Bullets.spawn.player = player;
}

void Bullets_SetCenterX(const int16_t x)
{
    m_Bullets.spawn.center.x = x;
}

void Bullets_SetCenterY(const int16_t y)
{
    m_Bullets.spawn.center.y = y;
}

void Bullets_SetType(const BULLET_TYPE type)
{
    m_Bullets.spawn.type = type;
}

void Bullets_SetPattern(const BULLET_PATTERN pattern)
{
    m_Bullets.spawn.pattern = pattern;
}

void Bullets_SetSpeed(const uint8_t speed)
{
    m_Bullets.spawn.speed = speed;
}

void Bullets_SetAngle(const uint8_t angle)
{
    m_Bullets.spawn.angle = angle;
}

void Bullets_AdvanceAngle(const int8_t delta)
{
    m_Bullets.spawn.angle += delta;
}

void Bullets_ReverseAngle(void)
{
    m_Bullets.spawn.angle = (uint8_t)-m_Bullets.spawn.angle;
}

void Bullets_AdvanceSpeed(const int8_t delta)
{
    m_Bullets.spawn.speed = (uint8_t)(m_Bullets.spawn.speed + delta);
}

void Bullets_SetCount(const uint8_t count)
{
    m_Bullets.spawn.count = count;
}

void Bullets_SetGravity(void)
{
    m_Bullets.spawn.acceleration = 128;
}

void Bullets_SetAnimated(const bool animated)
{
    m_Bullets.spawn.animated = animated;
}

void Bullets_SetTrail(const bool trail)
{
    m_Bullets.spawn.trail = trail;
}

void Bullets_SetImage(const uint8_t source_player, const BULLET_IMAGE image)
{
    ASSERT(source_player < 2);
    m_Bullets.spawn.picture.player = source_player;
    m_Bullets.spawn.picture.kind = image;
}

void Bullets_Add(
    const uint8_t source_player, RANDOM *const random, const uint8_t base_speed,
    const uint8_t round_speed, const int16_t foreground_shift[2])
{
    ASSERT(source_player < 2);
    BULLET_SPAWN *const spawn = &m_Bullets.spawn;
    if (spawn->center.y <= -128 || spawn->center.y >= 6016
        || spawn->center.x <= -128 || spawn->center.x >= 4736) {
        return;
    }
    uint8_t state = spawn->type;
    bool accelerate = false;
    switch (spawn->type) {
    case BULLET_ACCELERATING_PELLET:
        accelerate = true;
        state = BULLET_PELLET;
        break;
    case BULLET_ACCELERATING_STANDARD:
        accelerate = true;
        [[fallthrough]];
    case BULLET_STANDARD:
        Bullets_SetImage(source_player, BULLET_IMAGE_STANDARD);
        state = BULLET_STANDARD;
        break;
    case BULLET_ACCELERATING_CUSTOM:
        accelerate = true;
        [[fallthrough]];
    case BULLET_CUSTOM:
        state = BULLET_STANDARD;
        break;
    default:
        break;
    }
    const uint8_t original_speed = spawn->speed;
    spawn->speed += base_speed;
    spawn->speed = spawn->speed < 16 ? 16
        : spawn->speed > 128         ? 128
                                     : spawn->speed;
    int16_t group_index = 0;
    for (size_t i = 0; i < ARRAY_SIZE(m_Bullets.slots); i++) {
        BULLET *const bullet = &m_Bullets.slots[i];
        if (bullet->state != 0) {
            continue;
        }
        bullet->state = state;
        bullet->age = 0;
        bullet->center = spawn->center;
        bullet->player = spawn->player;
        bullet->pattern_next = spawn->pattern;
        bullet->picture = spawn->picture;
        bullet->animated = spawn->animated;
        bullet->collidable = spawn->collidable;
        bullet->trail = spawn->trail;
        if (bullet->trail) {
            bullet->trail_index = m_Bullets.trail_cursor++;
            if (m_Bullets.trail_cursor >= 48) {
                m_Bullets.trail_cursor = 0;
            }
            for (size_t point = 0; point < 6; point++) {
                m_Bullets.trails[bullet->trail_index].points[point] =
                    spawn->center;
            }
        }
        bullet->acceleration = accelerate ? spawn->acceleration : 0;
        if (state == BULLET_TRANSFER) {
            const int16_t origin = Math16_Wrap(
                16 + spawn->player * 320 + Math16_ToPixel(spawn->center.x)
                + foreground_shift[spawn->player]);
            bullet->target_x = Random_RingU16(random) % 4608;
            const uint8_t other = spawn->player ^ 1;
            const int16_t target = Math16_Wrap(
                16 + other * 320 + Math16_ToPixel(bullet->target_x)
                + foreground_shift[other]);
            const int16_t y = Random_RingU16(random) & 255;
            bullet->velocity = Math16_Aim(
                (MATH16_VECTOR) { Math16_Wrap(origin * 16), bullet->center.y },
                (MATH16_VECTOR) { Math16_Wrap(target * 16), y },
                70 + round_speed / 3, 0);
            bullet->target_origin_x =
                Math16_Wrap((target - 16 - spawn->player * 320) * 16);
            bullet->angle_next = spawn->angle;
            bullet->speed_next = spawn->speed;
            break;
        }
        const bool done = M_Group(random, group_index);
        bullet->velocity = spawn->velocity;
        bullet->angle_next = m_Bullets.group_angle;
        bullet->speed_next = spawn->speed;
        if (state == BULLET_CLOUD) {
            bullet->cloud_cel = 0;
        }
        if (done) {
            break;
        }
        group_index++;
    }
    spawn->speed = original_speed;
}

void Bullets_Update(RANDOM *const random, const BULLET_INPUT *const input)
{
    for (size_t i = 0; i < ARRAY_SIZE(m_Bullets.slots); i++) {
        BULLET *const bullet = &m_Bullets.slots[i];
        if (bullet->state == 0 || bullet->state >= 5) {
            continue;
        }
        bullet->age++;
        if (bullet->state == BULLET_CLOUD) {
            if ((bullet->age & 3) == 0) {
                if (bullet->cloud_cel + 1 >= 3) {
                    bullet->state = BULLET_PELLET;
                } else {
                    bullet->cloud_cel++;
                }
            }
            continue;
        }
        int16_t x = Math16_Wrap(bullet->center.x + bullet->velocity.x);
        if (bullet->state != BULLET_TRANSFER) {
            if (input->bombs[bullet->player]
                || input->damage_all[bullet->player]) {
                bullet->state = 0;
                continue;
            }
            if (bullet->trail) {
                x = x < -128 ? -128 : x > 4736 ? 4736 : x;
                if (M_Trail(
                        &m_Bullets.trails[bullet->trail_index], true,
                        bullet->center.x, 4736)) {
                    bullet->state = 0;
                    continue;
                }
            } else if (x <= -128 || x >= 4736) {
                bullet->state = 0;
                continue;
            }
        } else if (
            bullet->player == 0 ? x >= bullet->target_origin_x
                                : x <= bullet->target_origin_x) {
            bullet->state = BULLET_CLOUD;
            bullet->player ^= 1;
            bullet->center = (MATH16_VECTOR) { bullet->target_x, 32 };
            bullet->speed_next += 8;
            m_Bullets.spawn.count = 0;
            M_AddNext(bullet, random, input);
            bullet->state = 0;
            continue;
        }
        bullet->center.x = x;
        const int16_t y = Math16_Wrap(bullet->center.y + bullet->velocity.y);
        if (bullet->trail) {
            if (M_Trail(
                    &m_Bullets.trails[bullet->trail_index], false,
                    bullet->center.y, 6016)) {
                bullet->state = 0;
                continue;
            }
        } else if (y <= -128 || y >= 6016) {
            bullet->state = 0;
            continue;
        }
        bullet->center.y = y;
        if (bullet->acceleration == 128 && bullet->velocity.y < 80) {
            bullet->velocity.y = Math16_Wrap(bullet->velocity.y + 1);
        }
        if (bullet->state == BULLET_PELLET
            && Combat_CheckPellet(
                bullet->player, bullet->center, random, &input->frame)) {
            if (!input->blocks_transfer[bullet->player ^ 1]) {
                bullet->state = BULLET_TRANSFER;
                bullet->pattern_next = BULLET_RANDOM_AIMED;
                bullet->angle_next = 0;
                M_AddNext(bullet, random, input);
            }
            bullet->state = 0;
            continue;
        }
        if (bullet->state != BULLET_TRANSFER && bullet->collidable) {
            Collision_MarkColumn(bullet->player, bullet->center, 1);
        }
    }
}

void Bullets_Draw(
    const BULLET_IMAGES *const images, const int16_t foreground_shift[2])
{
    for (size_t i = 0; i < ARRAY_SIZE(m_Bullets.slots); i++) {
        const BULLET *const bullet = &m_Bullets.slots[i];
        if (bullet->state != BULLET_STANDARD) {
            continue;
        }
        if (bullet->trail) {
            for (int16_t point = 5; point > 0; point -= 2) {
                const MATH16_VECTOR center =
                    m_Bullets.trails[bullet->trail_index].points[point];
                const SPRITE_VIEW sprite =
                    M_Sprite(images, bullet->picture, (point + 1) / 2);
                Draw_BattleSprite(
                    &sprite, nullptr,
                    M_Left(bullet, center, foreground_shift, 8),
                    Math16_ToPixel(center.y) + 8, -1, DRAW_REPLACE, 0xffff);
            }
        }
        const SPRITE_VIEW sprite = M_Sprite(
            images, bullet->picture, bullet->animated ? bullet->age % 4 : 0);
        Draw_BattleSprite(
            &sprite, nullptr,
            M_Left(bullet, bullet->center, foreground_shift, 8),
            Math16_ToPixel(bullet->center.y) + 8, -1, DRAW_REPLACE, 0xffff);
    }
    const CLIP clip = { 0, 0, 639, 399 };
    for (size_t i = 0; i < ARRAY_SIZE(m_Bullets.slots); i++) {
        const BULLET *const bullet = &m_Bullets.slots[i];
        if (bullet->state != BULLET_CLOUD) {
            continue;
        }
        ASSERT(images->frame->width == 640 && images->frame->height == 48);
        ASSERT(bullet->cloud_cel < 3);
        const SPRITE_VIEW sprite = {
            .pixels = images->frame->pixels + 528 + bullet->cloud_cel * 32,
            .width = 32,
            .height = 16,
            .stride = 1280,
        };
        Draw_BattleSprite(
            &sprite, &clip,
            M_Left(bullet, bullet->center, foreground_shift, 16),
            Math16_ToPixel(bullet->center.y), 15, DRAW_REPLACE, 0xffff);
    }
    for (size_t i = 0; i < ARRAY_SIZE(m_Bullets.slots); i++) {
        const BULLET *const bullet = &m_Bullets.slots[i];
        if ((bullet->state & 1) != 0) {
            const int16_t top = Math16_ToPixel(bullet->center.y);
            Draw_Pellet(
                M_Left(bullet, bullet->center, foreground_shift, 4),
                top / 2 - (top % 2 < 0) + 6,
                bullet->state == BULLET_PELLET ? 0 : 1);
        }
    }
}
