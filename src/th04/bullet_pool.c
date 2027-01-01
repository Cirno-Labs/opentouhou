#include "th04/bullet_pool.h"

#include "th04/background.h"
#include "th04/display/draw.h"
#include "th04/display/patterns.h"
#include "th04/display/video.h"
#include "th04/hud.h"
#include "th04/performance.h"
#include "th04/point_number_pool.h"
#include "th04/score.h"
#include "th04/spark_pool.h"
#include "th04/transition.h"

#include "core/base/assert.h"
#include "core/base/utils.h"
#include "pc98/zun/random.h"

#include <string.h>

#define PELLET_CAPACITY 240
#define BULLET_CAPACITY 440
#define GATHER_CAPACITY 16

typedef enum { ENTITY_FREE, ENTITY_ALIVE, ENTITY_REMOVE } ENTITY_FLAG;

typedef enum {
    SPAWN_GRAZEABLE,
    SPAWN_GRAZED,
    SPAWN_ACTIVE,
    SPAWN_BACKWARDS,
    SPAWN_FORWARDS,
    SPAWN_CLOUD_END = 20,
} SPAWN_FLAG;

typedef enum {
    MOVE_DECELERATE,
    MOVE_SPECIAL,
    MOVE_REGULAR,
    MOVE_DECAY = 4,
    MOVE_DECAY_END = 20,
} MOVE_FLAG;

typedef struct {
    uint8_t flag;
    uint8_t age;
    MATH16_VECTOR position;
    MATH16_VECTOR previous;
    MATH16_VECTOR velocity;
    uint8_t group;
    uint8_t unused;
    uint8_t speed;
    uint8_t angle;
    uint8_t spawn_flag;
    uint8_t move_flag;
    uint8_t motion;
    uint8_t final_speed;
    uint8_t time;
    uint8_t delta;
    int16_t pattern;
} BULLET;

typedef struct {
    uint8_t flag;
    uint8_t color;
    MATH16_VECTOR position;
    MATH16_VECTOR previous;
    MATH16_VECTOR velocity;
    int16_t radius;
    int16_t points;
    uint8_t angle;
    uint8_t angle_delta;
    BULLET_TEMPLATE template;
    int16_t previous_radius;
    int16_t radius_delta;
} GATHER;

typedef struct {
    uint16_t first;
    uint16_t second;
} PELLET;

typedef struct {
    BULLET_POOL view;
    BULLET slots[BULLET_CAPACITY];
    GATHER gathers[GATHER_CAPACITY + 2];
    PELLET pellets[PELLET_CAPACITY];
    uint16_t pellet_count;
    uint8_t spread;
    uint8_t angle;
    uint8_t rank;
    bool turbo;
    bool fixed_speed;
    bool active;
    bool draw_ready;
    const BFNT_PATTERN_BANK *small;
    const BFNT_PATTERN_BANK *large;
    const BFNT_PATTERN_BANK *hero;
} BULLET_STATE;

static BULLET_STATE m_Bullets;

const BULLET_POOL *const g_BulletPool = &m_Bullets.view;

static void M_RequireActive(void)
{
    ASSERT(m_Bullets.active);
}

static bool M_Inside(const MATH16_VECTOR point, const int16_t radius)
{
    return point.x > -radius && point.x < 6144 + radius && point.y > -radius
        && point.y < 5888 + radius;
}

static bool M_Overlap(const MATH16_VECTOR a, const MATH16_VECTOR b)
{
    return (uint16_t)(a.x - b.x + 64) <= 128
        && (uint16_t)(a.y - b.y + 64) <= 128;
}

static void M_Move(BULLET *const bullet)
{
    bullet->previous = bullet->position;
    bullet->position.x = Math16_Wrap(bullet->position.x + bullet->velocity.x);
    bullet->position.y = Math16_Wrap(bullet->position.y + bullet->velocity.y);
}

static void M_SetVelocity(BULLET *const bullet)
{
    bullet->velocity = Math16_ToVector(bullet->speed, bullet->angle);
}

static int16_t M_Top(const int16_t y, const bool scroll_active)
{
    int16_t top = Math16_ToPixel(y);
    if (scroll_active) {
        top = Math16_Wrap(top + g_Background->scroll_line);
    }
    if (top < 0) {
        top += 400;
    } else if (top >= 400) {
        top -= 400;
    }
    return top;
}

static void M_AddGather(const bool only)
{
    for (size_t i = 0; i < GATHER_CAPACITY; i++) {
        GATHER *const gather = &m_Bullets.gathers[i];
        if (gather->flag != ENTITY_FREE) {
            continue;
        }
        gather->flag = ENTITY_ALIVE;
        if (only) {
            gather->template.spawn_type = BULLET_GATHER_ONLY;
        } else {
            gather->template = m_Bullets.view.template;
        }
        const GATHER_TEMPLATE *const value = &m_Bullets.view.gather_template;
        gather->position = value->center;
        gather->velocity = value->velocity;
        gather->radius = value->radius;
        gather->previous_radius = value->radius;
        gather->radius_delta = value->radius / 32;
        gather->points = value->ring_points;
        gather->color = value->color;
        gather->angle = 0;
        gather->angle_delta = value->angle_delta;
        return;
    }
}

static void M_Group(
    const uint16_t index, const MATH16_VECTOR player, bool *const complete)
{
    BULLET_TEMPLATE *const value = &m_Bullets.view.template;
    int16_t offset = 0;
    uint8_t speed = value->speed;
    bool aim = true;
    *complete = false;
    switch (value->group) {
    case BULLET_SPREAD:
    case BULLET_SPREAD_AIMED:
        if ((value->count & 1) != 0) {
            if (index == 0) {
                m_Bullets.spread = 0;
            } else if ((index & 1) != 0) {
                m_Bullets.spread = (uint8_t)(m_Bullets.spread + value->delta);
                offset = 256 - m_Bullets.spread;
            } else {
                offset = m_Bullets.spread;
            }
        } else if (index == 0) {
            m_Bullets.spread = value->delta / 2;
            offset = m_Bullets.spread;
        } else if ((index & 1) != 0) {
            offset = 256 - m_Bullets.spread;
        } else {
            m_Bullets.spread = (uint8_t)(m_Bullets.spread + value->delta);
            offset = m_Bullets.spread;
        }
        *complete = (int16_t)index >= (int16_t)value->count - 1;
        aim = value->group == BULLET_SPREAD_AIMED;
        break;
    case BULLET_RING:
    case BULLET_RING_AIMED: {
        // Easy's tuning can leave a ring with no bullets. The original then
        // divides by zero and quits; like th05, this fires one bullet.
        const uint8_t count = value->count == 0 ? 1 : value->count;
        offset = Math16_Wrap(index * 256) / count;
        *complete = (int16_t)index >= (int16_t)count - 1;
        aim = value->group == BULLET_RING_AIMED;
        break;
    }
    case BULLET_FORCE_RANDOM:
    case BULLET_RANDOM:
    case BULLET_RANDOM_SPEED:
        offset = Math16_Wrap(Random_RingU16());
        if (value->group == BULLET_RANDOM_SPEED) {
            speed = (uint8_t)(speed + (Random_RingU16() & 31));
        }
        *complete = value->group == BULLET_FORCE_RANDOM
            || (int16_t)index >= (int16_t)value->count - 1;
        aim = false;
        break;
    case BULLET_RANDOM_AIMED:
        offset = (int16_t)(Random_RingU16() & 31) - 16;
        *complete = (int16_t)index >= (int16_t)value->count - 1;
        break;
    case BULLET_SINGLE:
    case BULLET_FORCE_SINGLE:
        aim = false;
        *complete = true;
        break;
    case BULLET_SINGLE_AIMED:
    case BULLET_FORCE_AIMED:
        *complete = true;
        break;
    case BULLET_STACK:
    case BULLET_STACK_AIMED:
        speed = (uint8_t)(speed + value->delta * index);
        *complete =
            (int16_t)index >= (int16_t)value->count - 1 || value->speed >= 160;
        aim = value->group == BULLET_STACK_AIMED;
        break;
    }
    if (aim) {
        offset = Math16_Wrap(
            offset
            + Math16_AngleAbs32(
                Math16_Wrap(player.y - value->origin.y),
                Math16_Wrap(player.x - value->origin.x)));
    }
    value->velocity = Math16_ToVector(speed, (uint8_t)(offset + value->angle));
    m_Bullets.angle = (uint8_t)(offset + value->angle);
}

static bool M_ClipTemplate(const MATH16_VECTOR player, bool *const player_hit)
{
    BULLET_TEMPLATE *const value = &m_Bullets.view.template;
    if ((m_Bullets.view.clear_time != 0 && m_Bullets.view.clear_time <= 17)
        || !M_Inside(value->origin, 128)) {
        return true;
    }
    if (M_Overlap(value->origin, player)) {
        *player_hit = true;
        return true;
    }
    if (!m_Bullets.fixed_speed) {
        value->speed /= 2;
        const int16_t delta =
            Math16_Wrap(value->speed * Performance_GetValue()) / 16;
        value->speed = (uint8_t)(value->speed + delta);
        if (value->speed > 128) {
            value->speed = 128;
        } else if (value->speed < 8) {
            value->speed = 8;
        }
    }
    return false;
}

static RESULT M_AddRaw(
    const MATH16_VECTOR player, const bool special, bool *const player_hit)
{
    BULLET_TEMPLATE *const value = &m_Bullets.view.template;
    if (!special && value->spawn_type == BULLET_GATHER_PELLET) {
        GATHER_TEMPLATE *const gather = &m_Bullets.view.gather_template;
        gather->center = value->origin;
        memset(&gather->velocity, 0, sizeof(gather->velocity));
        gather->radius = 1024;
        gather->angle_delta = 2;
        gather->color = 9;
        gather->ring_points = 8;
        value->spawn_type = BULLET_PELLET;
        M_AddGather(false);
        return OK;
    }
    if (M_ClipTemplate(player, player_hit)) {
        return OK;
    }
    uint8_t spawn = SPAWN_GRAZEABLE;
    if (value->spawn_type == BULLET_CLOUD_BACKWARDS) {
        spawn = SPAWN_BACKWARDS;
    } else if (value->spawn_type == BULLET_CLOUD_FORWARDS) {
        spawn = SPAWN_FORWARDS;
    }
    const size_t first =
        value->spawn_type == BULLET_PELLET ? 0 : PELLET_CAPACITY;
    const size_t end = first == 0 ? PELLET_CAPACITY : BULLET_CAPACITY;
    uint8_t move = MOVE_REGULAR;
    if ((value->speed < 64 || m_Bullets.view.clear_time != 0)
        && value->group != BULLET_STACK && value->group != BULLET_STACK_AIMED) {
        move = MOVE_DECELERATE;
    }
    uint16_t index = 0;
    for (size_t i = end; i > first; i--) {
        BULLET *const bullet = &m_Bullets.slots[i - 1];
        if (bullet->flag != ENTITY_FREE) {
            continue;
        }
        bullet->flag = ENTITY_ALIVE;
        if (special) {
            bullet->move_flag = MOVE_SPECIAL;
            bullet->motion = value->special_motion;
            bullet->time = 0;
            bullet->delta = m_Bullets.view.special_angle;
        } else {
            bullet->move_flag = move;
            bullet->time = 32;
            bullet->delta = (uint8_t)(72 - value->speed);
        }
        bullet->age = 0;
        bullet->position = value->origin;
        bullet->group = value->group;
        bullet->pattern = value->pattern;
        bullet->spawn_flag = spawn;
        bool complete;
        M_Group(index, player, &complete);
        if (value->pattern >= 76) {
            bullet->pattern += ((m_Bullets.angle + 3) % 128) / 8;
        }
        bullet->velocity = value->velocity;
        bullet->angle = m_Bullets.angle;
        bullet->final_speed = value->speed;
        bullet->speed = value->speed;
        if (complete) {
            break;
        }
        index++;
    }
    return OK;
}

static void M_Turn(BULLET *const bullet, const bool horizontal)
{
    bullet->time++;
    bullet->angle =
        (uint8_t)(horizontal ? 128 - bullet->angle : -bullet->angle);
    if (bullet->time >= m_Bullets.view.special_control) {
        bullet->move_flag = MOVE_REGULAR;
    }
    M_SetVelocity(bullet);
}

static void M_Special(
    BULLET *const bullet, const MATH16_VECTOR player, const uint16_t frame)
{
    switch (bullet->motion) {
    case BULLET_TURN_AIMED:
    case BULLET_TURN:
        if (bullet->speed != 0) {
            M_SetVelocity(bullet);
            bullet->speed--;
        } else {
            bullet->time++;
            if (bullet->motion == BULLET_TURN_AIMED) {
                bullet->angle = Math16_AngleAbs32(
                    Math16_Wrap(player.y - bullet->position.y),
                    Math16_Wrap(player.x - bullet->position.x));
            } else {
                bullet->angle = (uint8_t)(bullet->angle + bullet->delta);
            }
            bullet->speed = bullet->final_speed;
            if (bullet->time >= m_Bullets.view.special_control) {
                bullet->move_flag = MOVE_REGULAR;
            }
            M_SetVelocity(bullet);
        }
        break;
    case BULLET_ACCELERATE:
        M_SetVelocity(bullet);
        bullet->speed =
            (uint8_t)(bullet->speed + m_Bullets.view.special_control);
        break;
    case BULLET_TURN_TO_ANGLE:
        if (bullet->speed != 0) {
            M_SetVelocity(bullet);
            bullet->speed = bullet->speed > 1 ? bullet->speed - 2 : 0;
            if (bullet->speed < 32) {
                const int8_t delta =
                    (int8_t)(uint8_t)(bullet->delta - bullet->angle);
                bullet->angle = (uint8_t)(bullet->angle + delta / 4);
            }
        } else {
            bullet->angle = bullet->delta;
            bullet->speed = bullet->final_speed;
            bullet->move_flag = MOVE_REGULAR;
            M_SetVelocity(bullet);
        }
        break;
    case BULLET_BOUNCE_X:
    case BULLET_BOUNCE_Y:
    case BULLET_BOUNCE_XY:
    case BULLET_BOUNCE_X_TOP:
        if (bullet->motion != BULLET_BOUNCE_Y
            && (bullet->position.x <= 0 || bullet->position.x >= 6144)) {
            M_Turn(bullet, true);
        }
        if (bullet->motion != BULLET_BOUNCE_X
            && (bullet->position.y <= 0
                || (bullet->motion != BULLET_BOUNCE_X_TOP
                    && bullet->position.y >= 5888))) {
            M_Turn(bullet, false);
        }
        break;
    case BULLET_GRAVITY:
        if ((frame & 1) != 0) {
            bullet->velocity.y = Math16_Wrap(
                bullet->velocity.y + m_Bullets.view.special_control);
        }
        break;
    }
}

static void M_Zap(void)
{
    const uint8_t pattern = (uint8_t)(72 + m_Bullets.view.zap / 4);
    uint16_t reward = 1;
    uint16_t step = 1;
    const uint16_t cap = m_Bullets.rank == 0 //
        ? 1000
        : m_Bullets.rank == 4 //
            ? 2000
            : 1600;
    uint32_t bonus = 0;
    for (size_t i = BULLET_CAPACITY; i != 0; i--) {
        BULLET *const bullet = &m_Bullets.slots[i - 1];
        if (bullet->flag != ENTITY_ALIVE) {
            continue;
        }
        memset(&bullet->velocity, 0, sizeof(bullet->velocity));
        M_Move(bullet);
        if (pattern < 76) {
            bullet->pattern = pattern;
            continue;
        }
        bonus += reward;
        Score_Add(reward);
        PointNumberPool_Add(bullet->position, reward, false, false);
        reward = (uint16_t)(reward + step);
        step = (uint16_t)(step + 3);
        if (reward > cap) {
            reward = cap;
        }
        bullet->flag = ENTITY_REMOVE;
    }
    Transition_SetBonus(bonus);
    if (bonus != 0) {
        Transition_ShowPopup(TRANSITION_POPUP_BONUS);
    }
    m_Bullets.view.zap++;
    if (pattern >= 76) {
        m_Bullets.view.zap = 0;
    }
}

static void M_ColorByte(
    const uint16_t address, const uint8_t mask, const uint8_t color)
{
    for (size_t bit = 0; bit < 8; bit++) {
        if ((mask & (0x80u >> bit)) != 0) {
            Video_WritePixel(((uint32_t)address & 32767) * 8 + bit, 0, color);
        }
    }
}

static void M_DrawPellets(void)
{
    for (size_t i = 0; i < m_Bullets.pellet_count; i++) {
        PELLET *const pellet = &m_Bullets.pellets[i];
        const int16_t left = Math16_Wrap(pellet->first);
        const int16_t top = Math16_Wrap(pellet->second);
        Draw_Pellet(left, top, false, 15);
        const uint16_t shifted = (uint16_t)((uint16_t)top << 6);
        uint16_t address = (uint16_t)((left >> 3) + shifted + (shifted >> 2));
        for (size_t row = 0; row < 6; row++) {
            address = (uint16_t)(address + 80);
            if (address >= 32000) {
                address = (uint16_t)(address - 32000);
            }
        }
        address = (uint16_t)(address - 240);
        if ((address & 0x8000) != 0) {
            address = (uint16_t)(address + 32000);
        }
        pellet->first = address;
        pellet->second = ((uint16_t)left & 7) * 8;
    }
    const uint8_t *const rows = Patterns_GetPelletRows(true);
    for (size_t i = 0; i < m_Bullets.pellet_count; i++) {
        const PELLET *const pellet = &m_Bullets.pellets[i];
        uint16_t address = pellet->first;
        const uint8_t shift = pellet->second / 8;
        for (size_t row = 0; row < 5; row++) {
            const uint8_t bits = rows[row == 0 ? 0 : row - 1];
            const uint16_t mask =
                (uint16_t)((bits >> shift)
                           | ((uint16_t)(uint8_t)(bits << (8 - shift)) << 8));
            M_ColorByte(address, (uint8_t)mask, 9);
            M_ColorByte((uint16_t)(address + 1), mask >> 8, 9);
            address = (uint16_t)(address + 80);
            if (address >= 32000) {
                address = (uint16_t)(address - 32000);
            }
        }
    }
}

static void M_DrawBullet(const BULLET *const bullet, const bool scroll_active)
{
    const uint16_t pattern = (uint16_t)bullet->pattern;
    ASSERT(pattern < 3 || pattern >= 28);
    Draw_PackedTinyPattern(
        pattern < 3 ? m_Bullets.hero : m_Bullets.small,
        pattern < 3 ? pattern : pattern - 28,
        Math16_Wrap(Math16_ToPixel(bullet->position.x) + 24),
        M_Top(Math16_Wrap(bullet->position.y + 128), scroll_active), 16);
}

void BulletPool_Begin(
    const uint8_t rank, const bool turbo,
    const BFNT_PATTERN_BANK *const small_patterns,
    const BFNT_PATTERN_BANK *const large_patterns,
    const BFNT_PATTERN_BANK *const hero_patterns)
{
    ASSERT(rank < 5 && small_patterns != nullptr && large_patterns != nullptr);
    ASSERT(
        small_patterns->width == 16 && small_patterns->height == 16
        && small_patterns->count >= 88 && small_patterns->bytes != nullptr);
    ASSERT(
        large_patterns->width == 32 && large_patterns->height == 32
        && large_patterns->count >= 24 && large_patterns->bytes != nullptr);
    ASSERT(
        hero_patterns != nullptr && hero_patterns->width == 32
        && hero_patterns->height == 48 && hero_patterns->count >= 3
        && hero_patterns->bytes != nullptr);
    memset(&m_Bullets, 0, sizeof(m_Bullets));
    m_Bullets.rank = rank;
    m_Bullets.turbo = turbo;
    m_Bullets.small = small_patterns;
    m_Bullets.large = large_patterns;
    m_Bullets.hero = hero_patterns;
    m_Bullets.active = true;
}

void BulletPool_End(void)
{
    memset(&m_Bullets, 0, sizeof(m_Bullets));
}

void BulletPool_ResetStage(void)
{
    M_RequireActive();
    memset(m_Bullets.slots, 0, sizeof(m_Bullets.slots));
    memset(m_Bullets.gathers, 0, GATHER_CAPACITY * sizeof(*m_Bullets.gathers));
    m_Bullets.view.zap = 0;
    m_Bullets.view.graze = 0;
    GATHER_TEMPLATE *const value = &m_Bullets.view.gather_template;
    memset(&value->velocity, 0, sizeof(value->velocity));
    value->radius = 1024;
    value->ring_points = 8;
    value->color = 9;
    value->angle_delta = 2;
}

void BulletPool_SetTemplate(const BULLET_TEMPLATE *const value)
{
    M_RequireActive();
    m_Bullets.view.template = *value;
}

void BulletPool_SetGatherTemplate(const GATHER_TEMPLATE *const value)
{
    M_RequireActive();
    m_Bullets.view.gather_template = *value;
}

void BulletPool_SetSpecialAngle(const uint8_t value)
{
    M_RequireActive();
    m_Bullets.view.special_angle = value;
}

void BulletPool_SetSpecialControl(const uint8_t value)
{
    M_RequireActive();
    m_Bullets.view.special_control = value;
}

void BulletPool_TuneTemplate(void)
{
    M_RequireActive();
    BULLET_TEMPLATE *const value = &m_Bullets.view.template;
    const uint8_t performance = Performance_GetValue();
    switch (value->group) {
    case BULLET_STACK:
    case BULLET_STACK_AIMED:
        if (performance >= 24) {
            value->count++;
        } else if (performance <= 6 && value->count >= 2) {
            value->count--;
        }
        break;
    case BULLET_SPREAD:
    case BULLET_SPREAD_AIMED:
        if (performance >= 24) {
            value->count = (uint8_t)(value->count + 2);
        } else if (performance <= 6 && value->count >= 3) {
            value->count = (uint8_t)(value->count - 2);
        }
        break;
    case BULLET_RING:
    case BULLET_RING_AIMED:
        if (performance >= 24) {
            value->count = (uint8_t)(value->count + 4);
        } else if (performance >= 20) {
            value->count = (uint8_t)(value->count + 2);
        } else if (value->count >= 5) {
            if (performance <= 10) {
                value->count = (uint8_t)(value->count - 2);
            }
            if (performance <= 4) {
                value->count = (uint8_t)(value->count - 4);
            }
        }
        break;
    }
    if (m_Bullets.rank == 0) {
        switch (value->group) {
        case BULLET_STACK:
        case BULLET_STACK_AIMED:
            value->delta = (uint8_t)(value->delta - value->delta / 4);
            if (value->count >= 2) {
                value->count--;
            }
            break;
        case BULLET_SPREAD:
        case BULLET_SPREAD_AIMED:
            if (value->count >= 3) {
                value->count = (uint8_t)(value->count - 2);
            }
            break;
        case BULLET_RANDOM:
        case BULLET_RING:
        case BULLET_RING_AIMED:
            value->count /= 2;
            break;
        }
    } else if (m_Bullets.rank == 2 || m_Bullets.rank == 3) {
        const bool lunatic = m_Bullets.rank == 3;
        switch (value->group) {
        case BULLET_SINGLE:
        case BULLET_SINGLE_AIMED:
            if (lunatic) {
                value->group = value->group == BULLET_SINGLE
                    ? BULLET_SPREAD
                    : BULLET_SPREAD_AIMED;
                value->count = 3;
                value->delta = 6;
            } else {
                value->group = value->group == BULLET_SINGLE
                    ? BULLET_STACK
                    : BULLET_STACK_AIMED;
                value->count = 2;
                value->delta = 6;
            }
            break;
        case BULLET_STACK:
        case BULLET_STACK_AIMED:
            value->delta = (uint8_t)(value->delta + value->delta / 2);
            if (lunatic) {
                value->count++;
            }
            break;
        case BULLET_SPREAD:
        case BULLET_SPREAD_AIMED:
            value->count = (uint8_t)(value->count + (lunatic ? 4 : 2));
            break;
        case BULLET_RING:
        case BULLET_RING_AIMED:
            value->count = (uint8_t)(value->count * (lunatic ? 2 : 3));
            if (!lunatic) {
                value->count /= 2;
            }
            if (value->count > 48) {
                value->count = 48;
            }
            break;
        case BULLET_RANDOM:
        case BULLET_RANDOM_SPEED:
            value->count =
                (uint8_t)(value->count
                          + (lunatic ? value->count : value->count / 2));
            break;
        }
    }
}

RESULT BulletPool_Add(
    const MATH16_VECTOR player, const bool special, const bool fixed_speed,
    bool *const player_hit)
{
    M_RequireActive();
    ASSERT(player_hit != nullptr);
    if (fixed_speed) {
        m_Bullets.fixed_speed = true;
    }
    if (m_Bullets.view.zap == 0) {
        const uint8_t speed = m_Bullets.view.template.speed;
        const uint8_t count = m_Bullets.view.template.count;
        MUST(M_AddRaw(player, special, player_hit));
        m_Bullets.view.template.speed = speed;
        if (!special && m_Bullets.rank == 0) {
            m_Bullets.view.template.count = count;
        }
    }
    if (fixed_speed) {
        m_Bullets.fixed_speed = false;
    }
    return OK;
}

void BulletPool_Clear(void)
{
    M_RequireActive();
    if (m_Bullets.view.clear_time < 20) {
        m_Bullets.view.clear_time = 20;
    }
}

void BulletPool_SetClearTime(const uint8_t frames)
{
    M_RequireActive();
    m_Bullets.view.clear_time = frames;
}

void BulletPool_SetZap(const uint8_t value)
{
    M_RequireActive();
    m_Bullets.view.zap = value;
}

void BulletPool_Update(
    const MATH16_VECTOR player, const uint8_t invincibility,
    const uint16_t frame, const bool scroll_active, bool *const player_hit,
    uint8_t *const slowdown)
{
    M_RequireActive();
    ASSERT(player_hit != nullptr && slowdown != nullptr);
    m_Bullets.pellet_count = 0;
    m_Bullets.draw_ready = true;
    if (m_Bullets.view.zap != 0) {
        M_Zap();
    } else {
        uint16_t seen = 0;
        for (size_t i = BULLET_CAPACITY; i != 0; i--) {
            BULLET *const bullet = &m_Bullets.slots[i - 1];
            if (bullet->flag == ENTITY_FREE) {
                continue;
            }
            if (bullet->flag == ENTITY_REMOVE) {
                bullet->flag = ENTITY_FREE;
                continue;
            }
            seen++;
            if (m_Bullets.view.clear_time != 0) {
                if (bullet->move_flag < MOVE_DECAY) {
                    bullet->move_flag = MOVE_DECAY;
                    bullet->pattern = i > PELLET_CAPACITY ? 112 : 108;
                    Score_Add(bullet->age != 0 ? 100 : 10);
                } else {
                    bullet->move_flag++;
                    if (bullet->move_flag >= MOVE_DECAY_END) {
                        M_Move(bullet);
                        bullet->flag = ENTITY_REMOVE;
                        continue;
                    }
                    if (bullet->move_flag % 4 == 0) {
                        bullet->pattern = Math16_Wrap(bullet->pattern + 1);
                    }
                }
            }
            bullet->age++;
            if (bullet->spawn_flag >= SPAWN_ACTIVE) {
                if (bullet->spawn_flag == SPAWN_ACTIVE) {
                    bullet->spawn_flag = SPAWN_GRAZEABLE;
                } else {
                    if (bullet->spawn_flag == SPAWN_BACKWARDS) {
                        bullet->previous = bullet->position;
                        bullet->position.x = Math16_Wrap(
                            bullet->position.x - bullet->velocity.x * 8);
                        bullet->position.y = Math16_Wrap(
                            bullet->position.y - bullet->velocity.y * 8);
                        bullet->spawn_flag = SPAWN_FORWARDS;
                    } else if (bullet->spawn_flag == SPAWN_FORWARDS) {
                        M_Move(bullet);
                    } else {
                        bullet->previous = bullet->position;
                        bullet->position.x = Math16_Wrap(
                            bullet->position.x + bullet->velocity.x / 3);
                        bullet->position.y = Math16_Wrap(
                            bullet->position.y + bullet->velocity.y / 3);
                    }
                    bullet->spawn_flag++;
                    if (bullet->spawn_flag >= SPAWN_CLOUD_END) {
                        bullet->spawn_flag = SPAWN_ACTIVE;
                    }
                    continue;
                }
            }
            if (bullet->move_flag == MOVE_SPECIAL) {
                M_Special(bullet, player, frame);
            } else if (bullet->move_flag == MOVE_DECELERATE) {
                bullet->time--;
                bullet->speed =
                    (uint8_t)(bullet->final_speed
                              + Math16_Wrap(bullet->time * bullet->delta) / 32);
                if (bullet->time == 0) {
                    bullet->speed = bullet->final_speed;
                    bullet->move_flag = MOVE_REGULAR;
                }
                M_SetVelocity(bullet);
            }
            M_Move(bullet);
            if (!M_Inside(bullet->position, 128)) {
                bullet->flag = ENTITY_REMOVE;
                continue;
            }
            if (m_Bullets.view.clear_time != 0) {
                continue;
            }
            const int16_t dx = Math16_Wrap(bullet->position.x - player.x);
            const int16_t dy = Math16_Wrap(bullet->position.y - player.y);
            if (invincibility == 0) {
                if (bullet->spawn_flag != SPAWN_GRAZEABLE) {
                    if (M_Overlap(bullet->position, player)) {
                        bullet->flag = ENTITY_REMOVE;
                        *player_hit = true;
                        continue;
                    }
                } else if (
                    (uint16_t)(dx + 256) <= 576
                    && (uint16_t)(dy + 352) <= 704) {
                    SparkPool_AddRandom(bullet->position, 32, 2);
                    bullet->spawn_flag = SPAWN_GRAZED;
                    if (m_Bullets.view.graze < 999) {
                        m_Bullets.view.graze++;
                        Hud_DrawGraze(m_Bullets.view.graze);
                        Score_AddGraze();
                    }
                }
            }
            if (i <= PELLET_CAPACITY) {
                PELLET *const pellet =
                    &m_Bullets.pellets[m_Bullets.pellet_count++];
                pellet->first = (uint16_t)Math16_Wrap(
                    Math16_ToPixel(bullet->position.x) + 28);
                pellet->second = (uint16_t)M_Top(
                    Math16_Wrap(bullet->position.y + 192), scroll_active);
            }
        }
        const uint16_t threshold =
            24 + Performance_GetValue() + m_Bullets.rank * 8;
        if (!m_Bullets.turbo && seen >= threshold && (frame & 1) == 0) {
            *slowdown = 2;
        }
    }
    if (m_Bullets.view.clear_time != 0) {
        m_Bullets.view.clear_time--;
    }
}

void BulletPool_AddGather(void)
{
    M_RequireActive();
    M_AddGather(false);
}

void BulletPool_AddGatherOnly(void)
{
    M_RequireActive();
    M_AddGather(true);
}

void BulletPool_AddGatherStack(
    const uint16_t frame, const uint8_t color0, const uint8_t color2)
{
    M_RequireActive();
    if (frame == 0) {
        m_Bullets.view.gather_template.color = color0;
    } else if (frame == 2) {
        m_Bullets.view.gather_template.color = color2;
    } else if (frame != 4) {
        return;
    }
    M_AddGather(true);
}

RESULT BulletPool_UpdateGathers(
    const MATH16_VECTOR player, bool *const player_hit)
{
    M_RequireActive();
    ASSERT(player_hit != nullptr);
    for (size_t i = 0; i < GATHER_CAPACITY; i++) {
        GATHER *const gather = &m_Bullets.gathers[i];
        if (gather->flag == ENTITY_FREE) {
            continue;
        }
        if (gather->flag >= ENTITY_REMOVE) {
            gather->flag = ENTITY_FREE;
            continue;
        }
        gather->previous = gather->position;
        gather->position.x =
            Math16_Wrap(gather->position.x + gather->velocity.x);
        gather->position.y =
            Math16_Wrap(gather->position.y + gather->velocity.y);
        gather->previous_radius = gather->radius;
        gather->radius = Math16_Wrap(gather->radius - gather->radius_delta);
        gather->angle = (uint8_t)(gather->angle + gather->angle_delta);
        if (gather->radius < 32) {
            gather->flag = ENTITY_REMOVE;
            if (gather->template.spawn_type != BULLET_GATHER_ONLY) {
                m_Bullets.view.template = gather->template;
                m_Bullets.view.template.origin = gather->position;
                MUST(BulletPool_Add(player, false, false, player_hit));
            }
        }
    }
    return OK;
}

void BulletPool_Invalidate(void)
{
    M_RequireActive();
    const bool decaying =
        m_Bullets.view.zap != 0 || m_Bullets.view.clear_time != 0;
    for (size_t i = 0; i < BULLET_CAPACITY; i++) {
        const BULLET *const bullet = &m_Bullets.slots[i];
        if (bullet->flag == ENTITY_FREE) {
            continue;
        }
        uint16_t size = !decaying && i < PELLET_CAPACITY ? 8 : 16;
        if ((decaying || i >= PELLET_CAPACITY)
            && bullet->spawn_flag > SPAWN_GRAZED) {
            size *= 2;
        }
        Background_Invalidate(bullet->previous, size, size);
    }
    for (size_t i = 0; i < GATHER_CAPACITY; i++) {
        const GATHER *const gather = &m_Bullets.gathers[i];
        if (gather->flag != ENTITY_FREE) {
            const uint16_t size =
                (uint16_t)(((uint16_t)gather->radius >> 3) + 16);
            Background_Invalidate(gather->previous, size, size);
        }
    }
}

void BulletPool_Draw(const bool scroll_active)
{
    M_RequireActive();
    ASSERT(m_Bullets.draw_ready);
    m_Bullets.draw_ready = false;
    for (size_t i = BULLET_CAPACITY; i > PELLET_CAPACITY; i--) {
        const BULLET *const bullet = &m_Bullets.slots[i - 1];
        if (bullet->flag != ENTITY_ALIVE) {
            continue;
        }
        if (bullet->spawn_flag <= SPAWN_BACKWARDS) {
            M_DrawBullet(bullet, scroll_active);
            continue;
        }
        if (bullet->position.x < 0 || bullet->position.x >= 6144
            || bullet->position.y < 0 || bullet->position.y >= 5888) {
            continue;
        }
        const bool blue = bullet->pattern == 54 || bullet->pattern == 55
            || bullet->pattern == 57
            || (bullet->pattern >= 76 && bullet->pattern < 92);
        const uint16_t pattern = (blue ? 19 : 23) + bullet->spawn_flag / 4;
        Draw_PackedTinyPattern(
            m_Bullets.large, pattern - 4,
            Math16_Wrap(Math16_ToPixel(bullet->position.x) + 16),
            M_Top(bullet->position.y, scroll_active), 32);
    }
    if (m_Bullets.view.zap == 0 && m_Bullets.view.clear_time == 0) {
        M_DrawPellets();
    } else {
        for (size_t i = PELLET_CAPACITY; i != 0; i--) {
            const BULLET *const bullet = &m_Bullets.slots[i - 1];
            if (bullet->flag == ENTITY_ALIVE) {
                M_DrawBullet(bullet, scroll_active);
            }
        }
    }
}

void BulletPool_DrawGathers(const bool scroll_active)
{
    M_RequireActive();
    for (size_t i = 0; i < GATHER_CAPACITY; i++) {
        const GATHER *const gather = &m_Bullets.gathers[i];
        if (gather->flag != ENTITY_ALIVE) {
            continue;
        }
        for (int16_t point = 0; point < gather->points; point++) {
            const uint8_t angle =
                (uint8_t)(Math16_Wrap(point * 256) / gather->points
                          + gather->angle);
            const MATH16_VECTOR center = {
                Math16_PolarX(gather->position.x, gather->radius, angle),
                Math16_PolarY(gather->position.y, gather->radius, angle),
            };
            if (M_Inside(center, 64)) {
                Draw_GatherPoint(
                    Math16_Wrap(Math16_ToPixel(center.x) + 28),
                    M_Top(Math16_Wrap(center.y + 192), scroll_active),
                    gather->color);
            }
        }
    }
}
