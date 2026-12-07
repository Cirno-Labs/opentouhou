#include "tests/test.h"
#include "tests/test_allocator.h"
#include "tests/th04/th04_session.h"
#include "th04/bullets.h"
#include "th04/display/palette.h"
#include "th04/display/text.h"
#include "th04/hud.h"
#include "th04/items.h"
#include "th04/performance.h"
#include "th04/score.h"
#include "th04/shots.h"
#include "th04/stage_bonus.h"

static TEXT_FONT m_Font;
static STAGE_BONUS_ASSETS m_Assets;
static TEST_ALLOCATOR m_Memory;
static SESSION *m_Session;
static SCORE m_Score;

const SCORE *const g_Score = &m_Score;

static SHOT_POWER m_Power;

const SHOT_POWER *const g_ShotPower = &m_Power;

static ITEMS m_Items;

const ITEMS *const g_Items = &m_Items;

static BULLETS m_Bullets;

const BULLETS *const g_Bullets = &m_Bullets;

static uint32_t m_Award;
static int m_Performance;
static uint8_t m_Bombs;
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
    CHECK_EQ_INT(g_Text->codes[4][19], 0);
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

void Hud_DrawBombs(const uint8_t bombs)
{
    CHECK_EQ_INT(m_Session->bombs, bombs);
    m_Bombs = bombs;
    M_Event('H');
}

static void M_Begin(void)
{
    TestAllocator_Init(&m_Memory);
    uint8_t *const bytes = Mem_AllocZ(288768);
    READER reader;
    Reader_OpenBuffer(&reader, bytes, 288768, nullptr);
    CHECK(Result_Ignore(FontRom_ReadT98(&reader, &m_Font.rom)));
    Reader_Close(&reader);
    Mem_Free(bytes);
    CHECK(Result_Ignore(
        StageBonus_Load(&m_Font, &m_Memory.allocator, &m_Assets)));
    CHECK_EQ_INT(m_Memory.live_blocks, 21);
    m_Session = TestSession_Edit();
    memset(m_Session, 0, sizeof(*m_Session));
    m_Session->program = PROGRAM_MAIN;
    m_Session->stage = STAGE_THREE;
    m_Session->options.rank = 2;
    m_Session->credit_lives = 4;
    m_Session->lives = 3;
    m_Session->bombs = 3;
    m_Session->misses = 3;
    m_Session->bombs_used = 9;
    memset(&m_Score, 0, sizeof(m_Score));
    m_Score.digits[0] = 1;
    memset(&m_Power, 0, sizeof(m_Power));
    m_Power.power = 100;
    memset(&m_Items, 0, sizeof(m_Items));
    m_Items.dream_score = 400;
    m_Items.stage_points = 10;
    memset(&m_Bullets, 0, sizeof(m_Bullets));
    m_Bullets.graze = 20;
    m_Award = m_Bombs = 0;
    m_Performance = 0;
    m_EventCount = 0;
    m_Events[0] = 0;
    Text_InitRam();
}

static void M_End(void)
{
    StageBonus_Free(&m_Assets, &m_Memory.allocator);
    StageBonus_Free(&m_Assets, &m_Memory.allocator);
    CHECK_EQ_INT(m_Memory.live_blocks, 0);
    CHECK_EQ_INT(m_Memory.size_errors, 0);
    Fonts_Free(&m_Font);
    Text_ShutdownRam();
}

static void M_CheckGaiji(
    const int row, const int column, const uint8_t glyph,
    const uint16_t attribute)
{
    const uint16_t code =
        (uint16_t)(((glyph & 127) << 8) | (0x56 + (glyph >> 7)));
    CHECK_EQ_INT(g_Text->codes[row][column], code);
    CHECK_EQ_INT(g_Text->codes[row][column + 1], code | 0x8000);
    CHECK_EQ_INT(g_Text->attributes[row][column], attribute);
    CHECK_EQ_INT(g_Text->attributes[row][column + 1], attribute);
}

TEST(clear_uses_resident_stage_for_points_and_explicit_stage_for_performance)
{
    M_Begin();
    StageBonus_AwardClear(&m_Assets, STAGE_FIVE, true);
    CHECK_EQ_INT(m_Award, 8736);
    CHECK_EQ_INT(m_Performance, 0);
    CHECK_EQ_INT(m_Bombs, 4);
    CHECK_EQ_STR(m_Events, "PSLHR");
    M_CheckGaiji(7, 42, 0xa3, TEXT_WHITE);
    M_CheckGaiji(7, 48, 0xa0, TEXT_WHITE);
    M_CheckGaiji(21, 40, 0xa8, TEXT_WHITE);
    M_CheckGaiji(21, 46, 0xa6, TEXT_WHITE);
    M_CheckGaiji(21, 48, 0xa0, TEXT_WHITE);
    CHECK_EQ_INT(g_Text->attributes[18][6], TEXT_RED);
    CHECK_EQ_INT(g_Text->attributes[19][6], TEXT_RED);
    CHECK_EQ_INT(g_Text->attributes[20][6], TEXT_GREEN);
    CHECK_EQ_INT(g_Text->attributes[22][6], TEXT_YELLOW | TEXT_BLINK);
    M_End();
}

TEST(timeout_zeroes_award_before_modifiers_but_keeps_clear_side_effects)
{
    M_Begin();
    Text_Clear(TEXT_BLUE);
    StageBonus_AwardClear(&m_Assets, STAGE_FIVE, false);
    CHECK_EQ_INT(m_Award, 0);
    CHECK_EQ_INT(m_Bombs, 4);
    CHECK_EQ_STR(m_Events, "PSLHR");
    CHECK_EQ_INT(g_Text->attributes[18][6], TEXT_BLUE);
    CHECK_EQ_INT(g_Text->attributes[19][6], TEXT_BLUE);
    CHECK_EQ_INT(g_Text->attributes[20][6], TEXT_RED);
    CHECK_EQ_INT(m_Assets.modifiers[0].count, 22);
    CHECK_EQ_INT(g_Text->codes[20][40], 0x5f01);
    CHECK_EQ_INT(g_Text->codes[20][44], 0x3003);
    M_CheckGaiji(21, 34, 2, TEXT_WHITE);
    M_CheckGaiji(21, 46, 0xa0, TEXT_WHITE);
    M_End();
}

TEST(extra_all_clear_disables_extends_and_keeps_word_life_underflow)
{
    M_Begin();
    m_Session->stage = STAGE_EXTRA;
    m_Session->options.rank = 1;
    m_Session->credit_lives = 3;
    m_Session->lives = 0;
    m_Score.digits[0] = 0;
    StageBonus_AwardAllClear(&m_Assets, true);
    CHECK_EQ_INT(m_Award, 645360);
    CHECK_EQ_INT(m_Session->bombs, 3);
    CHECK_EQ_INT(m_Bombs, 0);
    CHECK_EQ_INT(m_Performance, 0);
    CHECK_EQ_STR(m_Events, "PDS");
    M_CheckGaiji(4, 19, 0x5c, TEXT_WHITE);
    M_CheckGaiji(14, 38, 0xa6, TEXT_WHITE);
    M_CheckGaiji(14, 46, 0xa6, TEXT_WHITE);
    M_End();
}

TEST(extra_all_clear_ignores_configured_difficulty)
{
    for (int8_t rank = 0; rank < 4; rank++) {
        M_Begin();
        m_Session->stage = STAGE_EXTRA;
        m_Session->options.rank = rank;
        m_Session->credit_lives = 3;
        m_Session->lives = 2;
        m_Score.digits[0] = 0;
        Text_Clear(TEXT_BLUE);
        StageBonus_AwardAllClear(&m_Assets, true);
        CHECK_EQ_INT(m_Award, 50000);
        CHECK_EQ_INT(g_Text->attributes[20][6], TEXT_BLUE);
        CHECK_EQ_STR(m_Events, "PDS");
        M_End();
    }
}

TEST(invalid_font_leaves_all_bonus_assets_empty_and_freeable)
{
    TestAllocator_Init(&m_Memory);
    const TEXT_FONT invalid = {};
    STAGE_BONUS_ASSETS assets;
    memset(&assets, 0xa5, sizeof(assets));
    CHECK(!Result_Ignore(
        StageBonus_Load(&invalid, &m_Memory.allocator, &assets)));
    const STAGE_BONUS_ASSETS empty = {};
    CHECK_EQ_INT(memcmp(&assets, &empty, sizeof(assets)), 0);
    StageBonus_Free(&assets, &m_Memory.allocator);
    CHECK_EQ_INT(m_Memory.live_blocks, 0);
}
