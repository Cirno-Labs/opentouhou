#include "th05/bullet_pool.h"

#include "th05/background.h"
#include "th05/display/draw.h"
#include "th05/hud.h"
#include "th05/performance.h"
#include "th05/point_number_pool.h"
#include "th05/score.h"
#include "th05/spark_pool.h"
#include "th05/transition.h"

#include "core/base/assert.h"
#include "pc98/zun/random.h"

#include <string.h>

// The pool keeps the original's layout: pellets in the first 180 slots,
// 16 by 16 bullets after them, both walked from the last slot down.

#define PELLET_CAPACITY 180
#define SPARK_OVERRUN_PELLETS 14
#define BULLET_CAPACITY 400
#define GATHER_CAPACITY 16
#define GATHER_USED 8

#define PATTERN_DIRECTIONAL 52
#define PATTERN_GREEN 68
#define PATTERN_VECTOR 84
#define PATTERN_VECTOR_BLUE 116
#define PATTERN_PELLET_CLOUD 148
#define PATTERN_DECAY_PELLET 156
#define PATTERN_DECAY_BULLET 160
#define PATTERN_CLOUD_BLUE 12
#define PATTERN_CLOUD_RED 16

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
    uint8_t speed;
    uint8_t angle;
    uint8_t spawn_flag;
    uint8_t move_flag;
    uint8_t motion;
    uint8_t final_speed;
    uint8_t time;
    uint8_t delta;
    int16_t pattern;
    MATH16_VECTOR origin;
    int16_t distance;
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
    int16_t previous_radius;
    int16_t radius_delta;
    BULLET_TEMPLATE template;
} GATHER;

typedef struct {
    int16_t left;
    int16_t top;
} PELLET;

typedef struct {
    BULLET_POOL view;
    BULLET slots[BULLET_CAPACITY];
    GATHER gathers[GATHER_CAPACITY];
    PELLET pellets[PELLET_CAPACITY];
    const BULLET *clouds[PELLET_CAPACITY];
    uint16_t pellet_count;
    uint16_t cloud_count;
    uint8_t group_index;
    uint8_t spread_angle;
    uint8_t angle;
    uint8_t speed;
    MATH16_VECTOR velocity;
    uint8_t rank;
    uint8_t pellet_color;
    bool turbo;
    bool special;
    bool fixed_speed;
    bool zap_points;
    bool active;
    bool draw_ready;
    const BFNT_PATTERN_BANK *small;
    const BFNT_PATTERN_BANK *large;
    uint16_t small_first;
    uint16_t large_first;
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

static uint8_t M_AimAt(
    const MATH16_VECTOR player, const MATH16_VECTOR from, const uint8_t plus)
{
    const uint8_t angle = Math16_AngleAbs32(
        Math16_Wrap(player.y - from.y), Math16_Wrap(player.x - from.x));
    return (uint8_t)(angle + plus);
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

static int16_t M_PatternForAngle(const uint16_t base, const uint8_t angle)
{
    uint8_t cel = (uint8_t)(angle + 3);
    if (base < PATTERN_VECTOR) {
        cel &= 0x7f;
    }
    return (int16_t)(base + cel / 8);
}

static void M_UpdatePattern(BULLET *const bullet)
{
    if (bullet->pattern < PATTERN_DIRECTIONAL) {
        return;
    }
    uint16_t base = PATTERN_VECTOR_BLUE;
    if (bullet->pattern < PATTERN_GREEN) {
        base = PATTERN_DIRECTIONAL;
    } else if (bullet->pattern < PATTERN_VECTOR) {
        base = PATTERN_GREEN;
    } else if (bullet->pattern < PATTERN_VECTOR_BLUE) {
        base = PATTERN_VECTOR;
    }
    bullet->pattern = M_PatternForAngle(base, bullet->angle);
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
    for (size_t i = 0; i < GATHER_USED; i++) {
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
        gather->radius = value->radius;
        gather->previous_radius = value->radius;
        gather->velocity = value->velocity;
        gather->angle = 0;
        gather->angle_delta = value->angle_delta;
        gather->color = value->color;
        gather->points = value->ring_points;
        gather->radius_delta = value->radius / 32;
        return;
    }
}

static uint8_t M_SpreadAngle(const uint8_t spread, const uint8_t index)
{
    const uint8_t delta = m_Bullets.view.template.spread_delta;
    const bool odd = (spread & 1) != 0;
    if (index == 0) {
        m_Bullets.spread_angle = odd ? 0 : delta / 2;
        return m_Bullets.spread_angle;
    }
    if (((index & 1) != 0) == odd) {
        m_Bullets.spread_angle = (uint8_t)(m_Bullets.spread_angle + delta);
        return m_Bullets.spread_angle;
    }
    return (uint8_t)-m_Bullets.spread_angle;
}

// Computes the next bullet's velocity, angle and speed into the state, and
// reports whether the group is complete.
static bool M_Group(const MATH16_VECTOR player)
{
    const BULLET_TEMPLATE *const value = &m_Bullets.view.template;
    uint8_t index = m_Bullets.group_index;
    uint8_t speed = value->speed;
    uint8_t angle = 0;
    bool aim = false;
    bool done = false;
    if (value->group > BULLET_FORCE_AIMED) {
        done = true;
    } else {
        const uint8_t spread = value->spread == 0 ? 1 : value->spread;
        const uint8_t stack = value->stack;
        aim = (value->group & 1) != 0;
        switch (value->group) {
        case BULLET_SINGLE:
        case BULLET_SINGLE_AIMED:
        case BULLET_FORCE_SINGLE:
        case BULLET_FORCE_AIMED:
            done = true;
            break;
        case BULLET_SPREAD_STACK:
        case BULLET_SPREAD_STACK_AIMED:
        case BULLET_RING_STACK:
        case BULLET_RING_STACK_AIMED:
            speed = (uint8_t)(speed
                              + (uint8_t)(index / spread) * value->stack_delta);
            done = index >= (uint8_t)(spread * stack - 1);
            index %= spread;
            if (value->group >= BULLET_RING_STACK) {
                angle = (uint8_t)((index * 256) / spread);
            } else {
                angle = M_SpreadAngle(spread, index);
            }
            break;
        case BULLET_SPREAD:
        case BULLET_SPREAD_AIMED:
            done = index >= (uint8_t)(spread - 1);
            angle = M_SpreadAngle(spread, index);
            break;
        case BULLET_RING:
        case BULLET_RING_AIMED:
            done = index >= (uint8_t)(spread - 1);
            angle = (uint8_t)((index * 256) / spread);
            break;
        case BULLET_RANDOM_SPEED:
        case BULLET_RANDOM:
            if (value->group == BULLET_RANDOM_SPEED) {
                speed = (uint8_t)(speed + (Random_RingU8() & 31));
            }
            done = (uint8_t)(index + 1) >= spread;
            angle = Random_RingU8();
            aim = false;
            break;
        case BULLET_STACK:
        case BULLET_STACK_AIMED:
            speed = (uint8_t)(speed + value->stack_delta * index);
            done = (int8_t)(stack - 1) <= (int8_t)index || speed >= 160;
            break;
        }
    }
    if (aim) {
        angle = M_AimAt(player, value->origin, angle);
    }
    m_Bullets.angle = (uint8_t)(angle + value->angle);
    m_Bullets.speed = speed;
    m_Bullets.velocity = Math16_ToVector(speed, m_Bullets.angle);
    return done;
}

static bool M_ClipTemplate(const MATH16_VECTOR player, bool *const player_hit)
{
    BULLET_TEMPLATE *const value = &m_Bullets.view.template;
    if ((m_Bullets.view.clear_time != 0 && m_Bullets.view.clear_time < 17)
        || !M_Inside(value->origin, 128)) {
        return true;
    }
    if (M_Overlap(value->origin, player)) {
        *player_hit = true;
    }
    if (!m_Bullets.fixed_speed) {
        value->speed = Performance_TuneSpeed(value->speed);
    }
    return false;
}

static void M_InitBullet(BULLET *const bullet, const uint8_t spawn)
{
    const BULLET_TEMPLATE *const value = &m_Bullets.view.template;
    bullet->flag = ENTITY_ALIVE;
    bullet->spawn_flag = spawn;
    bullet->position = value->origin;
    if (m_Bullets.special) {
        bullet->origin = value->origin;
        bullet->move_flag = MOVE_SPECIAL;
        bullet->distance = 0;
        bullet->time = 0;
        bullet->delta = m_Bullets.view.special_angle;
        bullet->motion = value->special_motion;
    } else {
        const bool slow = value->speed < 64 || m_Bullets.view.clear_time != 0;
        const bool decelerate =
            slow && (value->spawn_type & BULLET_NO_DECELERATE) == 0;
        bullet->move_flag = decelerate ? MOVE_DECELERATE : MOVE_REGULAR;
        bullet->time = 32;
        bullet->delta = (uint8_t)(72 - value->speed);
    }
    bullet->age = 0;
    bullet->group = value->group;
}

static void M_AddRaw(const MATH16_VECTOR player, bool *const player_hit)
{
    BULLET_TEMPLATE *const value = &m_Bullets.view.template;
    const uint8_t type = value->spawn_type;
    if (type == BULLET_GATHER_PELLET
        || type == (BULLET_GATHER_PELLET | BULLET_NO_DECELERATE)) {
        GATHER_TEMPLATE *const gather = &m_Bullets.view.gather_template;
        gather->center = value->origin;
        memset(&gather->velocity, 0, sizeof(gather->velocity));
        gather->radius = 1024;
        gather->angle_delta = 2;
        gather->color = 9;
        gather->ring_points = 8;
        value->spawn_type =
            m_Bullets.special ? BULLET_GATHER_SPECIAL : (uint8_t)(type - 1);
        M_AddGather(false);
        value->spawn_type = type;
        return;
    }
    if (M_ClipTemplate(player, player_hit)) {
        return;
    }
    const size_t first = value->pattern == 0 ? 0 : PELLET_CAPACITY;
    const size_t end = first == 0 ? PELLET_CAPACITY : BULLET_CAPACITY;
    uint8_t spawn = SPAWN_GRAZEABLE;
    if ((value->spawn_type & 15) == BULLET_CLOUD_BACKWARDS) {
        spawn = SPAWN_BACKWARDS;
    } else if ((value->spawn_type & 15) == BULLET_CLOUD_FORWARDS) {
        spawn = SPAWN_FORWARDS;
    }
    m_Bullets.group_index = 0;
    for (size_t i = end; i > first; i--) {
        BULLET *const bullet = &m_Bullets.slots[i - 1];
        if (bullet->flag != ENTITY_FREE) {
            continue;
        }
        M_InitBullet(bullet, spawn);
        const bool done = M_Group(player);
        bullet->pattern = value->pattern;
        if (value->pattern >= PATTERN_DIRECTIONAL) {
            bullet->pattern =
                M_PatternForAngle(value->pattern, m_Bullets.angle);
        }
        bullet->velocity = m_Bullets.velocity;
        bullet->angle = m_Bullets.angle;
        bullet->final_speed = m_Bullets.speed;
        bullet->speed = m_Bullets.speed;
        if (done) {
            return;
        }
        m_Bullets.group_index++;
    }
}

static void M_Spawn(
    const MATH16_VECTOR player, const bool special, bool *const player_hit)
{
    if (m_Bullets.view.zap != 0) {
        return;
    }
    BULLET_TEMPLATE *const value = &m_Bullets.view.template;
    const uint8_t angle = value->angle;
    const uint8_t speed = value->speed;
    m_Bullets.special = special;
    M_AddRaw(player, player_hit);
    m_Bullets.special = false;
    value->angle = angle;
    value->speed = speed;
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
    M_UpdatePattern(bullet);
}

static void M_TurnComplete(BULLET *const bullet)
{
    M_UpdatePattern(bullet);
    bullet->speed = bullet->final_speed;
    if (bullet->time >= m_Bullets.view.special_control) {
        bullet->move_flag = MOVE_REGULAR;
    }
    M_SetVelocity(bullet);
}

static void M_Bounce(
    BULLET *const bullet, const bool sides, const bool top, const bool bottom)
{
    if (sides && (bullet->position.x <= 0 || bullet->position.x >= 6144)) {
        M_Turn(bullet, true);
    }
    if ((top && bullet->position.y <= 0)
        || (bottom && bullet->position.y >= 5888)) {
        M_Turn(bullet, false);
    }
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
                bullet->angle = M_AimAt(player, bullet->position, 0);
            } else {
                bullet->angle = (uint8_t)(bullet->angle + bullet->delta);
            }
            M_TurnComplete(bullet);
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
        M_Bounce(bullet, true, false, false);
        break;
    case BULLET_BOUNCE_Y:
        M_Bounce(bullet, false, true, true);
        break;
    case BULLET_BOUNCE_XY:
        M_Bounce(bullet, true, true, true);
        break;
    case BULLET_BOUNCE_X_TOP:
        M_Bounce(bullet, true, true, false);
        break;
    case BULLET_GRAVITY:
        if ((frame & 1) != 0) {
            bullet->velocity.y = Math16_Wrap(
                bullet->velocity.y + m_Bullets.view.special_control);
        }
        break;
    case BULLET_EXACT_LINEAR: {
        bullet->distance = Math16_Wrap(bullet->distance + bullet->speed);
        const int16_t x =
            Math16_PolarX(bullet->origin.x, bullet->distance, bullet->angle);
        const int16_t y =
            Math16_PolarY(bullet->origin.y, bullet->distance, bullet->angle);
        bullet->velocity.x = Math16_Wrap(x - bullet->position.x);
        bullet->velocity.y = Math16_Wrap(y - bullet->position.y);
        break;
    }
    }
}

static void M_Zap(void)
{
    uint16_t cap = m_Bullets.rank == 0 ? 960 : 1280;
    if (m_Bullets.rank == 4) {
        cap = 1600;
    }
    uint16_t reward = 1;
    uint16_t step = 1;
    uint16_t seen = 0;
    uint32_t bonus = 0;
    for (size_t i = BULLET_CAPACITY; i != 0; i--) {
        BULLET *const bullet = &m_Bullets.slots[i - 1];
        if (bullet->flag != ENTITY_ALIVE) {
            continue;
        }
        memset(&bullet->velocity, 0, sizeof(bullet->velocity));
        M_Move(bullet);
        bonus += reward;
        Score_Add(reward);
        PointNumberPool_Add(bullet->position, reward, false);
        reward = (uint16_t)(reward + step);
        step = (uint16_t)(step + 3);
        if (reward > cap) {
            reward = cap;
        }
        bullet->flag = ENTITY_REMOVE;
        if (m_Bullets.zap_points && seen % 4 == 0) {
            BULLET_POOL *const view = &m_Bullets.view;
            view->point_drops[view->point_drop_count++] = bullet->position;
        }
        seen++;
    }
    Transition_SetBonus(bonus);
    if (bonus != 0) {
        Transition_ShowPopup(TRANSITION_POPUP_BONUS);
    }
    m_Bullets.view.zap = 0;
}

static void M_Decay(BULLET *const bullet, const bool large, bool *const gone)
{
    *gone = false;
    if (bullet->move_flag < MOVE_DECAY) {
        bullet->move_flag = MOVE_DECAY;
        bullet->pattern = large ? PATTERN_DECAY_BULLET : PATTERN_DECAY_PELLET;
        Score_Add(bullet->age != 0 ? 100 : 10);
        return;
    }
    bullet->move_flag++;
    if (bullet->move_flag >= MOVE_DECAY_END) {
        M_Move(bullet);
        bullet->flag = ENTITY_REMOVE;
        *gone = true;
    } else if (bullet->move_flag % 4 == 0) {
        bullet->pattern = Math16_Wrap(bullet->pattern + 1);
    }
}

// Steps a spawn cloud; reports whether the bullet stays in its cloud.
static bool M_Cloud(BULLET *const bullet, const bool large)
{
    if (bullet->spawn_flag == SPAWN_ACTIVE) {
        bullet->spawn_flag = SPAWN_GRAZEABLE;
        return false;
    }
    if (bullet->spawn_flag == SPAWN_BACKWARDS) {
        bullet->previous = bullet->position;
        bullet->position.x =
            Math16_Wrap(bullet->position.x - bullet->velocity.x * 8);
        bullet->position.y =
            Math16_Wrap(bullet->position.y - bullet->velocity.y * 8);
        bullet->spawn_flag = SPAWN_FORWARDS;
    } else if (bullet->spawn_flag == SPAWN_FORWARDS) {
        M_Move(bullet);
    } else {
        bullet->previous = bullet->position;
        bullet->position.x =
            Math16_Wrap(bullet->position.x + bullet->velocity.x / 3);
        bullet->position.y =
            Math16_Wrap(bullet->position.y + bullet->velocity.y / 3);
    }
    bullet->spawn_flag++;
    if (bullet->spawn_flag >= SPAWN_CLOUD_END) {
        const MATH16_VECTOR at = bullet->position;
        if (at.y < -128 || at.y >= 6016 || at.x < -128 || at.x >= 6272) {
            bullet->flag = ENTITY_REMOVE;
        } else {
            bullet->spawn_flag = SPAWN_ACTIVE;
        }
    } else if (!large) {
        m_Bullets.clouds[m_Bullets.cloud_count++] = bullet;
    }
    return true;
}

static void M_Collide(
    BULLET *const bullet, const MATH16_VECTOR player,
    const uint8_t invincibility, bool *const player_hit)
{
    const int16_t dx = Math16_Wrap(bullet->position.x - player.x);
    const int16_t dy = Math16_Wrap(bullet->position.y - player.y);
    if (invincibility != 0) {
        return;
    }
    if (bullet->spawn_flag != SPAWN_GRAZEABLE) {
        if (M_Overlap(bullet->position, player)) {
            bullet->flag = ENTITY_REMOVE;
            *player_hit = true;
        }
    } else if ((uint16_t)(dx + 256) <= 576 && (uint16_t)(dy + 352) <= 704) {
        SparkPool_AddRandom(bullet->position, 32, 2);
        bullet->spawn_flag = SPAWN_GRAZED;
        if (m_Bullets.view.graze < 999) {
            m_Bullets.view.graze++;
            Hud_DrawGraze(m_Bullets.view.graze);
            Score_AddGraze();
        }
    }
}

static void M_DrawTiny(
    const BULLET *const bullet, const BFNT_PATTERN_IMAGE pattern,
    const bool scroll_active)
{
    Draw_PackedTinyPattern(
        pattern.bank, pattern.image,
        Math16_Wrap(Math16_ToPixel(bullet->position.x) + 24),
        M_Top(Math16_Wrap(bullet->position.y + 128), scroll_active), 16);
}

static void M_DrawSmall(
    const BULLET *const bullet, const int16_t pattern, const bool scroll_active)
{
    const uint16_t image = (uint16_t)(pattern - m_Bullets.small_first);
    ASSERT(pattern >= m_Bullets.small_first && image < m_Bullets.small->count);
    const BFNT_PATTERN_IMAGE small = { m_Bullets.small, image };
    M_DrawTiny(bullet, small, scroll_active);
}

static void M_DrawCloud(const BULLET *const bullet, const bool scroll_active)
{
    const MATH16_VECTOR at = bullet->position;
    if (at.y < 0 || at.y >= 5888 || at.x < 0 || at.x >= 6400) {
        return;
    }
    const int16_t pattern = bullet->pattern;
    const bool blue = pattern < 48
        || (pattern >= PATTERN_DIRECTIONAL && pattern < PATTERN_GREEN)
        || (pattern >= PATTERN_VECTOR_BLUE && pattern < 152);
    const uint16_t global = (blue ? PATTERN_CLOUD_BLUE : PATTERN_CLOUD_RED) - 1
        + bullet->spawn_flag / 4;
    const uint16_t image = (uint16_t)(global - m_Bullets.large_first);
    ASSERT(global >= m_Bullets.large_first && image < m_Bullets.large->count);
    Draw_PackedTinyPattern(
        m_Bullets.large, image, Math16_Wrap(Math16_ToPixel(at.x) + 16),
        M_Top(at.y, scroll_active), 32);
}

void BulletPool_Begin(
    const uint8_t rank, const bool turbo,
    const BFNT_PATTERN_BANK *const small_patterns, const uint16_t small_first,
    const BFNT_PATTERN_BANK *const large_patterns, const uint16_t large_first)
{
    ASSERT(rank < 5 && small_patterns != nullptr && large_patterns != nullptr);
    ASSERT(
        small_patterns->width == 16 && small_patterns->height == 16
        && small_patterns->bytes != nullptr);
    ASSERT(
        large_patterns->width == 32 && large_patterns->height == 32
        && large_patterns->bytes != nullptr);
    memset(&m_Bullets, 0, sizeof(m_Bullets));
    m_Bullets.rank = rank;
    m_Bullets.turbo = turbo;
    m_Bullets.small = small_patterns;
    m_Bullets.large = large_patterns;
    m_Bullets.small_first = small_first;
    m_Bullets.large_first = large_first;
    m_Bullets.pellet_color = 9;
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
    memset(m_Bullets.gathers, 0, sizeof(m_Bullets.gathers));
    m_Bullets.view.zap = 0;
    m_Bullets.view.graze = 0;
    m_Bullets.view.slowed = false;
    m_Bullets.view.point_drop_count = 0;
    m_Bullets.pellet_color = 9;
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
    ASSERT(value->color < 16);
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
    const uint8_t group = value->group;
    const uint8_t kind = group & ~1u;
    if (kind == BULLET_STACK) {
        const uint8_t performance = Performance_GetValue();
        if (performance >= 38) {
            value->stack++;
        } else if (performance <= 24 && value->stack >= 2) {
            value->stack--;
        }
    }
    const uint8_t spread = value->spread;
    switch (m_Bullets.rank) {
    case 0:
        if (group < BULLET_SPREAD || group > BULLET_RANDOM_SPEED) {
            break;
        }
        if (kind == BULLET_SPREAD || kind == BULLET_SPREAD_STACK) {
            if (spread >= 3) {
                value->spread = (uint8_t)(spread - 2);
            }
        } else if (kind == BULLET_STACK) {
            value->stack_delta =
                (uint8_t)(value->stack_delta - value->stack_delta / 4);
            if (value->spread_delta >= 2) {
                value->stack--;
            }
        } else {
            value->spread /= 2;
        }
        break;
    case 2:
        if (group <= BULLET_SINGLE_AIMED) {
            value->group = (uint8_t)(group + BULLET_STACK);
            value->stack = 2;
            value->stack_delta = 6;
        } else if (group < BULLET_RING || group > BULLET_RANDOM_SPEED) {
            break;
        } else if (kind == BULLET_STACK || kind == BULLET_SPREAD_STACK) {
            value->stack_delta =
                (uint8_t)(value->stack_delta + value->stack_delta / 2);
        } else if (kind == BULLET_RANDOM) {
            value->spread = (uint8_t)(spread + spread / 2);
        } else {
            const uint8_t more = spread / 4 > 6 ? 6 : spread / 4;
            value->spread = (uint8_t)(spread + more);
        }
        break;
    case 3:
        if (group > BULLET_RANDOM_SPEED) {
            break;
        }
        if (kind == BULLET_SINGLE) {
            value->group = (uint8_t)(group + BULLET_SPREAD);
            value->spread = 3;
            value->spread_delta = 6;
        } else if (kind == BULLET_STACK) {
            value->stack_delta =
                (uint8_t)(value->stack_delta + value->stack_delta / 2);
            value->stack++;
        } else if (kind == BULLET_SPREAD || kind == BULLET_SPREAD_STACK) {
            value->spread = (uint8_t)(spread + 2);
        } else if (kind == BULLET_RANDOM) {
            value->spread = (uint8_t)(spread * 2);
        } else {
            const uint8_t more = spread / 3 > 12 ? 12 : spread / 3;
            value->spread = (uint8_t)(spread + more);
        }
        break;
    }
}

void BulletPool_Add(
    const MATH16_VECTOR player, const bool special, const bool fixed_speed,
    bool *const player_hit)
{
    M_RequireActive();
    ASSERT(player_hit != nullptr);
    m_Bullets.fixed_speed = fixed_speed;
    M_Spawn(player, special, player_hit);
    m_Bullets.fixed_speed = false;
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

void BulletPool_ZapToPoints(void)
{
    M_RequireActive();
    m_Bullets.zap_points = true;
    m_Bullets.view.zap = 1;
}

void BulletPool_EndZapPoints(void)
{
    M_RequireActive();
    m_Bullets.zap_points = false;
}

void BulletPool_SetPelletColor(const uint8_t color)
{
    M_RequireActive();
    ASSERT(color < 16);
    m_Bullets.pellet_color = color;
}

void BulletPool_Update(
    const MATH16_VECTOR player, const uint8_t invincibility,
    const uint16_t frame, const bool scroll_active, bool *const player_hit,
    uint8_t *const slowdown)
{
    M_RequireActive();
    ASSERT(player_hit != nullptr && slowdown != nullptr);
    m_Bullets.pellet_count = 0;
    m_Bullets.cloud_count = 0;
    m_Bullets.view.point_drop_count = 0;
    m_Bullets.draw_ready = true;
    if (m_Bullets.view.zap != 0) {
        M_Zap();
    } else {
        uint16_t seen = 0;
        for (size_t i = BULLET_CAPACITY; i != 0; i--) {
            BULLET *const bullet = &m_Bullets.slots[i - 1];
            const bool large = i > PELLET_CAPACITY;
            if (bullet->flag == ENTITY_FREE) {
                continue;
            }
            if (bullet->flag == ENTITY_REMOVE) {
                bullet->flag = ENTITY_FREE;
                continue;
            }
            seen++;
            if (m_Bullets.view.clear_time != 0) {
                bool gone = false;
                M_Decay(bullet, large, &gone);
                if (gone) {
                    continue;
                }
            }
            bullet->age++;
            if (bullet->spawn_flag >= SPAWN_ACTIVE && M_Cloud(bullet, large)) {
                continue;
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
            M_Collide(bullet, player, invincibility, player_hit);
            if (bullet->flag == ENTITY_REMOVE) {
                continue;
            }
            if (!large) {
                PELLET *const pellet =
                    &m_Bullets.pellets[m_Bullets.pellet_count++];
                pellet->left =
                    Math16_Wrap(Math16_ToPixel(bullet->position.x) + 28);
                pellet->top =
                    M_Top(Math16_Wrap(bullet->position.y + 192), scroll_active);
            }
        }
        if (!m_Bullets.turbo) {
            m_Bullets.view.slowed = false;
            if (seen >= 42 + m_Bullets.rank * 8 && (frame & 1) == 0) {
                *slowdown = 2;
                m_Bullets.view.slowed = true;
            }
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
    ASSERT(color0 < 16 && color2 < 16);
    if (frame == 0) {
        m_Bullets.view.gather_template.color = color0;
    } else if (frame == 2) {
        m_Bullets.view.gather_template.color = color2;
    } else if (frame != 4) {
        return;
    }
    M_AddGather(true);
}

void BulletPool_UpdateGathers(
    const MATH16_VECTOR player, bool *const player_hit)
{
    M_RequireActive();
    ASSERT(player_hit != nullptr);
    for (size_t i = 0; i < GATHER_USED; i++) {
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
        if (gather->radius >= 32) {
            continue;
        }
        gather->flag = ENTITY_REMOVE;
        if (gather->template.spawn_type == BULLET_GATHER_ONLY) {
            continue;
        }
        BULLET_TEMPLATE *const value = &m_Bullets.view.template;
        *value = gather->template;
        value->origin = gather->position;
        const bool special = value->spawn_type >= BULLET_GATHER_SPECIAL;
        if (special) {
            value->spawn_type = BULLET_NORMAL;
        }
        M_Spawn(player, special, player_hit);
    }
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
        if (bullet->spawn_flag > SPAWN_GRAZED) {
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
    for (size_t i = 0; i < SPARK_OVERRUN_PELLETS; i++) {
        const BULLET *const bullet = &m_Bullets.slots[i];
        if (bullet->flag != ENTITY_FREE) {
            Background_Invalidate(bullet->previous, 8, 8);
        }
        if (bullet->speed != 0) {
            const MATH16_VECTOR center = {
                (int16_t)(uint16_t)(bullet->time | bullet->delta << 8),
                bullet->pattern,
            };
            Background_Invalidate(center, 8, 8);
        }
    }
}

void BulletPool_Draw(
    const BFNT_PATTERN_IMAGE patterns[256], const bool scroll_active)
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
            M_DrawSmall(bullet, bullet->pattern, scroll_active);
        } else {
            M_DrawCloud(bullet, scroll_active);
        }
    }
    if (m_Bullets.view.zap == 0 && m_Bullets.view.clear_time == 0) {
        for (size_t i = m_Bullets.cloud_count; i != 0; i--) {
            const BULLET *const bullet = m_Bullets.clouds[i - 1];
            const int16_t pattern =
                PATTERN_PELLET_CLOUD - 1 + bullet->spawn_flag / 4;
            M_DrawSmall(bullet, pattern, scroll_active);
        }
        for (size_t i = 0; i < m_Bullets.pellet_count; i++) {
            const PELLET *const pellet = &m_Bullets.pellets[i];
            Draw_Pellet(pellet->left, pellet->top, false, 15);
        }
        for (size_t i = 0; i < m_Bullets.pellet_count; i++) {
            const PELLET *const pellet = &m_Bullets.pellets[i];
            Draw_Pellet(
                pellet->left, pellet->top, true, m_Bullets.pellet_color);
        }
    } else {
        for (size_t i = PELLET_CAPACITY; i != 0; i--) {
            const BULLET *const bullet = &m_Bullets.slots[i - 1];
            if (bullet->flag != ENTITY_ALIVE) {
                continue;
            }
            // A pellet spawned after this frame's update still has pattern
            // 0, and the original draws global pattern 0 for it.
            const int16_t pattern = bullet->pattern;
            if (pattern < m_Bullets.small_first) {
                ASSERT(pattern >= 0 && patterns[pattern].bank != nullptr);
                M_DrawTiny(bullet, patterns[pattern], scroll_active);
            } else {
                M_DrawSmall(bullet, pattern, scroll_active);
            }
        }
    }
}

void BulletPool_DrawGathers(const bool scroll_active)
{
    M_RequireActive();
    for (size_t i = 0; i < GATHER_USED; i++) {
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
