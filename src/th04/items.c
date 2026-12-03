#include "th04/items.h"

#include "th04/audio.h"
#include "th04/background.h"
#include "th04/bullets.h"
#include "th04/display/draw.h"
#include "th04/hud.h"
#include "th04/performance.h"
#include "th04/point_numbers.h"
#include "th04/random.h"
#include "th04/score.h"
#include "th04/shots.h"
#include "th04/transition.h"

#include "core/base/assert.h"
#include "core/base/utils.h"

#include <string.h>

#define ITEM_COUNT 32
#define SPLASH_COUNT 8

typedef enum {
    ITEM_FREE,
    ITEM_ALIVE,
    ITEM_REMOVE,
} ITEM_FLAG;

typedef struct {
    uint8_t flag;
    uint8_t unused;
    MATH16_VECTOR current;
    MATH16_VECTOR previous;
    MATH16_VECTOR velocity;
    uint8_t kind;
    uint8_t unknown;
    int16_t pattern;
    int16_t pulled;
} ITEM;

typedef struct {
    uint8_t flag;
    uint8_t time;
    MATH16_VECTOR center;
    int16_t radius;
    int16_t previous_radius;
} ITEM_SPLASH;

static struct {
    ITEMS view;
    ITEM slots[36];
    ITEM_SPLASH splashes[9];
    SESSION *session;
    const PATTERN_BANK *patterns;
    uint8_t splash_cursor;
    uint8_t drop_cycle;
    uint8_t dream_count;
    uint8_t performance_raise;
    uint8_t performance_lower;
    bool pulling;
    bool active;
} m_Items;

const ITEMS *const g_Items = &m_Items.view;

static const uint8_t m_Drops[64] = {
    0, 1, 0, 0, 1, 1, 0, 1, 0, 1, 1, 1, 0, 0, 0, 2, 1, 0, 1, 1, 0, 0,
    1, 0, 1, 0, 0, 0, 1, 1, 1, 2, 0, 1, 0, 0, 1, 1, 0, 1, 0, 1, 1, 1,
    0, 0, 0, 2, 1, 0, 1, 1, 0, 0, 1, 0, 1, 0, 0, 0, 1, 1, 1, 3,
};

static const uint16_t m_DreamScores[8] = {
    0, 100, 200, 400, 600, 800, 1000, 1280,
};

static const uint16_t m_OverflowScores[43] = {
    1,   1,   2,   3,   4,    5,    6,    7,    8,    9,    10,
    20,  30,  40,  50,  60,   70,   80,   90,   100,  150,  200,
    250, 300, 350, 400, 450,  500,  550,  600,  650,  700,  750,
    800, 850, 900, 950, 1000, 1050, 1100, 1200, 1250, 1280,
};

static const MATH16_VECTOR m_MissVelocities[3][5] = {
    { { 0, -48 }, { 12, -56 }, { 24, -64 }, { 36, -72 }, { 48, -80 } },
    { { -24, -48 }, { -12, -56 }, { 0, -64 }, { 12, -56 }, { 24, -48 } },
    { { 0, -48 }, { -12, -56 }, { -24, -64 }, { -36, -72 }, { -48, -80 } },
};

static void M_AddSplash(const MATH16_VECTOR center)
{
    ITEM_SPLASH *const splash = &m_Items.splashes[m_Items.splash_cursor];
    m_Items.splash_cursor++;
    if (m_Items.splash_cursor >= SPLASH_COUNT) {
        m_Items.splash_cursor = 0;
    }
    if (splash->flag != ITEM_FREE) {
        return;
    }
    splash->flag = ITEM_ALIVE;
    splash->center = center;
    splash->radius = 32;
    splash->time = 16;
    splash->previous_radius = 32;
}

static void M_LowerPerformance(const uint8_t kind)
{
    switch (kind) {
    case ITEM_POWER:
    case ITEM_BIG_POWER:
        m_Items.performance_lower++;
        break;
    case ITEM_POINT:
        m_Items.performance_lower += 2;
        break;
    case ITEM_DREAM:
        m_Items.performance_lower += 4;
        break;
    case ITEM_BOMB:
        Performance_Lower(2);
        break;
    case ITEM_LIFE:
        Performance_Lower(4);
        break;
    }
    if (m_Items.performance_lower >= 64) {
        m_Items.performance_lower -= 48;
        Performance_Lower(1);
    }
}

static void M_Collect(const ITEM *const item)
{
    bool yellow = false;
    uint16_t points = 0;
    const uint8_t power = g_ShotPower->power;
    switch (item->kind) {
    case ITEM_POWER:
        if (power < 128) {
            if (power == 127) {
                Transition_ShowPopup(TRANSITION_POPUP_FULL_POWER);
                Bullets_Clear();
            }
            Shots_SetPower(power + 1);
            Shots_RefreshLevel();
            points = 1;
            break;
        }
        {
            const uint16_t overflow = Shots_AddOverflow(1);
            yellow = overflow >= 42;
            points = m_OverflowScores[overflow];
        }
        if (m_Items.pulling) {
            m_Items.performance_raise++;
        }
        break;
    case ITEM_POINT:
        if (item->current.y <= 52 * 16) {
            points = 5120;
            m_Items.performance_raise += 4;
            m_Items.view.max_point_items++;
            yellow = true;
            if (m_Items.pulling) {
                m_Items.performance_raise += 4;
            }
        } else {
            points = (uint16_t)(3300 - item->current.y / 2);
            m_Items.performance_raise += 2;
            if (m_Items.pulling) {
                m_Items.performance_raise += 2;
            }
        }
        m_Items.view.point_items++;
        points = (uint16_t)(points + m_Items.view.dream_score);
        m_Items.view.stage_points++;
        Hud_DrawPointItems(m_Items.view.stage_points);
        break;
    case ITEM_DREAM:
        if (m_Items.dream_count <= 6) {
            m_Items.dream_count++;
        }
        m_Items.view.dream_score = m_DreamScores[m_Items.dream_count];
        points = m_Items.view.dream_score;
        Hud_DrawDream(points);
        m_Items.performance_raise += 2;
        if (m_Items.pulling) {
            m_Items.performance_raise += 2;
        }
        break;
    case ITEM_BIG_POWER:
        if (power < 128) {
            const uint8_t next = power + 10;
            Shots_SetPower(MIN(next, 128));
            if (next >= 128) {
                Transition_ShowPopup(TRANSITION_POPUP_FULL_POWER);
                Bullets_Clear();
            }
            Shots_RefreshLevel();
            points = 1;
            break;
        }
        {
            const uint16_t overflow = Shots_AddOverflow(5);
            points = overflow == 42 ? 2560 : m_OverflowScores[overflow];
            yellow = overflow == 42;
        }
        break;
    case ITEM_BOMB:
        Session_SetResources(
            m_Items.session, m_Items.session->lives,
            (uint8_t)(m_Items.session->bombs + 1));
        points = 100;
        Hud_DrawBombs(m_Items.session->bombs);
        break;
    case ITEM_LIFE:
        Performance_Raise(3);
        Session_SetResources(
            m_Items.session, (uint8_t)(m_Items.session->lives + 1),
            m_Items.session->bombs);
        Hud_DrawLives(m_Items.session->lives);
        Audio_PlayEffect(7);
        Transition_ShowPopup(TRANSITION_POPUP_EXTEND);
        points = 100;
        break;
    case ITEM_FULL_POWER:
        Bullets_Clear();
        Transition_ShowPopup(TRANSITION_POPUP_FULL_POWER);
        Shots_SetPower(128);
        Shots_RefreshLevel();
        points = 100;
        break;
    }
    Score_Add(m_Items.pulling ? (uint16_t)(points * 2u) : points);
    PointNumbers_Add(item->current, points, yellow, m_Items.pulling);
    if (m_Items.performance_raise >= 32) {
        m_Items.performance_raise -= 32;
        Performance_Raise(1);
    }
    m_Items.view.collected++;
}

static int16_t M_PhysicalY(const int16_t y, const bool scroll_active)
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

void Items_Begin(
    SESSION *const session, const PATTERN_BANK *const small_patterns)
{
    ASSERT(!m_Items.active && session->program == PROGRAM_MAIN);
    ASSERT(small_patterns->width == 16 && small_patterns->height == 16);
    ASSERT(small_patterns->count >= 23 && small_patterns->bytes != nullptr);
    memset(&m_Items, 0, sizeof(m_Items));
    m_Items.session = session;
    m_Items.patterns = small_patterns;
    m_Items.active = true;
}

void Items_End(void)
{
    memset(&m_Items, 0, sizeof(m_Items));
}

void Items_ResetPool(void)
{
    ASSERT(m_Items.active);
    memset(m_Items.slots, 0, ITEM_COUNT * sizeof(ITEM));
}

void Items_ResetStageCounters(void)
{
    ASSERT(m_Items.active);
    m_Items.view.stage_points = 0;
    m_Items.dream_count = 0;
}

void Items_StartStage(void)
{
    ASSERT(m_Items.active);
    m_Items.drop_cycle = Random_Next() & 15;
    memset(m_Items.splashes, 0, SPLASH_COUNT * sizeof(ITEM_SPLASH));
    m_Items.splash_cursor = 0;
    m_Items.pulling = false;
    m_Items.view.dream_score = 0;
}

void Items_ResetDreamCount(void)
{
    ASSERT(m_Items.active);
    m_Items.dream_count = 0;
}

void Items_LoseDream(void)
{
    ASSERT(m_Items.active);
    if (m_Items.dream_count != 0) {
        m_Items.dream_count--;
    }
    m_Items.view.dream_score = m_DreamScores[m_Items.dream_count];
    Hud_DrawDream(m_Items.view.dream_score);
}

void Items_SetPull(const bool active)
{
    ASSERT(m_Items.active);
    m_Items.pulling = active;
}

void Items_Add(const MATH16_VECTOR position, ITEM_KIND kind)
{
    ASSERT(m_Items.active && kind >= ITEM_NEXT_DROP && kind <= ITEM_FULL_POWER);
    if (kind == ITEM_NEXT_DROP) {
        m_Items.drop_cycle++;
        if ((m_Items.drop_cycle & 1) != 0) {
            return;
        }
        kind = m_Drops[(m_Items.drop_cycle / 2) % 64];
    }
    for (size_t i = 0; i < ITEM_COUNT; i++) {
        ITEM *const item = &m_Items.slots[i];
        if (item->flag != ITEM_FREE) {
            continue;
        }
        item->flag = ITEM_ALIVE;
        item->unknown = 0;
        item->current = position;
        item->velocity.x = 0;
        item->velocity.y = -48;
        item->kind = kind;
        item->pattern = 44 + kind;
        M_AddSplash(position);
        item->pulled = 0;
        m_Items.view.spawned++;
        return;
    }
}

void Items_AddMiss(const MATH16_VECTOR player)
{
    ASSERT(m_Items.active);
    const uint16_t big_slot = Random_NextRing() % 5;
    while (Random_NextRing() % 5 == big_slot) {}
    const uint8_t field = player.x < 128 * 16 //
        ? 0
        : player.x <= 256 * 16 //
            ? 1
            : 2;
    uint8_t spawned = 0;
    for (size_t i = 0; i < ITEM_COUNT; i++) {
        ITEM *const item = &m_Items.slots[i];
        if (item->flag != ITEM_FREE) {
            continue;
        }
        item->flag = ITEM_ALIVE;
        item->unknown = 0;
        item->current = player;
        item->velocity = m_MissVelocities[field][spawned];
        item->pulled = 0;
        uint8_t kind =
            big_slot == spawned ? ITEM_BIG_POWER : Random_NextRing() & 1;
        if (m_Items.session->lives == 1) {
            kind = ITEM_FULL_POWER;
        }
        item->kind = kind;
        item->pattern = 44 + kind;
        spawned++;
        m_Items.view.spawned++;
        if (spawned >= 5) {
            return;
        }
    }
}

void Items_Update(const MATH16_VECTOR player, const uint8_t miss_time)
{
    ASSERT(m_Items.active);
    for (size_t i = 0; i < ITEM_COUNT; i++) {
        ITEM *const item = &m_Items.slots[i];
        if (item->flag == ITEM_FREE) {
            continue;
        }
        if (item->flag == ITEM_REMOVE) {
            item->flag = ITEM_FREE;
            continue;
        }
        if (m_Items.pulling) {
            item->pulled = 1;
            const uint8_t angle = Math16_Angle(
                Math16_Wrap(player.y - item->current.y),
                Math16_Wrap(player.x - item->current.x));
            item->velocity = Math16_Vector(160, angle);
        } else if (item->pulled != 0) {
            item->velocity.x = 0;
            item->velocity.y = 0;
            item->pulled = 0;
        }
        item->previous = item->current;
        item->current.x = Math16_Wrap(item->current.x + item->velocity.x);
        item->current.y = Math16_Wrap(item->current.y + item->velocity.y);
        const MATH16_VECTOR moved = item->current;
        if (moved.x <= -128 || moved.x >= 392 * 16 || moved.y >= 376 * 16) {
            item->flag = ITEM_REMOVE;
            M_LowerPerformance(item->kind);
            continue;
        }
        if (moved.y < -128) {
            item->current.y = -128;
        }
        if (item->velocity.y >= 0) {
            item->velocity.x = 0;
        }
        if (miss_time == 0 && (uint16_t)(player.x + 384 - moved.x) <= 768
            && (uint16_t)(player.y + 384 - moved.y) <= 608) {
            M_Collect(item);
            Audio_PlayEffect(11);
            item->flag = ITEM_REMOVE;
            continue;
        }
        item->velocity.y = Math16_Wrap(item->velocity.y + 1);
    }
    for (size_t i = 0; i < SPLASH_COUNT; i++) {
        ITEM_SPLASH *const splash = &m_Items.splashes[i];
        if (splash->flag == ITEM_FREE) {
            continue;
        }
        if (splash->flag == ITEM_REMOVE) {
            splash->flag = ITEM_FREE;
            continue;
        }
        splash->previous_radius = splash->radius;
        splash->radius = Math16_Wrap(splash->radius + 32);
        if (splash->radius >= 512) {
            splash->flag = ITEM_REMOVE;
        }
    }
}

void Items_Invalidate(void)
{
    ASSERT(m_Items.active);
    for (size_t i = 0; i < ITEM_COUNT; i++) {
        const ITEM *const item = &m_Items.slots[i];
        if (item->flag != ITEM_FREE) {
            Background_Invalidate(item->previous, 16, 16);
        }
    }
    for (size_t i = 0; i < SPLASH_COUNT; i++) {
        const ITEM_SPLASH *const splash = &m_Items.splashes[i];
        if (splash->flag != ITEM_FREE) {
            const uint16_t extent =
                ((uint16_t)splash->previous_radius >> 3) + 1;
            Background_Invalidate(splash->center, extent, extent);
        }
    }
}

void Items_Draw(const bool scroll_active)
{
    ASSERT(m_Items.active);
    for (size_t i = 0; i < SPLASH_COUNT; i++) {
        const ITEM_SPLASH *const splash = &m_Items.splashes[i];
        if (splash->flag != ITEM_ALIVE) {
            continue;
        }
        for (uint16_t angle = 0; angle < 256; angle += 4) {
            const MATH16_VECTOR point = {
                Math16_PolarX(splash->center.x, splash->radius, angle),
                Math16_PolarY(splash->center.y, splash->radius, angle),
            };
            if (point.x < 0 || point.x >= 384 * 16 || point.y < 0
                || point.y >= 368 * 16) {
                continue;
            }
            Draw_Pixel(
                Math16_ToPixel(point.x) + 32,
                M_PhysicalY(Math16_Wrap(point.y + 256), scroll_active), 15);
        }
    }
    for (size_t i = 0; i < ITEM_COUNT; i++) {
        const ITEM *const item = &m_Items.slots[i];
        if (item->flag != ITEM_ALIVE || item->current.y <= -128) {
            continue;
        }
        Draw_PackedTinyPattern(
            m_Items.patterns, (uint16_t)(item->pattern - 28),
            Math16_ToPixel(item->current.x) + 24,
            M_PhysicalY(Math16_Wrap(item->current.y + 128), scroll_active), 16);
    }
}
