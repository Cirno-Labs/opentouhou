#include "th04/shot_pool.h"

#include "th04/background.h"
#include "th04/display/draw.h"
#include "th04/display/video.h"
#include "th04/hud.h"
#include "th04/score.h"
#include "th04/spark_pool.h"

#include "core/base/assert.h"
#include "core/base/utils.h"
#include "pc98/zun/random.h"

#include <string.h>

#define SHOT_CAPACITY 68
#define SHOT_SIZE 18
#define SHOT_TAIL_SIZE 180

typedef enum {
    SHOT_FREE,
    SHOT_ALIVE,
    SHOT_HIT,
    SHOT_REMOVE = 18,
} SHOT_FLAG;

typedef struct {
    uint8_t flag;
    uint8_t age;
    MATH16_VECTOR position;
    MATH16_VECTOR previous;
    MATH16_VECTOR velocity;
    int16_t pattern;
    uint8_t damage;
    uint8_t angle;
} SHOT;

typedef struct {
    MATH16_VECTOR position;
    uint16_t index;
} SHOT_ALIVE_ENTRY;

// One volley of main shots: the player's and options' centers, the
// homing target, if any, and the angle of the fan's next shot.
typedef struct {
    MATH16_VECTOR player;
    MATH16_VECTOR options;
    MATH16_VECTOR homing;
    int16_t angle;
    uint8_t level;
    bool target;
} SHOT_VOLLEY;

// One shot type's main shots. pattern is the sprite of the single shot
// below level 2. From level 2 up, prepare (optional) runs first, count
// sizes the volley and sets its first angle, and shoot places each shot
// as remaining counts down.
typedef struct {
    int16_t pattern;
    void (*prepare)(const SHOT_VOLLEY *volley);
    uint8_t (*count)(SHOT_VOLLEY *volley);
    void (*shoot)(SHOT_VOLLEY *volley, SHOT *shot, uint8_t remaining);
} SHOT_STRATEGY;

typedef struct {
    SHOT_POWER power;
    SHOT slots[SHOT_CAPACITY];
    uint8_t tail[SHOT_TAIL_SIZE];
    SHOT_ALIVE_ENTRY alive[SHOT_CAPACITY];
    uint16_t alive_count;
    uint16_t allocation_cursor;
    uint8_t occupied_budget;
    uint8_t time;
    uint8_t reimu_cycle;
    uint8_t spark_cycle;
    uint8_t reset_unknown;
    uint16_t laser_time;
    uint8_t laser_style;
    uint8_t laser_ring_cycle;
    MATH16_VECTOR laser_position;
    MATH16_VECTOR laser_previous;
    const SHOT_STRATEGY *strategy;
    const BFNT_PATTERN_BANK *patterns;
    bool active;
} SHOT_POOL;

static const uint8_t m_Thresholds[] = { 6, 12, 16, 24, 32, 48, 72, 96, 128 };
static const uint16_t m_LaserFrames[] = { 64, 72, 88, 104, 128, 144, 168, 192 };
static const uint8_t m_LaserStyles[] = { 0, 0, 1, 1, 2, 3, 3, 4 };
static const uint8_t m_LaserDots[] = { 0x18, 0x3c, 0x7e, 0xbd, 0xff };
static const uint8_t m_ReimuACount[] = { 1, 2, 3, 3, 3, 5, 7, 7 };
static const uint8_t m_ReimuBCount[] = { 1, 2, 3, 3, 3, 3, 5, 7 };
static const uint8_t m_MarisaBCount[] = { 3, 4, 4, 5, 7, 7, 8, 10 };
static const uint8_t m_ReimuADamage[] = { 8, 8, 7, 7, 7, 6 };
static const int16_t m_ReimuBAngles[] = { -57, -50, -71, -78 };
static const int16_t m_MarisaOffsets4[] = { -16, -32, 16, 32 };
static const int16_t m_MarisaOffsets6[] = { -16, -32, -48, 16, 32, 48 };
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

static int16_t M_ReadWord(const uint8_t *const bytes)
{
    return Math16_Wrap(bytes[0] | ((uint16_t)bytes[1] << 8));
}

static void M_WriteWord(uint8_t *const bytes, const int16_t value)
{
    bytes[0] = (uint8_t)value;
    bytes[1] = (uint8_t)((uint16_t)value >> 8);
}

static void M_ReadShot(const size_t index, SHOT *const shot)
{
    if (index < SHOT_CAPACITY) {
        *shot = m_Shots.slots[index];
        return;
    }
    const size_t offset = (index - SHOT_CAPACITY) * SHOT_SIZE;
    ASSERT(offset + SHOT_SIZE <= SHOT_TAIL_SIZE);
    const uint8_t *const bytes = m_Shots.tail + offset;
    shot->flag = bytes[0];
    shot->age = bytes[1];
    shot->position.x = M_ReadWord(bytes + 2);
    shot->position.y = M_ReadWord(bytes + 4);
    shot->previous.x = M_ReadWord(bytes + 6);
    shot->previous.y = M_ReadWord(bytes + 8);
    shot->velocity.x = M_ReadWord(bytes + 10);
    shot->velocity.y = M_ReadWord(bytes + 12);
    shot->pattern = M_ReadWord(bytes + 14);
    shot->damage = bytes[16];
    shot->angle = bytes[17];
}

static void M_WriteShot(const size_t index, const SHOT *const shot)
{
    if (index < SHOT_CAPACITY) {
        m_Shots.slots[index] = *shot;
        return;
    }
    const size_t offset = (index - SHOT_CAPACITY) * SHOT_SIZE;
    ASSERT(offset + SHOT_SIZE <= SHOT_TAIL_SIZE);
    uint8_t *const bytes = m_Shots.tail + offset;
    bytes[0] = shot->flag;
    bytes[1] = shot->age;
    M_WriteWord(bytes + 2, shot->position.x);
    M_WriteWord(bytes + 4, shot->position.y);
    M_WriteWord(bytes + 6, shot->previous.x);
    M_WriteWord(bytes + 8, shot->previous.y);
    M_WriteWord(bytes + 10, shot->velocity.x);
    M_WriteWord(bytes + 12, shot->velocity.y);
    M_WriteWord(bytes + 14, shot->pattern);
    bytes[16] = shot->damage;
    bytes[17] = shot->angle;
}

static void M_ImportTail(const SHOT_TAIL_VALUES *const tail)
{
    m_Shots.tail[100] = tail->mask_color;
    m_Shots.tail[106] = tail->background_state;
    m_Shots.tail[107] = tail->background_fade;
    for (size_t i = 0; i < ARRAY_SIZE(tail->shapes); i++) {
        uint8_t *const bytes = m_Shots.tail + 108 + i * 6;
        M_WriteWord(bytes, tail->shapes[i].position.x);
        M_WriteWord(bytes + 2, tail->shapes[i].position.y);
        bytes[4] = tail->shapes[i].angle;
        bytes[5] = tail->shapes[i].speed;
    }
}

static void M_ExportTail(SHOT_TAIL_VALUES *const tail)
{
    tail->mask_color = m_Shots.tail[100];
    tail->background_state = m_Shots.tail[106];
    tail->background_fade = m_Shots.tail[107];
    for (size_t i = 0; i < ARRAY_SIZE(tail->shapes); i++) {
        const uint8_t *const bytes = m_Shots.tail + 108 + i * 6;
        tail->shapes[i].position.x = M_ReadWord(bytes);
        tail->shapes[i].position.y = M_ReadWord(bytes + 2);
        tail->shapes[i].angle = bytes[4];
        tail->shapes[i].speed = bytes[5];
    }
}

static void M_ResetAllocation(void)
{
    m_Shots.allocation_cursor = 0;
    m_Shots.occupied_budget = 0;
}

static bool M_Allocate(
    const MATH16_VECTOR player, SHOT *const shot, size_t *const index)
{
    while (m_Shots.occupied_budget < SHOT_CAPACITY) {
        *index = m_Shots.allocation_cursor++;
        M_ReadShot(*index, shot);
        if (shot->flag != SHOT_FREE) {
            m_Shots.occupied_budget++;
            continue;
        }
        shot->flag = SHOT_ALIVE;
        shot->age = 0;
        shot->position = player;
        shot->velocity.x = 0;
        shot->velocity.y = -192;
        return true;
    }
    return false;
}

static void M_Offset(SHOT *const shot, const int16_t pixels)
{
    shot->position.x = Math16_Wrap(shot->position.x + pixels * 16);
}

static void M_Aim(SHOT *const shot, const int16_t angle)
{
    shot->velocity = m_Velocities[(uint8_t)angle];
}

static int16_t M_Jitter(const uint16_t mask, const int16_t base)
{
    return Math16_Wrap((Random_RingU16() & mask) + base);
}

static void M_Home(
    SHOT *const shot, const MATH16_VECTOR player, const MATH16_VECTOR homing,
    const int16_t offset)
{
    const uint8_t angle = Math16_AngleAbs32(
        Math16_Wrap(homing.y - player.y),
        Math16_Wrap(homing.x - shot->position.x));
    M_Aim(shot, angle + offset);
}

static void M_FireLaser(
    const uint8_t level, const MATH16_VECTOR player,
    const MATH16_VECTOR options)
{
    if (m_Shots.laser_time == 0) {
        m_Shots.laser_time = m_LaserFrames[level - 2];
        m_Shots.laser_style = m_LaserStyles[level - 2];
        m_Shots.laser_position = options;
        m_Shots.laser_previous = options;
        m_Shots.laser_ring_cycle = 0;
    }
    if (m_Shots.laser_time < 48) {
        return;
    }
    m_Shots.laser_ring_cycle++;
    if (m_Shots.laser_ring_cycle <= 4) {
        M_ResetAllocation();
        for (int16_t side = -24; side <= 24; side += 48) {
            SHOT shot;
            size_t index;
            if (M_Allocate(player, &shot, &index)) {
                shot.pattern = 70;
                shot.damage = 9;
                shot.velocity.y = -288;
                shot.position.x = Math16_Wrap(options.x + side * 16);
                M_WriteShot(index, &shot);
            }
        }
    } else if (m_Shots.laser_ring_cycle >= 8) {
        m_Shots.laser_ring_cycle = 0;
    }
}

// Reimu's volleys gain extra shots on every second or third volley,
// counted from the first volley of each press.
static bool M_ReimuExtra(const bool restart, const uint8_t divisor)
{
    if (restart && m_Shots.time == 18) {
        m_Shots.reimu_cycle = 0;
    }
    const bool extra = m_Shots.reimu_cycle % divisor == 0;
    m_Shots.reimu_cycle++;
    return extra;
}

// Reimu A: the main fan and homing side shots.

static uint8_t M_CountReimuA(SHOT_VOLLEY *const volley)
{
    const uint8_t level = volley->level;
    const bool extra = M_ReimuExtra(level != 8, level <= 4 ? 3 : 2);
    volley->angle = level == 5 || level == 6 ? -72 : -70;
    return m_ReimuACount[level - 2] + ((level != 8 && extra) ? 2 : 0);
}

static void M_ShootReimuA(
    SHOT_VOLLEY *const volley, SHOT *const shot, const uint8_t remaining)
{
    const uint8_t level = volley->level;
    if (level == 2 && remaining == 1) {
        M_Aim(shot, M_Jitter(15, -72));
        shot->pattern = 28;
        shot->damage = 10;
    } else if (level == 3 && remaining <= 2) {
        M_Offset(shot, remaining == 2 ? -8 : 8);
        shot->pattern = 28;
        shot->damage = 9;
    } else if (level >= 4 && remaining <= 3) {
        M_Aim(shot, volley->angle);
        volley->angle += level == 5 || level == 6 ? 8 : 6;
        shot->pattern = 28;
        shot->damage = m_ReimuADamage[level - 4];
    } else if (level >= 7 && remaining <= 5) {
        M_Offset(shot, remaining == 5 ? -24 : 24);
        M_Aim(shot, remaining == 5 ? -72 : -56);
        shot->pattern = 28;
        shot->damage = 7;
    } else {
        const int left_remaining = level == 2 //
            ? 3
            : level == 3 //
                ? 4
                : level <= 6 //
                    ? 5
                    : remaining <= 7 //
                        ? 7
                        : 9;
        const bool left = remaining == left_remaining;
        M_Offset(shot, left ? -24 : 24);
        shot->pattern = 30;
        shot->damage = level <= 3 //
            ? 10
            : level <= 5 //
                ? 9
                : level == 6 //
                    ? 8
                    : 7;
        if (level == 9 && remaining <= 7) {
            shot->damage = 5;
            if (volley->target) {
                M_Home(shot, volley->player, volley->homing, M_Jitter(7, -4));
            } else {
                M_Aim(shot, remaining == 7 ? -76 : -52);
            }
        } else if (volley->target) {
            const int16_t offset = level == 9 ? 0 : M_Jitter(7, -4);
            M_Home(shot, volley->player, volley->homing, offset);
        }
    }
}

// Reimu B: the main fan and spreading side shots.

static uint8_t M_CountReimuB(SHOT_VOLLEY *const volley)
{
    const uint8_t level = volley->level;
    const bool extra = M_ReimuExtra(true, level <= 3 ? 3 : 2);
    volley->angle = level >= 8 ? -72 : -70;
    return m_ReimuBCount[level - 2] + (extra ? (level <= 4 ? 2 : 4) : 0);
}

static void M_ShootReimuB(
    SHOT_VOLLEY *const volley, SHOT *const shot, const uint8_t remaining)
{
    const uint8_t level = volley->level;
    const uint8_t core =
        level == 2 ? 1 : (level == 3 ? 2 : (level <= 7 ? 3 : 5));
    if (remaining <= core) {
        if (level == 2) {
            M_Aim(shot, M_Jitter(15, -72));
        } else if (level == 3) {
            M_Offset(shot, remaining == 2 ? -8 : 8);
        } else {
            M_Aim(shot, volley->angle);
            volley->angle += level == 5 ? 7 : (level >= 8 ? 4 : 6);
        }
        shot->pattern = 28;
        shot->damage = level <= 2 ? 10 : (level <= 4 ? 9 : 8);
        return;
    }
    int16_t angle = -54;
    if (level <= 4) {
        const bool left = remaining == core + 2;
        M_Offset(shot, left ? -24 : 24);
        angle = left ? -72 : -56;
    } else if (level <= 8) {
        angle = m_ReimuBAngles[remaining - core - 1];
        M_Offset(shot, remaining - core >= 3 ? -24 : 24);
    } else {
        switch (remaining) {
        case 11:
        case 10:
            angle = -64;
            break;
        case 9:
            angle = -84;
            break;
        case 8:
            angle = -44;
            break;
        case 7:
            angle = -74;
            break;
        default:
            angle = -54;
            break;
        }
        M_Offset(shot, (remaining & 1) != 0 ? -24 : 24);
    }
    M_Aim(shot, angle);
    shot->pattern = 32;
    shot->damage = level == 2 ? 10 : 9;
}

// Marisa A: the main fan, with the options firing the laser.

static void M_PrepareMarisaA(const SHOT_VOLLEY *const volley)
{
    M_FireLaser(volley->level, volley->player, volley->options);
}

static uint8_t M_CountMarisaA(SHOT_VOLLEY *const volley)
{
    const uint8_t level = volley->level;
    volley->angle = level <= 7 ? -72 : -76;
    return level == 2 ? 1 : (level <= 4 ? 2 : (level <= 7 ? 3 : 5));
}

static void M_ShootMarisaA(
    SHOT_VOLLEY *const volley, SHOT *const shot, const uint8_t remaining)
{
    const uint8_t level = volley->level;
    shot->pattern = 34;
    if (level == 2) {
        M_Aim(shot, M_Jitter(7, -68));
        shot->damage = 9;
    } else if (level <= 4) {
        M_Offset(shot, remaining == 2 ? -8 : 8);
        shot->damage = 9;
    } else {
        M_Aim(shot, volley->angle);
        volley->angle += level <= 7 ? 8 : 6;
        shot->damage = level <= 7 ? 8 : 7;
    }
}

// Marisa B: the main fan and side shots.

static uint8_t M_CountMarisaB(SHOT_VOLLEY *const volley)
{
    const uint8_t level = volley->level;
    volley->angle = level <= 6 ? -72 : -74;
    return m_MarisaBCount[level - 2];
}

static void M_ShootMarisaB(
    SHOT_VOLLEY *const volley, SHOT *const shot, const uint8_t remaining)
{
    const uint8_t level = volley->level;
    const uint8_t core =
        level == 2 ? 1 : (level <= 4 ? 2 : (level <= 7 ? 3 : 4));
    if (remaining > core) {
        shot->pattern = 36;
        shot->damage = level <= 4 ? 6 : (level <= 8 ? 5 : 4);
        if (level <= 5) {
            M_Offset(shot, remaining == core + 2 ? -24 : 24);
            if (level >= 4) {
                shot->velocity = Math16_ToVector(256, M_Jitter(7, -68));
            } else {
                shot->velocity.y = -256;
            }
        } else {
            const int16_t *const offsets =
                level == 9 ? m_MarisaOffsets6 : m_MarisaOffsets4;
            M_Offset(shot, offsets[remaining - core - 1]);
            shot->velocity.y = -256;
        }
        return;
    }
    shot->pattern = 34;
    if (level == 2) {
        M_Aim(shot, M_Jitter(7, -68));
        shot->damage = 10;
    } else if (level <= 4) {
        M_Offset(shot, remaining == 2 ? -8 : 8);
        shot->damage = 9;
    } else {
        if (level >= 8 && remaining == 3) {
            M_Offset(shot, -8);
        }
        if (level >= 8 && remaining == 2) {
            M_Offset(shot, 8);
        }
        M_Aim(shot, volley->angle);
        if (!(level >= 8 && remaining == 3)) {
            volley->angle += level <= 6 ? 8 : 10;
        }
        shot->damage = level <= 6 ? 9 : 8;
    }
}

static const SHOT_STRATEGY m_Strategies[CHARACTER_COUNT][SHOT_COUNT] = {
    [CHARACTER_REIMU] = {
        [SHOT_A] = {
            .pattern = 28,
            .count = M_CountReimuA,
            .shoot = M_ShootReimuA,
        },
        [SHOT_B] = {
            .pattern = 28,
            .count = M_CountReimuB,
            .shoot = M_ShootReimuB,
        },
    },
    [CHARACTER_MARISA] = {
        [SHOT_A] = {
            .pattern = 34,
            .prepare = M_PrepareMarisaA,
            .count = M_CountMarisaA,
            .shoot = M_ShootMarisaA,
        },
        [SHOT_B] = {
            .pattern = 34,
            .count = M_CountMarisaB,
            .shoot = M_ShootMarisaB,
        },
    },
};

static void M_Fire(
    const MATH16_VECTOR player, const MATH16_VECTOR options,
    const MATH16_VECTOR homing)
{
    const SHOT_STRATEGY *const strategy = m_Shots.strategy;
    SHOT_VOLLEY volley = {
        .player = player,
        .options = options,
        .homing = homing,
        .level = m_Shots.power.level,
        .target = homing.y != -15984,
    };
    if (volley.level >= 2 && strategy->prepare != nullptr) {
        strategy->prepare(&volley);
    }
    M_ResetAllocation();
    if (volley.level < 2) {
        SHOT shot;
        size_t index;
        if (M_Allocate(player, &shot, &index)) {
            shot.pattern = strategy->pattern;
            shot.damage = 10;
            if (volley.level == 1) {
                M_Aim(&shot, M_Jitter(7, -68));
            }
            M_WriteShot(index, &shot);
        }
        return;
    }
    const uint8_t count = strategy->count(&volley);
    for (uint8_t remaining = count; remaining != 0; remaining--) {
        SHOT shot;
        size_t index;
        if (!M_Allocate(player, &shot, &index)) {
            break;
        }
        strategy->shoot(&volley, &shot, remaining);
        M_WriteShot(index, &shot);
    }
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

static void M_ColorByte(
    const uint16_t address, const uint8_t mask, const uint8_t color)
{
    for (size_t bit = 0; bit < 8; bit++) {
        if ((mask & (0x80u >> bit)) != 0) {
            Video_WritePixel(((uint32_t)address & 32767) * 8 + bit, 0, color);
        }
    }
}

static void M_DrawLaserColumn(
    const int16_t left, const int16_t top, const uint16_t height,
    const uint8_t cel, const uint8_t color)
{
    const uint8_t shift = (uint16_t)left & 7;
    const uint16_t dots = m_LaserDots[cel];
    const uint16_t mask = shift == 0
        ? dots
        : (uint16_t)((dots >> shift) | (dots << (16 - shift)));
    const uint16_t shifted = (uint16_t)((uint16_t)top << 6);
    uint16_t address = (uint16_t)((left >> 3) + shifted + (shifted >> 2));
    const uint16_t rows = height >> 4;
    uint16_t first = rows;
    uint16_t after = 0;
    if ((uint16_t)(rows + top) > 400) {
        first = (uint16_t)(400 - top);
        after = (uint16_t)(rows - first);
    }
    const uint32_t count = first == 0 ? 65536 : first;
    for (uint32_t row = 0; row < count; row++) {
        M_ColorByte(address, (uint8_t)mask, color);
        if ((mask & 0xff00) != 0) {
            M_ColorByte((uint16_t)(address + 1), mask >> 8, color);
        }
        address = (uint16_t)(address + 80);
    }
    if (after != 0) {
        address = (uint16_t)(address - 32000);
        for (uint32_t row = 0; row < after; row++) {
            M_ColorByte(address, (uint8_t)mask, color);
            if ((mask & 0xff00) != 0) {
                M_ColorByte((uint16_t)(address + 1), mask >> 8, color);
            }
            address = (uint16_t)(address + 80);
        }
    }
}

static void M_DrawLaser(const uint16_t frame, const bool scroll_active)
{
    uint8_t cel;
    if (m_Shots.laser_style == 0 || m_Shots.laser_time <= 40) {
        cel = 0;
    } else if (m_Shots.laser_style == 1 || m_Shots.laser_time <= 48) {
        cel = 1;
    } else if (m_Shots.laser_style == 2 || m_Shots.laser_time <= 56) {
        cel = 2;
    } else {
        cel = m_Shots.laser_style == 3 ? 3 : 4;
    }
    const int16_t top = M_Top(256, scroll_active);
    for (int16_t side = -28; side <= 20; side += 48) {
        const int16_t left =
            Math16_Wrap(Math16_ToPixel(m_Shots.laser_position.x) + 32 + side);
        M_DrawLaserColumn(
            left, top, (uint16_t)m_Shots.laser_position.y, cel,
            8 + (frame & 1));
    }
}

void ShotPool_Begin(
    const CHARACTER character, const SHOT_TYPE type,
    const BFNT_PATTERN_BANK *const small_patterns)
{
    ASSERT(character >= 0 && character < CHARACTER_COUNT);
    ASSERT(type >= 0 && type < SHOT_COUNT);
    ASSERT(
        small_patterns != nullptr && small_patterns->bytes != nullptr
        && small_patterns->width == 16 && small_patterns->height == 16
        && small_patterns->count >= 44);
    memset(&m_Shots, 0, sizeof(m_Shots));
    m_Shots.strategy = &m_Strategies[character][type];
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
    memset(m_Shots.slots, 0, sizeof(m_Shots.slots));
}

void ShotPool_ResetFiring(void)
{
    ASSERT(m_Shots.active);
    m_Shots.time = 0;
    m_Shots.laser_time = 0;
    m_Shots.laser_style = 0;
    m_Shots.reset_unknown = 0;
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

void ShotPool_LimitLaser(void)
{
    ASSERT(m_Shots.active);
    if (m_Shots.laser_time > 33) {
        m_Shots.laser_time = 33;
    }
}

bool ShotPool_UpdateFire(
    const bool pressed, const MATH16_VECTOR player, const MATH16_VECTOR options,
    const MATH16_VECTOR homing, SHOT_TAIL_VALUES *const tail)
{
    ASSERT(m_Shots.active && tail != nullptr);
    bool fired = false;
    if (pressed && m_Shots.time <= 1) {
        m_Shots.time = 18;
        fired = true;
    } else if (m_Shots.time != 0) {
        m_Shots.time--;
        fired = m_Shots.time == 12 || m_Shots.time == 6;
    }
    if (fired) {
        M_ImportTail(tail);
        M_Fire(player, options, homing);
        M_ExportTail(tail);
    }
    return fired;
}

void ShotPool_Update(const MATH16_VECTOR options)
{
    ASSERT(m_Shots.active);
    m_Shots.alive_count = 0;
    for (size_t i = 0; i < SHOT_CAPACITY; i++) {
        SHOT *const shot = &m_Shots.slots[i];
        if (shot->flag >= SHOT_REMOVE) {
            shot->flag = SHOT_FREE;
        }
        if (shot->flag == SHOT_FREE) {
            continue;
        }
        shot->previous = shot->position;
        shot->position.x = Math16_Wrap(shot->position.x + shot->velocity.x);
        shot->position.y = Math16_Wrap(shot->position.y + shot->velocity.y);
        if (shot->position.x <= -128 || shot->position.x >= 6272
            || shot->position.y <= -128 || shot->position.y >= 6016) {
            shot->flag = SHOT_REMOVE;
            continue;
        }
        if (shot->flag > SHOT_ALIVE) {
            shot->flag++;
            if ((shot->flag & 3) == SHOT_HIT) {
                shot->pattern = Math16_Wrap(shot->pattern + 1);
            }
        } else {
            SHOT_ALIVE_ENTRY *const alive =
                &m_Shots.alive[m_Shots.alive_count++];
            alive->position = shot->position;
            alive->index = i;
            shot->age++;
        }
    }
    if (m_Shots.laser_time != 0) {
        m_Shots.laser_previous = m_Shots.laser_position;
        m_Shots.laser_position = options;
        m_Shots.laser_time--;
    }
}

uint16_t ShotPool_Hit(
    const MATH16_VECTOR center, const MATH16_VECTOR radius,
    const bool against_boss, const bool bombing, const uint16_t frame)
{
    ASSERT(m_Shots.active);
    const int16_t left = Math16_Wrap(center.x - radius.x);
    const int16_t top = Math16_Wrap(center.y - radius.y);
    const uint16_t width = (uint16_t)(radius.x * 2);
    const uint16_t height = (uint16_t)(radius.y * 2);
    uint16_t damage = 0;
    uint8_t hits = 0;
    for (size_t i = 0; i < m_Shots.alive_count; i++) {
        const SHOT_ALIVE_ENTRY *const alive = &m_Shots.alive[i];
        if ((uint16_t)(alive->position.x - left) > width
            || (uint16_t)(alive->position.y - top) > height) {
            continue;
        }
        SHOT *const shot = &m_Shots.slots[alive->index];
        shot->flag = SHOT_HIT;
        shot->velocity.x /= 6;
        shot->velocity.y /= 6;
        shot->pattern = 40;
        hits++;
        damage = (uint16_t)(damage + shot->damage / hits);
        m_Shots.spark_cycle++;
        if ((m_Shots.spark_cycle & 1) != 0) {
            SparkPool_AddRandom(shot->position, 128, 1);
        }
    }
    if (bombing) {
        if ((frame & 3) == 0) {
            damage = (uint16_t)(damage + 5);
        }
        if (against_boss) {
            damage /= 4;
        }
    }
    if ((frame & 1) != 0 && m_Shots.laser_time > 32
        && (uint16_t)top <= (uint16_t)m_Shots.laser_position.y) {
        for (int16_t side = -24; side <= 24; side += 48) {
            const int16_t x = Math16_Wrap(m_Shots.laser_position.x + side * 16);
            if ((uint16_t)(x - left) <= width) {
                damage = (uint16_t)(damage + 3);
                m_Shots.spark_cycle++;
                if ((m_Shots.spark_cycle & 3) == 0) {
                    const MATH16_VECTOR point = { x, center.y };
                    SparkPool_AddRandom(point, 128, 1);
                }
            }
        }
    }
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
    if (m_Shots.laser_time >= 32) {
        const uint16_t height = m_Shots.laser_previous.y / 16;
        for (int16_t side = -24; side <= 24; side += 48) {
            const MATH16_VECTOR center = {
                Math16_Wrap(m_Shots.laser_previous.x + side * 16),
                m_Shots.laser_previous.y / 2,
            };
            Background_Invalidate(center, 8, height);
        }
    }
}

void ShotPool_Draw(const uint16_t frame, const bool scroll_active)
{
    ASSERT(m_Shots.active);
    if (m_Shots.laser_time > 32) {
        M_DrawLaser(frame, scroll_active);
    }
    for (size_t i = SHOT_CAPACITY; i != 0; i--) {
        const SHOT *const shot = &m_Shots.slots[i - 1];
        if (shot->flag == SHOT_FREE || shot->flag >= SHOT_REMOVE) {
            continue;
        }
        uint8_t pattern = (uint8_t)shot->pattern;
        if (shot->flag == SHOT_ALIVE) {
            pattern = (uint8_t)(pattern + (shot->age & 1));
        }
        ASSERT(pattern >= 28);
        const int16_t left = Math16_Wrap(Math16_ToPixel(shot->position.x) + 24);
        const int16_t top =
            M_Top(Math16_Wrap(shot->position.y + 128), scroll_active);
        Draw_PackedTinyPattern(m_Shots.patterns, pattern - 28, left, top, 16);
    }
}
