#include "tests/test.h"
#include "tests/th05/th05_session.h"
#include "th05/audio.h"
#include "th05/background.h"
#include "th05/bullet_pool.h"
#include "th05/display/draw.h"
#include "th05/hud.h"
#include "th05/item_pool.h"
#include "th05/performance.h"
#include "th05/point_number_pool.h"
#include "th05/score.h"
#include "th05/shot_pool.h"
#include "th05/transition.h"

#include "pc98/zun/random.h"

#include <string.h>

static SHOT_POWER m_Power;

const SHOT_POWER *const g_ShotPower = &m_Power;

static BULLET_POOL m_Bullets;

const BULLET_POOL *const g_BulletPool = &m_Bullets;

static BACKGROUND m_Background;

const BACKGROUND *const g_Background = &m_Background;

static uint8_t m_Bytes[23 * 160];
static const BFNT_PATTERN_BANK m_Patterns = {
    .width = 16,
    .height = 16,
    .count = 23,
    .bytes = m_Bytes,
};

static SESSION *m_Session;
static char m_Events[1024];
static size_t m_EventCount;
static uint32_t m_Score;
static uint16_t m_Reward;
static bool m_Yellow;
static uint8_t m_PopupPower;
static TRANSITION_POPUP m_Popup;
static uint8_t m_DrawnDream;
static uint16_t m_Extends;
static unsigned m_Dots;
static unsigned m_Images;
static uint16_t m_Image[48];
static int16_t m_Top[48];
static unsigned m_Invalidations;

static void M_Event(const char event)
{
    CHECK(m_EventCount + 1 < sizeof(m_Events));
    m_Events[m_EventCount++] = event;
    m_Events[m_EventCount] = 0;
}

void ShotPool_SetPower(const uint8_t power)
{
    M_Event('S');
    m_Power.power = power;
}

void ShotPool_RefreshLevel(void)
{
    M_Event('H');
}

uint16_t ShotPool_AddOverflow(const uint8_t amount)
{
    m_Power.overflow += amount;
    if (m_Power.overflow > 42) {
        m_Power.overflow = 42;
    }
    return m_Power.overflow;
}

void BulletPool_Clear(void)
{
    M_Event('C');
}

void Transition_ShowPopup(const TRANSITION_POPUP popup)
{
    M_Event('P');
    m_Popup = popup;
    m_PopupPower = m_Power.power;
}

void Score_Add(const uint32_t points)
{
    M_Event('Q');
    m_Score += points;
}

SCORE_EXTEND_RESULT Score_CheckExtend(const uint16_t extend_point_items)
{
    if ((m_Extends + 1u) * 100u > extend_point_items) {
        return SCORE_EXTEND_NONE;
    }
    m_Extends++;
    return SCORE_EXTEND_REACHED;
}

void PointNumberPool_Add(
    const MATH16_VECTOR center, const uint16_t points, const bool yellow)
{
    M_Event('N');
    m_Reward = points;
    m_Yellow = yellow;
}

void Audio_PlayEffect(const AUDIO_EFFECT id)
{
    M_Event('E');
}

void Performance_Raise(const int8_t amount)
{
}

void Performance_Lower(const int8_t amount)
{
}

bool Hud_DrawDream(const uint8_t dream)
{
    const bool reached = m_DrawnDream < 128 && dream >= 128;
    m_DrawnDream = dream;
    return reached;
}

void Hud_DrawPointItems(const uint8_t stage_count, const uint16_t extend_count)
{
}

void Hud_DrawBombs(const uint8_t bombs)
{
}

void Hud_DrawLives(const uint8_t lives)
{
    M_Event('L');
}

void Draw_Pixel(const int32_t x, const int32_t y, const uint8_t color)
{
    CHECK(x >= 32 && x <= 415 && y >= 0 && y <= 399);
    CHECK_EQ_INT(color, 15);
    m_Dots++;
}

void Draw_PackedTinyPattern(
    const BFNT_PATTERN_BANK *const bank, const uint16_t image,
    const int16_t left, const int16_t top, const uint8_t extent)
{
    CHECK(bank == &m_Patterns);
    CHECK_EQ_INT(extent, 16);
    CHECK(m_Images < 48);
    m_Image[m_Images] = image;
    m_Top[m_Images++] = top;
}

void Background_Invalidate(
    const MATH16_VECTOR center, const uint16_t width, const uint16_t height)
{
    m_Invalidations++;
}

static void M_Clear(void)
{
    m_EventCount = 0;
    m_Events[0] = 0;
}

static void M_Begin(const uint8_t rank)
{
    memset(&m_Power, 0, sizeof(m_Power));
    m_Power.power = 1;
    memset(&m_Bullets, 0, sizeof(m_Bullets));
    m_Session = TestSession_Edit();
    m_Session->lives = 3;
    m_Session->bombs = 2;
    memset(&m_Background, 0, sizeof(m_Background));
    M_Clear();
    m_Score = m_Reward = m_Dots = m_Images = m_Invalidations = 0;
    m_Extends = 0;
    m_DrawnDream = 0;
    m_Yellow = false;
    Random_Init(RANDOM_RING_END_CURSOR);
    Random_Reset();
    Random_Seed(318);
    Random_Fill(RANDOM_FILL_BACKWARD);
    Random_Rewind();
    ItemPool_Begin(rank, &m_Patterns);
    ItemPool_StartStage();
}

// Adds an item at y and collects it the same frame, after it rose three
// pixels.
static void M_CollectAt(const ITEM_KIND kind, const int16_t y)
{
    const MATH16_VECTOR spawn = { 192 * 16, (int16_t)(y + 48) };
    const MATH16_VECTOR player = { 192 * 16, y };
    ItemPool_Add(spawn, kind);
    ItemPool_Update(player, 0);
}

static void M_Collect(const ITEM_KIND kind)
{
    M_CollectAt(kind, 40 * 16);
}

TEST(power_item_paths_preserve_distinct_mutation_and_clear_order)
{
    M_Begin(1);
    m_Power.power = 127;
    M_Collect(ITEM_POWER);
    CHECK_EQ_STR(m_Events, "PCSHQNE");
    CHECK_EQ_INT(m_PopupPower, 127);
    CHECK_EQ_INT(m_Power.power, 128);
    ItemPool_End();

    M_Begin(1);
    m_Power.power = 119;
    M_Collect(ITEM_BIG_POWER);
    CHECK_EQ_STR(m_Events, "SPCHQNE");
    CHECK_EQ_INT(m_PopupPower, 128);
    ItemPool_End();

    M_Begin(1);
    M_Collect(ITEM_FULL_POWER);
    CHECK_EQ_STR(m_Events, "CPSHQNE");
    CHECK_EQ_INT(m_PopupPower, 1);
    ItemPool_End();
}

TEST(point_items_score_against_the_dream_line_and_fill_the_gauge)
{
    M_Begin(1);
    CHECK_EQ_INT(g_ItemPool->dream, 1);
    M_CollectAt(ITEM_POINT, 37 * 16);
    CHECK_EQ_INT(m_Reward, 5120);
    CHECK(m_Yellow);
    CHECK_EQ_INT(g_ItemPool->dream, 7);
    CHECK_EQ_INT(g_ItemPool->max_point_items, 1);
    // 3200 - 7 * 24 - 896 = 2136 below the line: 2800 - 1068.
    M_CollectAt(ITEM_POINT, 200 * 16);
    CHECK_EQ_INT(m_Reward, 1732);
    CHECK(!m_Yellow);
    CHECK_EQ_INT(g_ItemPool->dream, 7);
    // Above the line at 64 pixels: 6 - 1 dream.
    M_CollectAt(ITEM_POINT, 64 * 16);
    CHECK_EQ_INT(m_Reward, 5120);
    CHECK_EQ_INT(g_ItemPool->dream, 12);
    // Pulled items earn the value but no dream, and are not doubled.
    ItemPool_Add((MATH16_VECTOR) { 192 * 16, 43 * 16 }, ITEM_POINT);
    ItemPool_SetPull(true);
    m_Score = 0;
    ItemPool_Update((MATH16_VECTOR) { 192 * 16, 40 * 16 }, 0);
    CHECK_EQ_INT(m_Score, 5120);
    CHECK_EQ_INT(g_ItemPool->dream, 12);
    CHECK_EQ_INT(g_ItemPool->point_items, 4);
    CHECK_EQ_INT(g_ItemPool->extend_points, 4);
    CHECK_EQ_INT(g_ItemPool->stage_points, 4);
    CHECK_EQ_INT(g_ItemPool->max_point_items, 3);
    CHECK_EQ_INT(g_ItemPool->collected, 4);
    ItemPool_ResetStageCounters();
    CHECK_EQ_INT(g_ItemPool->stage_points, 0);
    CHECK_EQ_INT(g_ItemPool->extend_points, 4);
    ItemPool_End();
}

TEST(full_dream_point_items_take_the_rank_value_and_pop_up_once)
{
    static const uint16_t values[5] = { 6000, 10000, 15000, 20000, 40000 };
    for (uint8_t rank = 0; rank < 5; rank++) {
        M_Begin(rank);
        M_Clear();
        ItemPool_SetDream(128);
        CHECK_EQ_STR(m_Events, "PC");
        CHECK_EQ_INT(m_Popup, TRANSITION_POPUP_DREAM_MAX);
        M_Clear();
        M_CollectAt(ITEM_POINT, 300 * 16);
        CHECK_EQ_INT(m_Reward, values[rank]);
        CHECK(m_Yellow);
        CHECK_EQ_INT(g_ItemPool->dream, 128);
        CHECK_EQ_STR(m_Events, "QNE");
        ItemPool_End();
    }
}

TEST(dream_items_fill_the_gauge_then_score_12800)
{
    M_Begin(1);
    M_Clear();
    M_Collect(ITEM_DREAM);
    CHECK_EQ_INT(m_Reward, 1);
    CHECK(!m_Yellow);
    CHECK_EQ_INT(g_ItemPool->dream, 128);
    CHECK_EQ_STR(m_Events, "PCQNE");
    M_Clear();
    M_Collect(ITEM_DREAM);
    CHECK_EQ_INT(m_Reward, 12800);
    CHECK(m_Yellow);
    CHECK_EQ_STR(m_Events, "QNE");
    ItemPool_ResetDream();
    CHECK_EQ_INT(g_ItemPool->dream, 1);
    ItemPool_End();
}

TEST(full_power_overflow_rewards_dream_and_keep_their_caps)
{
    M_Begin(1);
    m_Power.power = 128;
    m_Power.overflow = 30;
    M_Collect(ITEM_BIG_POWER);
    CHECK_EQ_INT(m_Reward, 900);
    CHECK(!m_Yellow);
    m_Power.overflow = 41;
    M_Collect(ITEM_POWER);
    CHECK_EQ_INT(m_Reward, 1280);
    CHECK(m_Yellow);
    CHECK_EQ_INT(g_ItemPool->dream, 2);
    ItemPool_SetPull(true);
    m_Score = 0;
    M_Collect(ITEM_POWER);
    CHECK_EQ_INT(g_ItemPool->dream, 2);
    M_Collect(ITEM_BIG_POWER);
    CHECK_EQ_INT(m_Reward, 2560);
    CHECK(m_Yellow);
    CHECK_EQ_INT(m_Score, 1280 + 2560);
    CHECK_EQ_INT(m_Power.overflow, 42);
    ItemPool_End();
}

TEST(every_hundredth_point_item_extends_below_99_lives)
{
    M_Begin(1);
    for (int i = 0; i < 99; i++) {
        M_CollectAt(ITEM_POINT, 300 * 16);
    }
    M_Clear();
    M_CollectAt(ITEM_POINT, 300 * 16);
    CHECK_EQ_STR(m_Events, "CLPEQNE");
    CHECK_EQ_INT(m_Popup, TRANSITION_POPUP_EXTEND);
    CHECK_EQ_INT(g_Session->lives, 4);
    CHECK_EQ_INT(m_Extends, 1);
    m_Session->lives = 99;
    for (int i = 0; i < 99; i++) {
        M_CollectAt(ITEM_POINT, 300 * 16);
    }
    M_Clear();
    M_CollectAt(ITEM_POINT, 300 * 16);
    CHECK_EQ_STR(m_Events, "QNE");
    CHECK_EQ_INT(g_Session->lives, 99);
    CHECK_EQ_INT(m_Extends, 2);
    CHECK_EQ_INT(g_ItemPool->stage_points, 200);
    for (int i = 0; i < 56; i++) {
        M_CollectAt(ITEM_POINT, 300 * 16);
    }
    CHECK_EQ_INT(g_ItemPool->stage_points, 0);
    CHECK_EQ_INT(g_ItemPool->point_items, 256);
    ItemPool_End();
}

TEST(life_and_bomb_items_raise_their_counts_without_a_cap)
{
    M_Begin(1);
    m_Session->lives = 255;
    m_Session->bombs = 255;
    M_Clear();
    M_Collect(ITEM_LIFE);
    CHECK_EQ_STR(m_Events, "LEPQNE");
    CHECK_EQ_INT(g_Session->lives, 0);
    M_Collect(ITEM_BOMB);
    CHECK_EQ_INT(g_Session->bombs, 0);
    CHECK_EQ_INT(m_Reward, 100);
    ItemPool_End();
}

TEST(lost_point_items_lower_dream_between_two_and_127)
{
    M_Begin(1);
    const MATH16_VECTOR below = { 192 * 16, 380 * 16 };
    const MATH16_VECTOR away = { 0, 0 };
    ItemPool_SetDream(5);
    ItemPool_Add(below, ITEM_POINT);
    ItemPool_Update(away, 0);
    CHECK_EQ_INT(g_ItemPool->dream, 4);
    ItemPool_SetDream(1);
    ItemPool_Add(below, ITEM_POINT);
    ItemPool_Update(away, 0);
    CHECK_EQ_INT(g_ItemPool->dream, 1);
    ItemPool_SetDream(128);
    ItemPool_Add(below, ITEM_POINT);
    ItemPool_Update(away, 0);
    CHECK_EQ_INT(g_ItemPool->dream, 128);
    ItemPool_SetDream(5);
    ItemPool_Add(below, ITEM_POWER);
    ItemPool_Update(away, 0);
    CHECK_EQ_INT(g_ItemPool->dream, 5);
    CHECK_EQ_INT(g_ItemPool->collected, 0);
    ItemPool_End();
}

TEST(pulling_turns_new_small_items_and_drops_into_power_items)
{
    M_Begin(1);
    const MATH16_VECTOR position = { 192 * 16, 100 * 16 };
    ItemPool_SetPull(true);
    ItemPool_Add(position, ITEM_POINT);
    ItemPool_Add(position, ITEM_DREAM);
    ItemPool_Add(position, ITEM_BIG_POWER);
    ItemPool_Add(position, ITEM_BOMB);
    ItemPool_Add(position, ITEM_NEXT_DROP);
    ItemPool_Add(position, ITEM_NEXT_DROP);
    ItemPool_Draw(false);
    // Drop requests turn into power items before the drop cycle counts
    // them, so each one drops.
    CHECK_EQ_INT(g_ItemPool->spawned, 6);
    CHECK_EQ_INT(m_Images, 6);
    CHECK_EQ_INT(m_Image[0], 16);
    CHECK_EQ_INT(m_Image[1], 16);
    CHECK_EQ_INT(m_Image[2], 19);
    CHECK_EQ_INT(m_Image[3], 20);
    CHECK_EQ_INT(m_Image[4], 16);
    CHECK_EQ_INT(m_Image[5], 16);
    ItemPool_End();
}

TEST(point_drops_add_point_items_with_splashes)
{
    M_Begin(1);
    m_Bullets.point_drop_count = 3;
    for (int i = 0; i < 3; i++) {
        m_Bullets.point_drops[i] =
            (MATH16_VECTOR) { (int16_t)((100 + i * 20) * 16), 100 * 16 };
    }
    ItemPool_AddPointDrops();
    CHECK_EQ_INT(g_ItemPool->spawned, 3);
    ItemPool_Draw(false);
    CHECK_EQ_INT(m_Images, 3);
    CHECK_EQ_INT(m_Image[2], 17);
    CHECK_EQ_INT(m_Dots, 3 * 32);
    ItemPool_End();
}

TEST(invalidate_skips_the_last_eight_slots_and_removal_waits_one_update)
{
    M_Begin(1);
    const MATH16_VECTOR position = { 192 * 16, 40 * 16 };
    const MATH16_VECTOR away = { 0, 0 };
    for (size_t i = 0; i < 41; i++) {
        ItemPool_Add(position, ITEM_POINT);
    }
    CHECK_EQ_INT(g_ItemPool->spawned, 40);
    ItemPool_Update(away, 0);
    ItemPool_Invalidate();
    CHECK_EQ_INT(m_Invalidations, 32 + 8);
    ItemPool_Update(position, 0);
    CHECK_EQ_INT(g_ItemPool->collected, 40);
    ItemPool_Add(position, ITEM_LIFE);
    CHECK_EQ_INT(g_ItemPool->spawned, 40);
    ItemPool_Update(position, 1);
    ItemPool_Add(position, ITEM_LIFE);
    CHECK_EQ_INT(g_ItemPool->spawned, 41);
    ItemPool_Update(position, 1);
    m_Background.scroll_line = 370;
    ItemPool_Draw(true);
    CHECK_EQ_INT(m_Images, 1);
    CHECK_EQ_INT(m_Image[0], 21);
    CHECK_EQ_INT(m_Top[0], 15);
    ItemPool_End();
}

TEST(last_life_miss_drops_use_full_power_without_splashes)
{
    M_Begin(1);
    m_Session->lives = 1;
    ItemPool_AddMiss((MATH16_VECTOR) { 192 * 16, 100 * 16 });
    CHECK_EQ_INT(g_ItemPool->spawned, 5);
    CHECK_EQ_INT(g_Random->cursor, 7);
    ItemPool_Update((MATH16_VECTOR) { 0, 0 }, 1);
    ItemPool_Draw(false);
    CHECK_EQ_INT(m_Dots, 0);
    CHECK_EQ_INT(m_Images, 5);
    for (size_t i = 0; i < 5; i++) {
        CHECK_EQ_INT(m_Image[i], 22);
    }
    ItemPool_End();
}
