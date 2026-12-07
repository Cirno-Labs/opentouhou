#include "tests/test.h"
#include "tests/th04/th04_session.h"
#include "th04/audio.h"
#include "th04/background.h"
#include "th04/bullet_pool.h"
#include "th04/display/draw.h"
#include "th04/hud.h"
#include "th04/item_pool.h"
#include "th04/performance.h"
#include "th04/point_number_pool.h"
#include "th04/score.h"
#include "th04/shot_pool.h"
#include "th04/transition.h"

#include "pc98/zun/random.h"

static SHOT_POWER m_Power;

const SHOT_POWER *const g_ShotPower = &m_Power;

static BACKGROUND m_Background;

const BACKGROUND *const g_Background = &m_Background;

static uint8_t m_Bytes[23 * 160];
static const PATTERN_BANK m_Patterns = {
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
static bool m_TimesTwo;
static uint8_t m_PopupPower;
static unsigned m_Dots;
static unsigned m_Images;
static uint16_t m_Image[32];
static int16_t m_Top[32];
static unsigned m_Invalidations;
static MATH16_VECTOR m_FirstPrevious;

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
    m_PopupPower = m_Power.power;
}

void Score_Add(const uint32_t points)
{
    M_Event('Q');
    m_Score += points;
}

void PointNumberPool_Add(
    const MATH16_VECTOR center, const uint16_t points, const bool yellow,
    const bool times_two)
{
    M_Event('N');
    m_Reward = points;
    m_Yellow = yellow;
    m_TimesTwo = times_two;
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

void Hud_DrawDream(const uint16_t score)
{
}

void Hud_DrawPointItems(const uint8_t count)
{
}

void Hud_DrawBombs(const uint8_t bombs)
{
}

void Hud_DrawLives(const uint8_t lives)
{
}

void Draw_Pixel(const int32_t x, const int32_t y, const uint8_t color)
{
    CHECK(x >= 32 && x <= 415 && y >= 0 && y <= 399);
    CHECK_EQ_INT(color, 15);
    m_Dots++;
}

void Draw_PackedTinyPattern(
    const PATTERN_BANK *const bank, const uint16_t image, const int16_t left,
    const int16_t top, const uint8_t extent)
{
    CHECK(bank == &m_Patterns);
    CHECK_EQ_INT(extent, 16);
    CHECK(m_Images < 32);
    m_Image[m_Images] = image;
    m_Top[m_Images++] = top;
}

void Background_Invalidate(
    const MATH16_VECTOR center, const uint16_t width, const uint16_t height)
{
    if (m_Invalidations == 0) {
        m_FirstPrevious = center;
        CHECK_EQ_INT(width, 16);
        CHECK_EQ_INT(height, 16);
    }
    m_Invalidations++;
}

static void M_Begin(void)
{
    memset(&m_Power, 0, sizeof(m_Power));
    m_Power.power = 1;
    m_Session = TestSession_Edit();
    memset(m_Session, 0, sizeof(*m_Session));
    m_Session->program = PROGRAM_MAIN;
    m_Session->lives = 3;
    memset(&m_Background, 0, sizeof(m_Background));
    m_EventCount = 0;
    m_Events[0] = 0;
    m_Score = m_Reward = m_Dots = m_Images = m_Invalidations = 0;
    m_Yellow = m_TimesTwo = false;
    Random_Init(RANDOM_RING_END_CURSOR);
    Random_Reset();
    Random_Seed(318);
    Random_Fill(RANDOM_FILL_BACKWARD);
    Random_Rewind();
    ItemPool_Begin(&m_Patterns);
    ItemPool_StartStage();
}

static void M_Collect(const ITEM_KIND kind)
{
    const MATH16_VECTOR position = { 192 * 16, 40 * 16 };
    ItemPool_Add(position, kind);
    ItemPool_Update(position, 0);
}

TEST(power_item_paths_preserve_distinct_mutation_and_clear_order)
{
    M_Begin();
    m_Power.power = 127;
    M_Collect(ITEM_POWER);
    CHECK_EQ_STR(m_Events, "PCSHQNE");
    CHECK_EQ_INT(m_PopupPower, 127);
    CHECK_EQ_INT(m_Power.power, 128);
    ItemPool_End();

    M_Begin();
    m_Power.power = 119;
    M_Collect(ITEM_BIG_POWER);
    CHECK_EQ_STR(m_Events, "SPCHQNE");
    CHECK_EQ_INT(m_PopupPower, 128);
    ItemPool_End();

    M_Begin();
    M_Collect(ITEM_FULL_POWER);
    CHECK_EQ_STR(m_Events, "CPSHQNE");
    CHECK_EQ_INT(m_PopupPower, 1);
    ItemPool_End();
}

TEST(continue_retains_dream_score_until_the_next_dream_recalculation)
{
    M_Begin();
    M_Collect(ITEM_DREAM);
    CHECK_EQ_INT(g_ItemPool->dream_score, 100);
    ItemPool_ResetDreamCount();
    CHECK_EQ_INT(g_ItemPool->dream_score, 100);
    M_Collect(ITEM_POINT);
    CHECK_EQ_INT(m_Reward, 5220);
    CHECK(m_Yellow && !m_TimesTwo);
    CHECK_EQ_INT(g_ItemPool->stage_points, 1);
    CHECK_EQ_INT(g_ItemPool->point_items, 1);
    CHECK_EQ_INT(g_ItemPool->max_point_items, 1);
    ItemPool_LoseDream();
    CHECK_EQ_INT(g_ItemPool->dream_score, 0);
    CHECK_EQ_INT(g_ItemPool->collected, 2);
    ItemPool_StartStage();
    CHECK_EQ_INT(g_ItemPool->stage_points, 1);
    CHECK_EQ_INT(g_ItemPool->spawned, 2);
    ItemPool_ResetStageCounters();
    CHECK_EQ_INT(g_ItemPool->stage_points, 0);
    CHECK_EQ_INT(g_ItemPool->collected, 2);
    ItemPool_End();
}

TEST(full_power_overflow_rewards_and_bomb_multiplier_keep_their_caps)
{
    M_Begin();
    m_Power.power = 128;
    m_Power.overflow = 41;
    M_Collect(ITEM_POWER);
    CHECK_EQ_INT(m_Reward, 1280);
    CHECK(m_Yellow && !m_TimesTwo);
    ItemPool_SetPull(true);
    M_Collect(ITEM_BIG_POWER);
    CHECK_EQ_INT(m_Reward, 2560);
    CHECK(m_Yellow && m_TimesTwo);
    CHECK_EQ_INT(m_Score, 1280 + 5120);
    CHECK_EQ_INT(m_Power.overflow, 42);
    ItemPool_End();
}

TEST(
    removed_slots_wait_one_update_before_reuse_and_invalidate_previous_positions)
{
    M_Begin();
    const MATH16_VECTOR position = { 192 * 16, 40 * 16 };
    for (size_t i = 0; i < 32; i++) {
        ItemPool_Add(position, ITEM_POINT);
    }
    ItemPool_Update(position, 0);
    CHECK_EQ_INT(g_ItemPool->collected, 32);
    ItemPool_Invalidate();
    CHECK_EQ_INT(m_FirstPrevious.x, position.x);
    CHECK_EQ_INT(m_FirstPrevious.y, position.y);
    CHECK_EQ_INT(m_Invalidations, 40);
    ItemPool_Add(position, ITEM_LIFE);
    CHECK_EQ_INT(g_ItemPool->spawned, 32);
    ItemPool_Update(position, 1);
    ItemPool_Add(position, ITEM_LIFE);
    CHECK_EQ_INT(g_ItemPool->spawned, 33);
    ItemPool_Update(position, 1);
    m_Background.scroll_line = 370;
    ItemPool_Draw(true);
    CHECK_EQ_INT(m_Images, 1);
    CHECK_EQ_INT(m_Image[0], 21);
    CHECK_EQ_INT(m_Top[0], 15);
    CHECK(m_Dots > 0);
    ItemPool_End();
}

TEST(last_life_miss_drops_use_full_power_without_splashes)
{
    M_Begin();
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

TEST(full_pool_miss_drops_still_consume_the_discarded_distinct_selection)
{
    M_Begin();
    const MATH16_VECTOR player = { 192 * 16, 100 * 16 };
    for (size_t i = 0; i < 32; i++) {
        ItemPool_Add(player, ITEM_POINT);
    }
    ItemPool_AddMiss(player);
    CHECK_EQ_INT(g_Random->cursor, 3);
    CHECK_EQ_INT(g_ItemPool->spawned, 32);
    CHECK_EQ_INT(g_ItemPool->collected, 0);
    ItemPool_End();
}
