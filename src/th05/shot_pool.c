#include "th05/shot_pool.h"

#include "th05/background.h"
#include "th05/bullet_pool.h"
#include "th05/display/draw.h"
#include "th05/hud.h"
#include "th05/score.h"
#include "th05/spark_pool.h"

#include "core/base/assert.h"
#include "core/base/utils.h"
#include "pc98/zun/random.h"

#include <string.h>

#define SHOT_CAPACITY 64
#define HIT_CAPACITY 24
#define HIT_CELS 4
#define HIT_FRAMES_PER_CEL 3
#define HIT_FRAMES (HIT_CELS * HIT_FRAMES_PER_CEL)
#define CYCLE_FRAMES 18
// The clock value that skips the next UpdateFire, press or not.
#define BLOCKED 255
#define HOMING_FRAMES 16
#define NO_TARGET (-15984)
#define PATTERN_FIRST 20
#define PATTERN_COUNT 16
#define PATTERN_MAIN 20
#define PATTERN_HIT_MAIN 28
#define PATTERN_HIT_OPTION 32
#define OPTION_DISTANCE 24

typedef enum {
    SHOT_FREE,
    SHOT_ALIVE,
    SHOT_REMOVE,
} SHOT_FLAG;

// A shot that hit: it slows to a sixth and shows four cels of three
// frames each.
typedef struct {
    uint8_t age;
    uint8_t pattern;
    MATH16_VECTOR position;
    MATH16_VECTOR previous;
    MATH16_VECTOR velocity;
} SHOT_HIT;

typedef struct {
    MATH16_VECTOR position;
    uint16_t index;
} SHOT_ALIVE_ENTRY;

typedef struct {
    SHOT_POWER power;
    // One record more than the pool: Add may take the one past the end.
    SHOT slots[SHOT_CAPACITY + 1];
    SHOT_HIT hits[HIT_CAPACITY];
    SHOT_ALIVE_ENTRY alive[SHOT_CAPACITY];
    uint16_t alive_count;
    uint16_t hit_cursor;
    uint16_t cursor;
    MATH16_VECTOR player;
    uint8_t time;
    uint8_t spark_cycle;
    uint8_t rank;
    bool extra;
    CHARACTER character;
    const SHOT_POOL_STRATEGY *strategy;
    const BFNT_PATTERN_BANK *patterns;
    bool active;
} SHOT_POOL;

static const uint8_t m_Thresholds[] = { 6, 12, 16, 24, 32, 48, 72, 96, 128 };
static const SHOT_POOL_STRATEGY *const m_Strategies[CHARACTER_COUNT] = {
    [CHARACTER_REIMU] = &g_ShotPoolReimu,
    [CHARACTER_MARISA] = &g_ShotPoolMarisa,
    [CHARACTER_MIMA] = &g_ShotPoolMima,
    [CHARACTER_YUUKA] = &g_ShotPoolYuuka,
};

// Bomb damage every fourth frame, by character.
static const uint8_t m_BombDamage[CHARACTER_COUNT] = { 3, 4, 15, 3 };
static const MATH16_VECTOR m_Velocities[256] = {
    { 192, 0 },     { 192, 4 },     { 192, 9 },     { 191, 14 },
    { 191, 18 },    { 190, 23 },    { 189, 28 },    { 189, 33 },
    { 188, 37 },    { 187, 42 },    { 186, 46 },    { 185, 51 },
    { 183, 55 },    { 182, 60 },    { 180, 64 },    { 179, 69 },
    { 177, 73 },    { 175, 78 },    { 173, 81 },    { 171, 86 },
    { 169, 90 },    { 167, 94 },    { 165, 99 },    { 162, 102 },
    { 159, 106 },   { 156, 110 },   { 154, 114 },   { 151, 117 },
    { 148, 121 },   { 145, 125 },   { 142, 129 },   { 138, 132 },
    { 135, 135 },   { 132, 138 },   { 129, 142 },   { 125, 145 },
    { 121, 148 },   { 117, 151 },   { 114, 154 },   { 110, 156 },
    { 106, 159 },   { 102, 162 },   { 99, 165 },    { 94, 167 },
    { 90, 169 },    { 86, 171 },    { 81, 173 },    { 78, 175 },
    { 73, 177 },    { 69, 179 },    { 64, 180 },    { 60, 182 },
    { 55, 183 },    { 51, 185 },    { 46, 186 },    { 42, 187 },
    { 37, 188 },    { 33, 189 },    { 28, 189 },    { 23, 190 },
    { 18, 191 },    { 14, 191 },    { 9, 192 },     { 4, 192 },
    { 0, 192 },     { -5, 192 },    { -10, 192 },   { -15, 191 },
    { -19, 191 },   { -24, 190 },   { -29, 189 },   { -33, 189 },
    { -38, 188 },   { -42, 187 },   { -47, 186 },   { -51, 185 },
    { -56, 183 },   { -60, 182 },   { -65, 180 },   { -69, 179 },
    { -74, 177 },   { -78, 175 },   { -82, 173 },   { -87, 171 },
    { -91, 169 },   { -95, 167 },   { -99, 165 },   { -103, 162 },
    { -107, 159 },  { -111, 156 },  { -114, 154 },  { -118, 151 },
    { -122, 148 },  { -126, 145 },  { -129, 142 },  { -133, 138 },
    { -136, 135 },  { -139, 132 },  { -143, 129 },  { -146, 125 },
    { -149, 121 },  { -152, 117 },  { -155, 114 },  { -157, 110 },
    { -160, 106 },  { -162, 102 },  { -165, 99 },   { -168, 94 },
    { -170, 90 },   { -172, 86 },   { -174, 81 },   { -176, 78 },
    { -178, 73 },   { -180, 69 },   { -181, 64 },   { -183, 60 },
    { -184, 55 },   { -186, 51 },   { -186, 46 },   { -188, 42 },
    { -189, 37 },   { -189, 33 },   { -190, 28 },   { -191, 23 },
    { -192, 18 },   { -192, 14 },   { -192, 9 },    { -192, 4 },
    { -192, 0 },    { -192, -5 },   { -192, -10 },  { -192, -15 },
    { -192, -19 },  { -191, -24 },  { -190, -29 },  { -189, -33 },
    { -189, -38 },  { -188, -42 },  { -186, -47 },  { -186, -51 },
    { -184, -56 },  { -183, -60 },  { -181, -65 },  { -180, -69 },
    { -178, -74 },  { -176, -78 },  { -174, -82 },  { -172, -87 },
    { -170, -91 },  { -168, -95 },  { -165, -99 },  { -162, -103 },
    { -160, -107 }, { -157, -111 }, { -155, -114 }, { -152, -118 },
    { -149, -122 }, { -146, -126 }, { -143, -129 }, { -139, -133 },
    { -136, -136 }, { -133, -139 }, { -129, -143 }, { -126, -146 },
    { -122, -149 }, { -118, -152 }, { -114, -155 }, { -111, -157 },
    { -107, -160 }, { -103, -162 }, { -99, -165 },  { -95, -168 },
    { -91, -170 },  { -87, -172 },  { -82, -174 },  { -78, -176 },
    { -74, -178 },  { -69, -180 },  { -65, -181 },  { -60, -183 },
    { -56, -184 },  { -51, -186 },  { -47, -186 },  { -42, -188 },
    { -38, -189 },  { -33, -189 },  { -29, -190 },  { -24, -191 },
    { -19, -192 },  { -15, -192 },  { -10, -192 },  { -5, -192 },
    { 0, -192 },    { 4, -192 },    { 9, -192 },    { 14, -192 },
    { 18, -192 },   { 23, -191 },   { 28, -190 },   { 33, -189 },
    { 37, -189 },   { 42, -188 },   { 46, -186 },   { 51, -186 },
    { 55, -184 },   { 60, -183 },   { 64, -181 },   { 69, -180 },
    { 73, -178 },   { 78, -176 },   { 81, -174 },   { 86, -172 },
    { 90, -170 },   { 94, -168 },   { 99, -165 },   { 102, -162 },
    { 106, -160 },  { 110, -157 },  { 114, -155 },  { 117, -152 },
    { 121, -149 },  { 125, -146 },  { 129, -143 },  { 132, -139 },
    { 135, -136 },  { 138, -133 },  { 142, -129 },  { 145, -126 },
    { 148, -122 },  { 151, -118 },  { 154, -114 },  { 156, -111 },
    { 159, -107 },  { 162, -103 },  { 165, -99 },   { 167, -95 },
    { 169, -91 },   { 171, -87 },   { 173, -82 },   { 175, -78 },
    { 177, -74 },   { 179, -69 },   { 180, -65 },   { 182, -60 },
    { 183, -56 },   { 185, -51 },   { 186, -47 },   { 187, -42 },
    { 188, -38 },   { 189, -33 },   { 189, -29 },   { 190, -24 },
    { 191, -19 },   { 191, -15 },   { 192, -10 },   { 192, -5 },
};

static SHOT_POOL m_Shots;

const SHOT_POWER *const g_ShotPower = &m_Shots.power;

// Returns the clock's cycle bits for its frame, or 0 between volleys.
static uint8_t M_Cycle(const uint8_t time)
{
    switch (time) {
    case 18:
        return SHOT_EVERY_3 | SHOT_EVERY_6 | SHOT_EVERY_9 | SHOT_EVERY_18;
    case 15:
    case 3:
        return SHOT_EVERY_3;
    case 12:
    case 6:
        return SHOT_EVERY_3 | SHOT_EVERY_6;
    case 9:
        return SHOT_EVERY_3 | SHOT_EVERY_9;
    default:
        return 0;
    }
}

// Levels 0 and 1: one straight shot, aimed at random from level 1.
static void M_FireCommon(const uint8_t level, const uint8_t cycle)
{
    if ((cycle & SHOT_EVERY_6) == 0) {
        return;
    }
    SHOT *const shot = ShotPool_Add();
    if (shot == nullptr) {
        return;
    }
    if (level == 1) {
        ShotPool_Aim(shot, ShotPool_RandomAngle(0xbc, 0xc4));
    }
    shot->damage = 10;
}

static void M_Steer(SHOT *const shot, const MATH16_VECTOR homing)
{
    switch (shot->kind) {
    case SHOT_HOMING: {
        if (shot->age >= HOMING_FRAMES) {
            shot->kind = SHOT_STRAIGHT;
        }
        if (homing.x == NO_TARGET) {
            break;
        }
        const uint8_t target = Math16_AngleAbs32(
            Math16_Wrap(homing.y - shot->position.y),
            Math16_Wrap(homing.x - shot->position.x));
        uint8_t delta = (uint8_t)(shot->angle - target);
        if (delta >= 0x80) {
            delta = (uint8_t)((256 - delta) / 4);
            shot->angle = delta < 3 ? target : (uint8_t)(shot->angle + delta);
        } else {
            delta /= 4;
            shot->angle = delta < 3 ? target : (uint8_t)(shot->angle - delta);
        }
        ShotPool_Aim(shot, shot->angle);
        break;
    }
    case SHOT_MISSILE_LEFT:
        shot->velocity.x = Math16_Wrap(shot->velocity.x + 1);
        shot->velocity.y = Math16_Wrap(shot->velocity.y - 4);
        break;
    case SHOT_MISSILE_RIGHT:
        shot->velocity.x = Math16_Wrap(shot->velocity.x - 1);
        shot->velocity.y = Math16_Wrap(shot->velocity.y - 4);
        break;
    case SHOT_MISSILE:
        shot->velocity.y = Math16_Wrap(shot->velocity.y - 4);
        break;
    default:
        break;
    }
}

// Moves a position by its velocity and reports whether it stays within
// 8 pixels of the playfield.
static bool M_Move(
    MATH16_VECTOR *const position, MATH16_VECTOR *const previous,
    const MATH16_VECTOR velocity)
{
    *previous = *position;
    position->x = Math16_Wrap(position->x + velocity.x);
    position->y = Math16_Wrap(position->y + velocity.y);
    return position->x > -128 && position->x < 6272 && position->y > -128
        && position->y < 6016;
}

// Turns a shot into a hit sprite, unless the next sprite still shows.
static void M_AddHit(SHOT *const shot)
{
    SHOT_HIT *const hit = &m_Shots.hits[m_Shots.hit_cursor];
    m_Shots.hit_cursor =
        m_Shots.hit_cursor < HIT_CAPACITY - 1 ? m_Shots.hit_cursor + 1 : 0;
    shot->flag = SHOT_REMOVE;
    if (hit->age != 0) {
        return;
    }
    hit->age = 1;
    hit->pattern =
        shot->pattern == PATTERN_MAIN ? PATTERN_HIT_MAIN : PATTERN_HIT_OPTION;
    hit->position = shot->position;
    hit->previous = shot->previous;
    hit->velocity.x = (int16_t)(shot->velocity.x / 6);
    hit->velocity.y = (int16_t)(shot->velocity.y / 6);
}

static uint16_t M_HitShots(
    const MATH16_VECTOR center, const MATH16_VECTOR radius,
    const MATH16_VECTOR *const player, const uint16_t frame,
    bool *const player_hit)
{
    const int16_t left = Math16_Wrap(center.x - radius.x);
    const int16_t top = Math16_Wrap(center.y - radius.y);
    const uint16_t width = (uint16_t)(radius.x * 2);
    const uint16_t height = (uint16_t)(radius.y * 2);
    uint16_t damage = 0;
    uint8_t hits = 0;
    for (uint16_t i = 0; i < m_Shots.alive_count; i++) {
        SHOT_ALIVE_ENTRY *const alive = &m_Shots.alive[i];
        if ((uint16_t)(alive->position.x - left) > width
            || (uint16_t)(alive->position.y - top) > height) {
            continue;
        }
        SHOT *const shot = &m_Shots.slots[alive->index];
        hits++;
        const uint16_t dealt = shot->damage / hits;
        damage = (uint16_t)(damage + (dealt != 0 ? dealt : 1));
        m_Shots.spark_cycle++;
        if ((m_Shots.spark_cycle & 1) != 0) {
            SparkPool_AddRandom(alive->position, 128, 1);
        }
        if (player != nullptr && (m_Shots.rank != 0 || (frame & 3) == 0)) {
            BULLET_TEMPLATE template = g_BulletPool->template;
            template.origin = alive->position;
            template.angle = (uint8_t)Random_RingU16();
            BulletPool_SetTemplate(&template);
            BulletPool_Add(*player, false, false, player_hit);
        }
        M_AddHit(shot);
        alive->position.x = NO_TARGET;
    }
    return damage;
}

// Scales damage by four fifths, in 16 bits.
static uint16_t M_FourFifths(const uint16_t damage)
{
    return (uint16_t)(damage * 4u) / 5;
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

static void M_DrawPattern(
    const uint8_t pattern, const MATH16_VECTOR position,
    const bool scroll_active)
{
    ASSERT(pattern >= PATTERN_FIRST && pattern < PATTERN_FIRST + PATTERN_COUNT);
    const int16_t left = Math16_Wrap(Math16_ToPixel(position.x) + 24);
    const int16_t top = M_Top(Math16_Wrap(position.y + 128), scroll_active);
    Draw_PackedTinyPattern(
        m_Shots.patterns, pattern - PATTERN_FIRST, left, top, 16);
}

void ShotPool_Begin(
    const CHARACTER character, const uint8_t rank, const bool extra,
    const BFNT_PATTERN_BANK *const small_patterns)
{
    ASSERT(character >= 0 && character < CHARACTER_COUNT && rank < 5);
    ASSERT(
        small_patterns != nullptr && small_patterns->bytes != nullptr
        && small_patterns->width == 16 && small_patterns->height == 16
        && small_patterns->count >= PATTERN_COUNT);
    memset(&m_Shots, 0, sizeof(m_Shots));
    m_Shots.strategy = m_Strategies[character];
    m_Shots.character = character;
    m_Shots.rank = rank;
    m_Shots.extra = extra;
    m_Shots.patterns = small_patterns;
    m_Shots.power.power = 1;
    m_Shots.active = true;
}

void ShotPool_End(void)
{
    memset(&m_Shots, 0, sizeof(m_Shots));
}

void ShotPool_ResetPool(void)
{
    ASSERT(m_Shots.active);
    memset(m_Shots.slots, 0, SHOT_CAPACITY * sizeof(m_Shots.slots[0]));
    memset(m_Shots.hits, 0, sizeof(m_Shots.hits));
    m_Shots.hit_cursor = 0;
    m_Shots.alive_count = 0;
}

void ShotPool_ResetFiring(void)
{
    ASSERT(m_Shots.active);
    m_Shots.time = 0;
}

void ShotPool_BlockFiring(void)
{
    ASSERT(m_Shots.active);
    m_Shots.time = BLOCKED;
}

void ShotPool_SetPower(const uint8_t power)
{
    ASSERT(m_Shots.active && power >= 1 && power <= 128);
    m_Shots.power.power = power;
}

void ShotPool_RefreshLevel(void)
{
    ASSERT(m_Shots.active);
    uint8_t level = 0;
    while (level < ARRAY_SIZE(m_Thresholds)
           && m_Shots.power.power >= m_Thresholds[level]) {
        level++;
    }
    m_Shots.power.level = level;
    Hud_DrawPower(m_Shots.power.power, level);
}

void ShotPool_ResetOverflow(void)
{
    ASSERT(m_Shots.active);
    m_Shots.power.overflow = 0;
}

uint16_t ShotPool_AddOverflow(const uint8_t amount)
{
    ASSERT(m_Shots.active);
    m_Shots.power.overflow = (uint16_t)(m_Shots.power.overflow + amount);
    if (m_Shots.power.overflow >= 42) {
        m_Shots.power.overflow = 42;
    }
    return m_Shots.power.overflow;
}

bool ShotPool_UpdateFire(const bool pressed, const MATH16_VECTOR player)
{
    ASSERT(m_Shots.active);
    if (pressed && m_Shots.time == 0) {
        m_Shots.time = CYCLE_FRAMES;
    }
    if (m_Shots.time > CYCLE_FRAMES) {
        m_Shots.time = 0;
    }
    if (m_Shots.time == 0) {
        return false;
    }
    const uint8_t time = m_Shots.time;
    const uint8_t cycle = M_Cycle(time);
    if (cycle != 0) {
        m_Shots.player = player;
        m_Shots.cursor = 0;
        const uint8_t level = m_Shots.power.level;
        if (level < 2) {
            M_FireCommon(level, cycle);
        } else {
            m_Shots.strategy->fire[level - 2](cycle);
        }
    }
    m_Shots.time--;
    return time == 18 || time == 12 || time == 6;
}

SHOT *ShotPool_Add(void)
{
    ASSERT(m_Shots.active);
    while (m_Shots.cursor < SHOT_CAPACITY) {
        m_Shots.cursor++;
        SHOT *const shot = &m_Shots.slots[m_Shots.cursor];
        if (shot->flag != SHOT_FREE) {
            continue;
        }
        m_Shots.cursor++;
        shot->flag = SHOT_ALIVE;
        shot->age = 0;
        shot->position = m_Shots.player;
        shot->velocity.x = 0;
        shot->velocity.y = -192;
        shot->pattern = PATTERN_MAIN;
        shot->kind = SHOT_STRAIGHT;
        return shot;
    }
    return nullptr;
}

void ShotPool_MoveToOption(
    SHOT *const shot, const int8_t side, const uint8_t distance)
{
    ASSERT(shot != nullptr && (side == -1 || side == 1));
    const int16_t pixels = (int16_t)(side * (OPTION_DISTANCE + distance));
    shot->position.x = Math16_Wrap(shot->position.x + pixels * 16);
}

void ShotPool_Aim(SHOT *const shot, const uint8_t angle)
{
    ASSERT(shot != nullptr);
    shot->angle = angle;
    shot->velocity = m_Velocities[angle];
}

uint8_t ShotPool_RandomAngle(const uint8_t minimum, const uint8_t maximum)
{
    const uint8_t mask = (uint8_t)(maximum - minimum - 1);
    return (uint8_t)(minimum + (Random_RingU16() & mask));
}

uint8_t ShotPool_CountVolley(
    const uint8_t cycle, const uint8_t primary, const uint8_t secondary,
    const uint8_t count, const uint8_t extra)
{
    if ((cycle & (primary | secondary)) == 0) {
        return 0;
    }
    return (cycle & secondary) != 0 ? (uint8_t)(count + extra) : count;
}

void ShotPool_Update(const MATH16_VECTOR homing)
{
    ASSERT(m_Shots.active);
    m_Shots.alive_count = 0;
    for (uint16_t i = 0; i < SHOT_CAPACITY; i++) {
        SHOT *const shot = &m_Shots.slots[i];
        if (shot->flag == SHOT_REMOVE) {
            shot->flag = SHOT_FREE;
            continue;
        }
        if (shot->flag == SHOT_FREE) {
            continue;
        }
        M_Steer(shot, homing);
        if (!M_Move(&shot->position, &shot->previous, shot->velocity)) {
            shot->flag = SHOT_REMOVE;
            continue;
        }
        SHOT_ALIVE_ENTRY *const alive = &m_Shots.alive[m_Shots.alive_count++];
        alive->position = shot->position;
        alive->index = i;
        shot->age++;
    }
    for (size_t i = 0; i < HIT_CAPACITY; i++) {
        SHOT_HIT *const hit = &m_Shots.hits[i];
        if (hit->age >= HIT_FRAMES + 1) {
            hit->age = 0;
        }
        if (hit->age == 0) {
            continue;
        }
        if (!M_Move(&hit->position, &hit->previous, hit->velocity)) {
            hit->age = HIT_FRAMES + HIT_CELS + 2;
            continue;
        }
        hit->age++;
        if (hit->age % HIT_FRAMES_PER_CEL == 1) {
            hit->pattern++;
        }
    }
}

uint16_t ShotPool_Hit(
    const MATH16_VECTOR center, const MATH16_VECTOR radius,
    const bool against_boss, const SHOT_BOMB *const bomb, const uint16_t frame)
{
    ASSERT(m_Shots.active);
    uint16_t damage = M_HitShots(center, radius, nullptr, frame, nullptr);
    const CHARACTER character = m_Shots.character;
    if (bomb != nullptr) {
        if (against_boss) {
            damage /= 4;
        }
        if ((frame & 3) == 0) {
            damage = (uint16_t)(damage + m_BombDamage[character]);
        }
        const int16_t left = Math16_Wrap(center.x - radius.x);
        const int16_t top = Math16_Wrap(center.y - radius.y);
        const uint16_t width = (uint16_t)(radius.x * 2);
        if (character == CHARACTER_MARISA && bomb->frame >= 16
            && bomb->frame < 80 && bomb->frame % 4 == 0
            && (uint16_t)(bomb->player.x - left) <= width
            && (uint16_t)bomb->player.y >= (uint16_t)top) {
            damage = (uint16_t)(damage + 22);
        }
    }
    if (against_boss) {
        if (character == CHARACTER_MARISA || character == CHARACTER_MIMA) {
            damage = M_FourFifths(damage);
        } else if (m_Shots.extra) {
            damage = (uint16_t)(damage * 5u) / 4;
        } else if (character == CHARACTER_REIMU) {
            damage = (uint16_t)(damage * 8u) / 7;
        }
    } else {
        if (m_Shots.extra && character == CHARACTER_REIMU) {
            damage = M_FourFifths(damage);
        }
        if (character == CHARACTER_YUUKA) {
            damage = M_FourFifths(damage);
        }
    }
    Score_Add(damage);
    return damage;
}

uint16_t ShotPool_HitReflect(
    const MATH16_VECTOR center, const MATH16_VECTOR radius,
    const MATH16_VECTOR player, const uint16_t frame, bool *const player_hit)
{
    ASSERT(m_Shots.active && player_hit != nullptr);
    const uint16_t damage =
        M_HitShots(center, radius, &player, frame, player_hit);
    Score_Add(damage);
    return damage;
}

void ShotPool_Invalidate(void)
{
    ASSERT(m_Shots.active);
    for (size_t i = 0; i < SHOT_CAPACITY; i++) {
        if (m_Shots.slots[i].flag != SHOT_FREE) {
            Background_Invalidate(m_Shots.slots[i].previous, 16, 16);
        }
    }
    for (size_t i = 0; i < HIT_CAPACITY; i++) {
        if (m_Shots.hits[i].age != 0) {
            Background_Invalidate(m_Shots.hits[i].previous, 16, 16);
        }
    }
}

void ShotPool_Draw(const bool scroll_active)
{
    ASSERT(m_Shots.active);
    for (uint16_t i = 0; i < m_Shots.alive_count; i++) {
        const SHOT_ALIVE_ENTRY *const alive = &m_Shots.alive[i];
        if (alive->position.x == NO_TARGET) {
            continue;
        }
        const SHOT *const shot = &m_Shots.slots[alive->index];
        const uint8_t pattern = (uint8_t)(shot->pattern + (shot->age & 1));
        M_DrawPattern(pattern, alive->position, scroll_active);
    }
    for (size_t i = 0; i < HIT_CAPACITY; i++) {
        const SHOT_HIT *const hit = &m_Shots.hits[i];
        if (hit->age > 0 && hit->age < HIT_FRAMES + 1) {
            M_DrawPattern(hit->pattern, hit->position, scroll_active);
        }
    }
}
