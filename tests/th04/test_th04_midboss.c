#include "tests/test.h"
#include "th04/audio.h"
#include "th04/background.h"
#include "th04/bullet_pool.h"
#include "th04/display/draw.h"
#include "th04/effect_pool.h"
#include "th04/hud.h"
#include "th04/item_pool.h"
#include "th04/midboss.h"
#include "th04/point_number_pool.h"
#include "th04/score.h"
#include "th04/shot_pool.h"
#include "th04/spark_pool.h"

#include "core/base/utils.h"
#include "pc98/zun/random.h"

typedef struct {
    uint16_t pattern;
    int16_t left;
    int16_t top;
    bool white;
} DRAW;

static BACKGROUND m_Background;

const BACKGROUND *const g_Background = &m_Background;

static BULLET_POOL m_Bullets;

const BULLET_POOL *const g_BulletPool = &m_Bullets;

static uint8_t m_Byte;
static const BFNT_PATTERN_BANK m_Bank = {
    .width = 32,
    .height = 32,
    .count = 256,
    .bytes = &m_Byte,
};

static BFNT_PATTERN_IMAGE m_Patterns[256];
static DRAW m_Draws[32];
static size_t m_DrawCount;
static size_t m_TileCount;
static size_t m_TileFailure;
static uint16_t m_Tiles[8];
static MATH16_VECTOR m_TilePosition;
static size_t m_Invalidations;
static uint16_t m_InvalidWidth;
static uint16_t m_Damage;
static size_t m_Hits;
static int16_t m_Hp;
static int16_t m_MaxHp;
static size_t m_HudCalls;
static size_t m_Fires;
static BULLET_TEMPLATE m_LastFire;
static int16_t m_FirstVelocity;
static bool m_Contact;
static uint32_t m_Score;
static size_t m_Points;
static size_t m_Items[7];
static int16_t m_Shake;
static uint16_t m_SparkCount;

void Audio_PlayEffect(AUDIO_EFFECT id)
{
}

RESULT Background_SetTileVram(
    const MATH16_VECTOR position, const uint16_t offset)
{
    m_TilePosition = position;
    m_Tiles[m_TileCount++ % 8] = offset;
    FAIL_IF(m_TileCount == m_TileFailure, "Authored missing tile");
    return OK;
}

void Background_SetSpeed(const uint8_t speed)
{
    m_Background.speed = speed;
}

void Background_Invalidate(
    MATH16_VECTOR center, const uint16_t width, uint16_t height)
{
    m_Invalidations++;
    m_InvalidWidth = width;
}

void BulletPool_SetTemplate(const BULLET_TEMPLATE *const value)
{
    m_Bullets.template = *value;
}

void BulletPool_TuneTemplate(void)
{
    m_Bullets.template.velocity.x = 123;
    m_Bullets.template.velocity.y = -456;
}

RESULT BulletPool_Add(
    MATH16_VECTOR player, bool special, bool fixed_speed,
    bool *const player_hit)
{
    if (m_Fires++ == 0) {
        m_FirstVelocity = m_Bullets.template.velocity.x;
    }
    m_LastFire = m_Bullets.template;
    m_Bullets.template.velocity.x++;
    m_Bullets.template.velocity.y--;
    *player_hit |= m_Contact;
    return OK;
}

void BulletPool_SetGatherTemplate(const GATHER_TEMPLATE *const value)
{
    m_Bullets.gather_template = *value;
}

void BulletPool_AddGatherStack(
    const uint16_t frame, const uint8_t color0, const uint8_t color2)
{
    if (frame == 0) {
        m_Bullets.gather_template.color = color0;
    } else if (frame == 2) {
        m_Bullets.gather_template.color = color2;
    }
}

void BulletPool_SetSpecialControl(const uint8_t value)
{
    m_Bullets.special_control = value;
}

void BulletPool_SetZap(const uint8_t value)
{
    m_Bullets.zap = value;
}

uint16_t ShotPool_Hit(
    MATH16_VECTOR center, MATH16_VECTOR radius, const bool against_boss,
    bool bombing, uint16_t frame)
{
    CHECK(!against_boss);
    m_Hits++;
    return m_Damage;
}

void Hud_UpdateHp(const int16_t current, const int16_t maximum)
{
    m_Hp = current;
    m_MaxHp = maximum;
    m_HudCalls++;
}

void Score_Add(const uint32_t points)
{
    m_Score += points;
}

void PointNumberPool_Add(
    MATH16_VECTOR center, const uint16_t points, const bool yellow,
    const bool times_two)
{
    CHECK_EQ_INT(points, 1280);
    CHECK(yellow);
    CHECK(!times_two);
    CHECK(center.x >= 0 && center.x <= 6144);
    m_Points++;
}

void ItemPool_Add(MATH16_VECTOR position, const ITEM_KIND kind)
{
    CHECK(kind >= ITEM_POWER && kind <= ITEM_FULL_POWER);
    m_Items[kind]++;
}

void EffectPool_StartShake(const int16_t frames)
{
    m_Shake = frames;
}

void SparkPool_AddCircle(
    MATH16_VECTOR center, int16_t radius, const uint16_t count)
{
    m_SparkCount = count;
}

void Draw_PackedPattern(
    const BFNT_PATTERN_BANK *const bank, const uint16_t image,
    const int16_t left, const int16_t top, const bool roll)
{
    CHECK(bank == &m_Bank);
    CHECK(roll);
    if (m_DrawCount < ARRAY_SIZE(m_Draws)) {
        m_Draws[m_DrawCount] = (DRAW) { image, left, top, false };
    }
    m_DrawCount++;
}

void Draw_PackedPatternMask(
    const BFNT_PATTERN_BANK *const bank, const uint16_t image,
    const int16_t left, const int16_t top, const uint8_t plane,
    const uint8_t color, const bool roll)
{
    CHECK_EQ_INT(plane, 0);
    CHECK_EQ_INT(color, 15);
    const size_t index = m_DrawCount;
    Draw_PackedPattern(bank, image, left, top, roll);
    if (index < ARRAY_SIZE(m_Draws)) {
        m_Draws[index].white = true;
    }
}

static void M_Prepare(const STAGE stage)
{
    memset(&m_Background, 0, sizeof(m_Background));
    m_Background.speed = 2;
    memset(&m_Bullets, 0, sizeof(m_Bullets));
    m_Bullets.gather_template.radius = 777;
    m_DrawCount = m_TileCount = m_TileFailure = m_Invalidations = 0;
    m_Hits = m_HudCalls = m_Fires = m_Points = 0;
    m_Damage = m_Score = m_Shake = m_SparkCount = 0;
    m_Contact = false;
    memset(m_Items, 0, sizeof(m_Items));
    for (size_t i = 0; i < ARRAY_SIZE(m_Patterns); i++) {
        m_Patterns[i] = (BFNT_PATTERN_IMAGE) { &m_Bank, i };
    }
    Random_Init(RANDOM_RING_END_CURSOR);
    Random_Reset();
    Random_Seed(318);
    Random_Fill(RANDOM_FILL_BACKWARD);
    Random_Rewind();
    Midboss_Begin();
    Midboss_Reset();
    Midboss_StartStage(stage);
}

static void M_Update(
    const uint16_t frame, MATH16_VECTOR *const homing, bool *const hit)
{
    CHECK(Result_Ignore(Midboss_Update(
        (MATH16_VECTOR) { 3072, 5120 }, false, false, frame, homing, hit)));
}

TEST(equality_null_activation_and_zero_store_preserve_source_dispatch)
{
    M_Prepare(STAGE_FIVE);
    Midboss_Activate(59999);
    CHECK(!g_Midboss->active);
    Midboss_Activate(60000);
    CHECK(g_Midboss->active);
    MATH16_VECTOR homing = { 123, 456 };
    bool hit = true;
    M_Update(60000, &homing, &hit);
    CHECK_EQ_INT(homing.x, 123);
    CHECK(hit);
    CHECK_EQ_INT(m_HudCalls, 0);
    CHECK(Result_Ignore(Midboss_Draw(m_Patterns, 60000, true)));
    CHECK_EQ_INT(m_DrawCount, 0);
    Midboss_Invalidate();
    CHECK_EQ_INT(m_Invalidations, 1);
    CHECK_EQ_INT(m_InvalidWidth, 64);
    Midboss_Reset();
    Midboss_ClearStartFrame();
    Midboss_Activate(65535);
    CHECK(!g_Midboss->active);
    Midboss_Activate(0);
    CHECK(g_Midboss->active);
    Midboss_End();
}

TEST(stage_one_emergence_uses_compiled_tiles_and_fires_from_current_template)
{
    M_Prepare(STAGE_ONE);
    m_Background.fraction = 173;
    Midboss_Activate(3100);
    MATH16_VECTOR homing = { -15984, -15984 };
    bool hit = false;
    for (size_t i = 0; i < 288; i++) {
        M_Update(3100 + i, &homing, &hit);
    }
    CHECK_EQ_INT(m_TileCount, 1156);
    CHECK_EQ_INT(m_Tiles[0], 0x554a);
    CHECK_EQ_INT(m_Tiles[1], 0x5a4a);
    CHECK_EQ_INT(m_Tiles[2], 0x284c);
    CHECK_EQ_INT(m_Tiles[3], 0x2d4c);
    CHECK_EQ_INT(m_MaxHp, 620);
    CHECK_EQ_INT(m_Hp, 800);
    CHECK(Result_Ignore(Midboss_Draw(m_Patterns, 3387, false)));
    CHECK_EQ_INT(m_Draws[0].pattern, 136);
    CHECK_EQ_INT(m_Draws[0].left, 208);
    CHECK_EQ_INT(m_Draws[0].top, 86);
    for (size_t i = 0; i < 121; i++) {
        M_Update(3388 + i, &homing, &hit);
    }
    for (size_t i = 0; i < 8; i++) {
        M_Update(3509 + i, &homing, &hit);
    }
    CHECK_EQ_INT(m_Fires, 2);
    CHECK_EQ_INT(m_FirstVelocity, 123);
    CHECK_EQ_INT(m_LastFire.velocity.x, 124);
    CHECK_EQ_INT(m_LastFire.pattern, 76);
    CHECK_EQ_INT(m_LastFire.angle, 127);
    Midboss_End();
}

TEST(full_signed_word_damage_and_damage_flash_survive_stage_reset)
{
    M_Prepare(STAGE_THREE);
    Midboss_Activate(1600);
    MATH16_VECTOR homing = {};
    bool hit = false;
    for (size_t i = 0; i < 20; i++) {
        M_Update(1600 + i, &homing, &hit);
    }
    m_Damage = 256;
    M_Update(1620, &homing, &hit);
    CHECK_EQ_INT(m_Hp, 594);
    CHECK_EQ_INT(m_Bullets.gather_template.radius, 777);
    m_Damage = UINT16_MAX;
    M_Update(1621, &homing, &hit);
    CHECK_EQ_INT(m_Hp, 595);
    m_Damage = 1000;
    M_Update(1622, &homing, &hit);
    CHECK_EQ_INT(m_Score, 25600);
    CHECK_EQ_INT(m_Points, 20);
    CHECK_EQ_INT(m_Items[ITEM_LIFE], 1);
    CHECK_EQ_INT(m_SparkCount, 48);
    CHECK(Result_Ignore(Midboss_Draw(m_Patterns, 1622, false)));
    CHECK_EQ_INT(m_DrawCount, 16);
    Midboss_Reset();
    Midboss_StartStage(STAGE_FOUR);
    Midboss_Activate(2800);
    m_Damage = 0;
    for (size_t i = 0; i < 48; i++) {
        M_Update(2800 + i, &homing, &hit);
    }
    m_DrawCount = 0;
    CHECK(Result_Ignore(Midboss_Draw(m_Patterns, 2847, false)));
    CHECK_EQ_INT(m_Draws[0].pattern, 160);
    CHECK(m_Draws[0].white);
    CHECK(Result_Ignore(Midboss_Draw(m_Patterns, 2847, false)));
    CHECK(!m_Draws[1].white);
    Midboss_End();
}

TEST(stage_two_finishes_all_patterns_and_retains_its_gather_radius)
{
    M_Prepare(STAGE_TWO);
    Midboss_Activate(2600);
    MATH16_VECTOR homing = {};
    bool hit = false;
    for (size_t i = 0; i < 4096 && g_Midboss->active; i++) {
        M_Update(2600 + i, &homing, &hit);
    }
    CHECK(!g_Midboss->active);
    CHECK(m_Fires > 50);
    CHECK_EQ_INT(m_Bullets.gather_template.radius, 1536);
    CHECK_EQ_INT(m_Score, 0);
    CHECK_EQ_INT(m_Items[ITEM_BOMB], 0);
    CHECK_EQ_INT(m_Hp, 0);
    Midboss_End();
}

TEST(stage_four_rearms_second_appearance_and_changes_its_drop)
{
    M_Prepare(STAGE_FOUR);
    Midboss_Activate(2800);
    MATH16_VECTOR homing = {};
    bool hit = false;
    for (size_t i = 0; i < 6000 && g_Midboss->active; i++) {
        M_Update(2800 + i, &homing, &hit);
    }
    CHECK(!g_Midboss->active);
    CHECK_EQ_INT(m_Items[ITEM_BOMB], 0);
    Midboss_Activate(2800);
    CHECK(!g_Midboss->active);
    Midboss_Activate(5600);
    CHECK(g_Midboss->active);
    for (size_t i = 0; i < 48; i++) {
        M_Update(5600 + i, &homing, &hit);
    }
    m_Damage = 1200;
    M_Update(5648, &homing, &hit);
    CHECK_EQ_INT(m_Items[ITEM_LIFE], 1);
    CHECK_EQ_INT(m_Score, 38400);
    CHECK_EQ_INT(m_Shake, 12);
    Midboss_End();
}

TEST(extra_runs_its_complete_phase_chain_and_preserves_homing)
{
    M_Prepare(STAGE_EXTRA);
    Midboss_Activate(5400);
    MATH16_VECTOR homing = { 101, 202 };
    bool hit = false;
    m_Contact = true;
    for (size_t i = 0; i < 4000 && g_Midboss->active; i++) {
        M_Update(5400 + i, &homing, &hit);
    }
    CHECK(!g_Midboss->active);
    CHECK_EQ_INT(homing.x, 101);
    CHECK_EQ_INT(homing.y, 202);
    CHECK(hit);
    CHECK(m_Fires > 100);
    CHECK_EQ_INT(m_HudCalls, 0);
    CHECK_EQ_INT(m_Hits, 0);
    CHECK_EQ_INT(m_Score, 0);
    CHECK_EQ_INT(m_Items[ITEM_DREAM], 4);
    CHECK_EQ_INT(m_Items[ITEM_BIG_POWER], 4);
    CHECK_EQ_INT(m_Items[ITEM_LIFE], 1);
    Midboss_End();
}

TEST(tile_failure_retains_first_call_and_stops_before_later_effects)
{
    M_Prepare(STAGE_ONE);
    Midboss_Activate(3100);
    m_TileFailure = 1;
    MATH16_VECTOR homing = {};
    bool hit = false;
    CHECK(!Result_Ignore(
        Midboss_Update((MATH16_VECTOR) {}, false, false, 3100, &homing, &hit)));
    CHECK_EQ_INT(m_TileCount, 1);
    CHECK_EQ_INT(m_TilePosition.x, 2816);
    CHECK_EQ_INT(m_TilePosition.y, 5616);
    CHECK_EQ_INT(m_HudCalls, 0);
    CHECK_EQ_INT(m_Hits, 0);
    Midboss_End();
}
