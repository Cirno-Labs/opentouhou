#include "tests/test.h"
#include "tests/th05/th05_session.h"
#include "th05/bullet_pool.h"
#include "th05/display/text.h"
#include "th05/item_pool.h"
#include "th05/performance.h"
#include "th05/score.h"
#include "th05/stage_bonus.h"

#include "core/base/arena.h"
#include "pc98/zun/palette.h"

static TEXT_FONT m_Font;
static STAGE_BONUS_ASSETS m_Assets;
static ARENA m_Memory;
static SESSION *m_Session;
static SCORE m_Score;

const SCORE *const g_Score = &m_Score;

static ITEM_POOL m_Items;

const ITEM_POOL *const g_ItemPool = &m_Items;

static BULLET_POOL m_Bullets;

const BULLET_POOL *const g_BulletPool = &m_Bullets;

static uint32_t m_Award;
static int m_Performance;
static char m_Events[32];
static size_t m_EventCount;

static void M_Event(const char event)
{
    CHECK(m_EventCount + 1 < sizeof(m_Events));
    m_Events[m_EventCount++] = event;
    m_Events[m_EventCount] = 0;
}

void Palette_SetTone(const int16_t tone)
{
    CHECK_EQ_INT(tone, 60);
    M_Event('P');
}

void Score_DisableExtends(void)
{
    M_Event('D');
}

void Score_Add(const uint32_t points)
{
    m_Award = points;
    M_Event('S');
}

void Performance_Raise(const int8_t amount)
{
    m_Performance += amount;
    M_Event('R');
}

void Performance_Lower(const int8_t amount)
{
    m_Performance -= amount;
    M_Event('L');
}

static void M_Reset(void)
{
    m_Award = 0;
    m_Performance = 0;
    m_EventCount = 0;
    m_Events[0] = 0;
    Text_Clear(TEXT_BLUE);
}

static void M_Begin(void)
{
    Arena_Create(&m_Memory, "TH05 test", 64 * 1024 * 1024);
    uint8_t *const bytes = Mem_AllocZ(288768);
    READER reader;
    Reader_OpenBuffer(&reader, bytes, 288768, nullptr);
    CHECK(Result_Ignore(FontRom_ReadT98(&reader, &m_Font.rom)));
    Reader_Close(&reader);
    Mem_Free(bytes);
    CHECK(Result_Ignore(
        StageBonus_Load(&m_Font, Arena_Allocator(&m_Memory), &m_Assets)));
    m_Session = TestSession_Edit();
    memset(m_Session, 0, sizeof(*m_Session));
    m_Session->stage = STAGE_TWO;
    m_Session->credit_lives = 3;
    m_Session->lives = 2;
    memset(&m_Score, 0, sizeof(m_Score));
    m_Score.digits[0] = 1;
    memset(&m_Items, 0, sizeof(m_Items));
    m_Items.dream = 40;
    m_Items.stage_points = 10;
    m_Items.extend_points = 100;
    memset(&m_Bullets, 0, sizeof(m_Bullets));
    m_Bullets.graze = 20;
    Text_InitRam();
    StageBonus_Begin();
    M_Reset();
}

static void M_End(void)
{
    FontAssets_Free(&m_Font);
    Arena_Free(&m_Memory);
    Text_ShutdownRam();
}

static void M_CheckGaiji(
    const int row, const int column, const uint8_t glyph,
    const uint16_t attribute)
{
    const uint16_t code =
        (uint16_t)(((glyph & 127) << 8) | (0x56 + (glyph >> 7)));
    CHECK_EQ_INT(g_Text->codes[row][column], code);
    CHECK_EQ_INT(g_Text->attributes[row][column], attribute);
}

TEST(clear_adds_no_miss_and_no_bomb_once_then_multiplies)
{
    M_Begin();
    StageBonus_AwardClear(&m_Assets, 2, true);
    CHECK_EQ_INT(m_Award, 35520);
    CHECK_EQ_INT(m_Performance, -2);
    CHECK_EQ_STR(m_Events, "PLS");
    M_CheckGaiji(4, 20, 0x4d, TEXT_WHITE);
    M_CheckGaiji(8, 42, 0xa2, TEXT_WHITE);
    CHECK_EQ_INT(g_Text->attributes[16][6], TEXT_CYAN);
    CHECK_EQ_INT(g_Text->attributes[17][6], TEXT_CYAN);
    CHECK_EQ_INT(g_Text->attributes[18][6], TEXT_BLUE);
    CHECK_EQ_INT(g_Text->attributes[19][6], TEXT_RED);
    CHECK_EQ_INT(g_Text->attributes[20][6], TEXT_GREEN);
    M_Reset();
    m_Session->bombs_used = 1;
    StageBonus_AwardClear(&m_Assets, 2, true);
    CHECK_EQ_INT(m_Award, 21120);
    M_Reset();
    m_Session->misses = 1;
    StageBonus_AwardClear(&m_Assets, 2, true);
    CHECK_EQ_INT(m_Award, 6720);
    CHECK_EQ_INT(g_Text->attributes[16][6], TEXT_BLUE);
    CHECK_EQ_INT(g_Text->attributes[17][6], TEXT_BLUE);
    M_End();
}

TEST(no_bomb_requires_no_miss)
{
    M_Begin();
    m_Session->misses = 1;
    StageBonus_AwardClear(&m_Assets, 1, true);
    CHECK_EQ_INT(m_Award, 5600);
    CHECK_EQ_INT(g_Text->attributes[17][6], TEXT_BLUE);
    M_End();
}

TEST(timeout_voids_the_bonus_after_performance)
{
    M_Begin();
    StageBonus_AwardClear(&m_Assets, 2, false);
    CHECK_EQ_INT(m_Award, 0);
    CHECK_EQ_STR(m_Events, "PLS");
    CHECK_EQ_INT(g_Text->attributes[19][6], TEXT_BLUE);
    CHECK_EQ_INT(g_Text->attributes[20][6], TEXT_RED);
    M_End();
}

TEST(all_clear_adds_point_total_and_keeps_word_life_underflow)
{
    M_Begin();
    m_Session->stage = STAGE_EXTRA;
    m_Score.digits[0] = 0;
    StageBonus_AwardAllClear(&m_Assets, 4, true);
    CHECK_EQ_INT(m_Award, 150000);
    CHECK_EQ_STR(m_Events, "PDS");
    M_CheckGaiji(4, 19, 0x5c, TEXT_WHITE);
    CHECK_EQ_INT(g_Text->attributes[18][6], TEXT_CYAN);
    CHECK_EQ_INT(g_Text->attributes[20][6], TEXT_BLUE);
    M_Reset();
    StageBonus_Begin();
    m_Session->lives = 0;
    StageBonus_AwardAllClear(&m_Assets, 4, true);
    CHECK_EQ_INT(m_Award, 785360);
    M_End();
}

TEST(invalid_font_fails)
{
    Arena_Create(&m_Memory, "TH05 test", 64 * 1024 * 1024);
    const TEXT_FONT invalid = {};
    STAGE_BONUS_ASSETS assets;
    CHECK(!Result_Ignore(
        StageBonus_Load(&invalid, Arena_Allocator(&m_Memory), &assets)));
    Arena_Free(&m_Memory);
}
