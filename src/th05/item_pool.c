#include "th05/item_pool.h"

#include "th05/audio.h"
#include "th05/background.h"
#include "th05/bullet_pool.h"
#include "th05/display/draw.h"
#include "th05/hud.h"
#include "th05/performance.h"
#include "th05/point_number_pool.h"
#include "th05/score.h"
#include "th05/shot_pool.h"
#include "th05/transition.h"

#include "core/base/assert.h"
#include "pc98/zun/random.h"

#include <string.h>

// Items keep th04's slots, motion and splashes in a 40-slot pool. Point
// items score by their height against a line that the dream gauge moves
// down, power items past full power fill the gauge, and collecting an
// item no longer doubles its points while pulling.

#define ITEM_COUNT 40
#define ITEM_INVALIDATE_COUNT 32
#define SPLASH_COUNT 8
#define PATTERN_FIRST 20
#define PATTERN_ITEMS 36
#define POWER_MAX 128
#define OVERFLOW_MAX 42
#define LIVES_MAX 99

typedef enum {
    ITEM_FREE,
    ITEM_ALIVE,
    ITEM_REMOVE,
} ITEM_FLAG;

typedef struct {
    uint8_t flag;
    MATH16_VECTOR current;
    MATH16_VECTOR previous;
    MATH16_VECTOR velocity;
    uint8_t kind;
    int16_t pattern;
    bool pulled;
} ITEM;

typedef struct {
    uint8_t flag;
    MATH16_VECTOR center;
    int16_t radius;
    int16_t previous_radius;
} ITEM_SPLASH;

static struct {
    ITEM_POOL view;
    ITEM slots[ITEM_COUNT];
    ITEM_SPLASH splashes[SPLASH_COUNT];
    const BFNT_PATTERN_BANK *patterns;
    uint16_t full_dream_points;
    uint8_t splash_cursor;
    uint8_t drop_cycle;
    uint8_t performance_raise;
    bool pulling;
    bool active;
} m_Items;

const ITEM_POOL *const g_ItemPool = &m_Items.view;

static const uint8_t m_Drops[64] = {
    0, 1, 0, 0, 1, 1, 0, 1, 0, 1, 1, 1, 0, 0, 0, 1, 0, 1, 1, 0, 0, 1,
    0, 1, 0, 1, 1, 1, 1, 0, 1, 1, 0, 0, 1, 1, 0, 1, 0, 1, 1, 1, 0, 0,
    1, 1, 0, 1, 1, 0, 0, 1, 0, 1, 1, 0, 0, 1, 1, 1, 0, 1, 0, 3,
};

// Indexed by the overflow count 1..42 after its increase.
static const uint16_t m_OverflowScores[OVERFLOW_MAX + 1] = {
    1,   1,   2,   3,   4,    5,    6,    7,    8,    9,    10,
    20,  30,  40,  50,  60,   70,   80,   90,   100,  150,  200,
    250, 300, 350, 400, 450,  500,  550,  600,  650,  700,  750,
    800, 850, 900, 950, 1000, 1050, 1100, 1200, 1250, 1280,
};

// Point item values at full dream, by rank.
static const uint16_t m_FullDreamScores[5] = {
    6000, 10000, 15000, 20000, 40000,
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
    splash->previous_radius = 32;
}

static void M_DrawDream(void)
{
    if (Hud_DrawDream(m_Items.view.dream)) {
        Transition_ShowPopup(TRANSITION_POPUP_DREAM_MAX);
        BulletPool_Clear();
    }
}

static void M_CheckExtend(void)
{
    if (Score_CheckExtend(m_Items.view.extend_points) == SCORE_EXTEND_NONE
        || g_Session->lives >= LIVES_MAX) {
        return;
    }
    Session_SetResources((uint8_t)(g_Session->lives + 1), g_Session->bombs);
    BulletPool_Clear();
    Hud_DrawLives(g_Session->lives);
    Transition_ShowPopup(TRANSITION_POPUP_EXTEND);
    Audio_PlayEffect(AUDIO_EFFECT_EXTEND);
}

static void M_Penalize(const ITEM *const item)
{
    switch (item->kind) {
    case ITEM_POINT:
        if (m_Items.view.dream > 1 && m_Items.view.dream < ITEM_DREAM_MAX) {
            m_Items.view.dream--;
        }
        break;
    case ITEM_BOMB:
        Performance_Lower(2);
        break;
    case ITEM_LIFE:
        Performance_Lower(4);
        break;
    }
    M_DrawDream();
}

static void M_RaisePower(const uint8_t amount)
{
    const uint8_t power = g_ShotPower->power;
    const uint16_t next = power + amount;
    if (amount == 1 && next == POWER_MAX) {
        Transition_ShowPopup(TRANSITION_POPUP_FULL_POWER);
        BulletPool_Clear();
    }
    ShotPool_SetPower((uint8_t)(next < POWER_MAX ? next : POWER_MAX));
    if (amount != 1 && next >= POWER_MAX) {
        Transition_ShowPopup(TRANSITION_POPUP_FULL_POWER);
        BulletPool_Clear();
    }
    ShotPool_RefreshLevel();
}

static uint16_t M_CollectPoint(const ITEM *const item, bool *const yellow)
{
    ITEM_POOL *const view = &m_Items.view;
    const int16_t y = item->current.y;
    int16_t relative = 0;
    uint16_t points = m_Items.full_dream_points;
    if (view->dream < ITEM_DREAM_MAX) {
        relative = Math16_Wrap(y - view->dream * 24 - 896);
        points = 5120;
    }
    if (relative <= 0) {
        m_Items.performance_raise++;
        if (!m_Items.pulling) {
            const uint8_t dream = (uint8_t)(view->dream + 6 - y / (64 * 16));
            view->dream = dream > ITEM_DREAM_MAX ? ITEM_DREAM_MAX : dream;
            M_DrawDream();
        }
        view->max_point_items++;
        *yellow = true;
    } else {
        points = (uint16_t)(2800 - relative / 2);
    }
    m_Items.performance_raise++;
    view->extend_points++;
    view->point_items++;
    view->stage_points++;
    M_CheckExtend();
    Hud_DrawPointItems(view->stage_points, view->extend_points);
    return points;
}

static void M_Collect(const ITEM *const item)
{
    ITEM_POOL *const view = &m_Items.view;
    bool yellow = false;
    uint16_t points = 0;
    switch (item->kind) {
    case ITEM_POWER:
        if (g_ShotPower->power < POWER_MAX) {
            M_RaisePower(1);
            points = 1;
            break;
        }
        {
            const uint16_t overflow = ShotPool_AddOverflow(1);
            if (overflow >= OVERFLOW_MAX) {
                yellow = true;
                if (!m_Items.pulling && view->dream < ITEM_DREAM_MAX) {
                    view->dream++;
                }
            }
            points = m_OverflowScores[overflow];
        }
        M_DrawDream();
        break;
    case ITEM_POINT:
        points = M_CollectPoint(item, &yellow);
        break;
    case ITEM_DREAM:
        if (view->dream >= ITEM_DREAM_MAX) {
            points = 12800;
            yellow = true;
        } else {
            points = 1;
            view->dream = ITEM_DREAM_MAX;
        }
        M_DrawDream();
        m_Items.performance_raise += m_Items.pulling ? 4 : 2;
        break;
    case ITEM_BIG_POWER:
        if (g_ShotPower->power < POWER_MAX) {
            M_RaisePower(10);
            points = 1;
            break;
        }
        {
            const uint16_t overflow = ShotPool_AddOverflow(5);
            yellow = overflow == OVERFLOW_MAX;
            points = yellow ? 2560 : m_OverflowScores[overflow];
        }
        break;
    case ITEM_BOMB:
        Session_SetResources(g_Session->lives, (uint8_t)(g_Session->bombs + 1));
        points = 100;
        Hud_DrawBombs(g_Session->bombs);
        break;
    case ITEM_LIFE:
        Performance_Raise(3);
        Session_SetResources((uint8_t)(g_Session->lives + 1), g_Session->bombs);
        Hud_DrawLives(g_Session->lives);
        Audio_PlayEffect(AUDIO_EFFECT_EXTEND);
        Transition_ShowPopup(TRANSITION_POPUP_EXTEND);
        points = 100;
        break;
    case ITEM_FULL_POWER:
        BulletPool_Clear();
        Transition_ShowPopup(TRANSITION_POPUP_FULL_POWER);
        ShotPool_SetPower(POWER_MAX);
        ShotPool_RefreshLevel();
        points = 100;
        break;
    }
    Score_Add(points);
    PointNumberPool_Add(item->current, points, yellow);
    if (m_Items.performance_raise >= 32) {
        m_Items.performance_raise -= 32;
        Performance_Raise(1);
    }
    view->collected++;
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

void ItemPool_Begin(
    const uint8_t rank, const BFNT_PATTERN_BANK *const small_patterns)
{
    ASSERT(!m_Items.active && rank < 5);
    ASSERT(
        small_patterns != nullptr && small_patterns->bytes != nullptr
        && small_patterns->width == 16 && small_patterns->height == 16
        && small_patterns->count >= PATTERN_ITEMS + 7 - PATTERN_FIRST);
    memset(&m_Items, 0, sizeof(m_Items));
    m_Items.patterns = small_patterns;
    m_Items.full_dream_points = m_FullDreamScores[rank];
    m_Items.view.dream = 1;
    m_Items.active = true;
}

void ItemPool_End(void)
{
    memset(&m_Items, 0, sizeof(m_Items));
}

void ItemPool_ResetPool(void)
{
    ASSERT(m_Items.active);
    memset(m_Items.slots, 0, sizeof(m_Items.slots));
}

void ItemPool_ResetStageCounters(void)
{
    ASSERT(m_Items.active);
    m_Items.view.stage_points = 0;
}

void ItemPool_StartStage(void)
{
    ASSERT(m_Items.active);
    m_Items.drop_cycle = Random_U15() & 15;
    memset(m_Items.splashes, 0, sizeof(m_Items.splashes));
    m_Items.splash_cursor = 0;
    m_Items.pulling = false;
}

void ItemPool_ResetDream(void)
{
    ASSERT(m_Items.active);
    m_Items.view.dream = 1;
}

void ItemPool_SetDream(const uint8_t dream)
{
    ASSERT(m_Items.active && dream <= ITEM_DREAM_MAX);
    m_Items.view.dream = dream;
    M_DrawDream();
}

void ItemPool_SetPull(const bool active)
{
    ASSERT(m_Items.active);
    m_Items.pulling = active;
}

void ItemPool_Add(const MATH16_VECTOR position, ITEM_KIND kind)
{
    ASSERT(m_Items.active && kind >= ITEM_NEXT_DROP && kind <= ITEM_FULL_POWER);
    if (m_Items.pulling && kind < ITEM_BIG_POWER) {
        kind = ITEM_POWER;
    }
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
        item->current = position;
        item->velocity.x = 0;
        item->velocity.y = -48;
        item->kind = kind;
        item->pattern = PATTERN_ITEMS + kind;
        M_AddSplash(position);
        item->pulled = false;
        m_Items.view.spawned++;
        return;
    }
}

void ItemPool_AddPointDrops(void)
{
    ASSERT(m_Items.active);
    for (uint8_t i = 0; i < g_BulletPool->point_drop_count; i++) {
        ItemPool_Add(g_BulletPool->point_drops[i], ITEM_POINT);
    }
}

void ItemPool_AddMiss(const MATH16_VECTOR player)
{
    ASSERT(m_Items.active);
    const uint16_t big_slot = Random_RingU16() % 5;
    while (Random_RingU16() % 5 == big_slot) {}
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
        item->current = player;
        item->velocity = m_MissVelocities[field][spawned];
        item->pulled = false;
        uint8_t kind =
            big_slot == spawned ? ITEM_BIG_POWER : Random_RingU16() & 1;
        if (g_Session->lives == 1) {
            kind = ITEM_FULL_POWER;
        }
        item->kind = kind;
        item->pattern = PATTERN_ITEMS + kind;
        spawned++;
        m_Items.view.spawned++;
        if (spawned >= 5) {
            return;
        }
    }
}

void ItemPool_Update(const MATH16_VECTOR player, const uint8_t miss_time)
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
            item->pulled = true;
            const uint8_t angle = Math16_AngleAbs32(
                Math16_Wrap(player.y - item->current.y),
                Math16_Wrap(player.x - item->current.x));
            item->velocity = Math16_ToVector(160, angle);
        } else if (item->pulled) {
            item->velocity.x = 0;
            item->velocity.y = 0;
            item->pulled = false;
        }
        item->previous = item->current;
        item->current.x = Math16_Wrap(item->current.x + item->velocity.x);
        item->current.y = Math16_Wrap(item->current.y + item->velocity.y);
        const MATH16_VECTOR moved = item->current;
        if (moved.x <= -128 || moved.x >= 392 * 16 || moved.y >= 376 * 16) {
            item->flag = ITEM_REMOVE;
            M_Penalize(item);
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
            Audio_PlayEffect(AUDIO_EFFECT_ITEM);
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

void ItemPool_Invalidate(void)
{
    ASSERT(m_Items.active);
    for (size_t i = 0; i < ITEM_INVALIDATE_COUNT; i++) {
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

void ItemPool_Draw(const bool scroll_active)
{
    ASSERT(m_Items.active);
    for (size_t i = 0; i < SPLASH_COUNT; i++) {
        const ITEM_SPLASH *const splash = &m_Items.splashes[i];
        if (splash->flag != ITEM_ALIVE) {
            continue;
        }
        for (uint16_t angle = 0; angle < 256; angle += 8) {
            const MATH16_VECTOR point = {
                Math16_PolarX(splash->center.x, splash->radius, angle),
                Math16_PolarY(splash->center.y, splash->radius, angle),
            };
            if (point.y < 0 || point.y >= 368 * 16 || point.x < 0
                || point.x >= 384 * 16) {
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
            m_Items.patterns, (uint16_t)(item->pattern - PATTERN_FIRST),
            Math16_ToPixel(item->current.x) + 24,
            M_PhysicalY(Math16_Wrap(item->current.y + 128), scroll_active), 16);
    }
}
