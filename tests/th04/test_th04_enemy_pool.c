#include "tests/test.h"
#include "th04/audio.h"
#include "th04/background.h"
#include "th04/bullet_pool.h"
#include "th04/display/draw.h"
#include "th04/enemy_pool.h"
#include "th04/item_pool.h"
#include "th04/performance.h"
#include "th04/score.h"
#include "th04/shot_pool.h"
#include "th04/spark_pool.h"

#include "pc98/zun/random.h"

static BACKGROUND m_Background;

const BACKGROUND *const g_Background = &m_Background;

static BULLET_POOL m_Bullets;

const BULLET_POOL *const g_BulletPool = &m_Bullets;

static uint8_t m_Bytes[2 * 640];
static uint8_t m_LargeBytes[2560];
static const BFNT_PATTERN_BANK m_Bank = {
    .width = 32,
    .height = 32,
    .count = 2,
    .bytes = m_Bytes,
};

static const BFNT_PATTERN_BANK m_LargeBank = {
    .width = 64,
    .height = 64,
    .count = 1,
    .bytes = m_LargeBytes,
};

static BFNT_PATTERN_IMAGE m_Images[256];
static STAGE_SCRIPT m_Script;
static MATH16_VECTOR m_Homing;
static bool m_Hit;
static uint16_t m_Damage;
static unsigned m_Hits;
static unsigned m_Draws;
static unsigned m_WhiteDraws;
static unsigned m_Invalidations;
static unsigned m_Fires;
static unsigned m_Sounds;
static uint16_t m_LastImage;
static int16_t m_Left;
static const BFNT_PATTERN_BANK *m_LastBank;
static BULLET_TEMPLATE m_Fired;
static ITEM_KIND m_Drop;
static char m_Events[64];
static size_t m_EventCount;

static void M_Event(const char event)
{
    CHECK(m_EventCount + 1 < sizeof(m_Events));
    m_Events[m_EventCount++] = event;
    m_Events[m_EventCount] = 0;
}

void BulletPool_SetTemplate(const BULLET_TEMPLATE *const value)
{
    m_Bullets.template = *value;
}

void BulletPool_TuneTemplate(void)
{
}

RESULT BulletPool_Add(
    const MATH16_VECTOR player, const bool special, const bool fixed_speed,
    bool *const player_hit)
{
    CHECK(!special && !fixed_speed);
    m_Fired = m_Bullets.template;
    m_Fires++;
    return OK;
}

uint8_t Performance_GetValue(void)
{
    return 16;
}

void Audio_PlayEffect(const AUDIO_EFFECT id)
{
    m_Sounds++;
    if (id == 3) {
        M_Event('A');
    }
}

uint16_t ShotPool_Hit(
    const MATH16_VECTOR center, const MATH16_VECTOR radius,
    const bool against_boss, const bool bombing, const uint16_t frame)
{
    CHECK(!against_boss);
    CHECK_EQ_INT(radius.x, 256);
    CHECK_EQ_INT(radius.y, 192);
    m_Hits++;
    return m_Damage;
}

void ItemPool_Add(const MATH16_VECTOR position, const ITEM_KIND kind)
{
    m_Drop = kind;
    M_Event('I');
}

void Score_Add(const uint32_t points)
{
    M_Event('Q');
}

void SparkPool_AddRandom(
    const MATH16_VECTOR center, const int16_t radius, const uint16_t count)
{
    CHECK_EQ_INT(radius, 64);
    CHECK_EQ_INT(count, 8);
    CHECK_EQ_INT(g_EnemyPool->gone, 0);
    CHECK_EQ_INT(g_EnemyPool->killed, 0);
    M_Event('S');
}

RESULT Background_SetTileVram(
    const MATH16_VECTOR position, const uint16_t offset)
{
    CHECK_EQ_INT(offset, 72);
    return OK;
}

void Background_Invalidate(
    const MATH16_VECTOR center, const uint16_t width, const uint16_t height)
{
    CHECK_EQ_INT(width, 32);
    CHECK_EQ_INT(height, 32);
    m_Invalidations++;
}

void Draw_PackedPattern(
    const BFNT_PATTERN_BANK *const bank, const uint16_t image,
    const int16_t left, const int16_t top, const bool roll)
{
    CHECK(roll);
    m_Draws++;
    m_LastBank = bank;
    m_LastImage = image;
    m_Left = left;
}

void Draw_PackedPatternMask(
    const BFNT_PATTERN_BANK *const bank, const uint16_t image,
    const int16_t left, const int16_t top, const uint8_t plane,
    const uint8_t color, const bool roll)
{
    CHECK(plane == 0 && color == 15 && roll);
    m_WhiteDraws++;
    m_LastBank = bank;
    m_LastImage = image;
}

static void M_Begin(const uint8_t *const code, const uint8_t size)
{
    memset(&m_Script, 0, sizeof(m_Script));
    m_Script.script_count = 1;
    m_Script.scripts[0].bytes = code;
    m_Script.scripts[0].size = size;
    m_Script.scripts[0].offset = 0x100;
    memset(&m_Background, 0, sizeof(m_Background));
    memset(&m_Bullets, 0, sizeof(m_Bullets));
    memset(m_Images, 0, sizeof(m_Images));
    m_Images[128].bank = &m_Bank;
    m_Images[129].bank = &m_Bank;
    m_Images[129].image = 1;
    m_Images[146].bank = &m_LargeBank;
    m_Damage = 0;
    m_Hit = false;
    m_Hits = m_Draws = m_WhiteDraws = m_Invalidations = m_Fires = m_Sounds = 0;
    m_EventCount = 0;
    m_Events[0] = 0;
    Random_Init(RANDOM_RING_END_CURSOR);
    Random_Reset();
    Random_Seed(318);
    Random_Fill(RANDOM_FILL_BACKWARD);
    Random_Rewind();
    EnemyPool_Begin(1);
    EnemyPool_StartStage(&m_Script);
}

static bool M_Update(void)
{
    return Result_Ignore(EnemyPool_Update(
        (MATH16_VECTOR) { 300 * 16, 300 * 16 }, false, 0, &m_Homing, &m_Hit));
}

static void M_Add(void)
{
    EnemyPool_Add(0, (MATH16_VECTOR) { 100 * 16, 100 * 16 }, 0xff);
}

TEST(
    timed_motion_runs_completion_frame_and_normal_vm_kill_does_not_skip_outer_update)
{
    static const uint8_t code[] = {
        0x10, 128, 100, 0, 20, 0, 0x8c, 0x01, 0, 16, 1, 0x06, 0, 0,
    };
    M_Begin(code, sizeof(code));
    M_Add();
    EnemyPool_Invalidate();
    CHECK_EQ_INT(m_Invalidations, 0);
    CHECK(M_Update());
    CHECK_EQ_INT(m_Homing.x, 101 * 16);
    CHECK(Result_Ignore(EnemyPool_Draw(m_Images, false)));
    CHECK_EQ_INT(m_Left, 117);
    CHECK(M_Update());
    CHECK_EQ_INT(m_Homing.x, 102 * 16);
    CHECK(M_Update());
    CHECK(M_Update());
    CHECK_EQ_INT(m_Hits, 4);
    CHECK(M_Update());
    CHECK_EQ_INT(m_Hits, 4);
    EnemyPool_End();
}

TEST(
    manual_fire_retains_global_template_bytes_and_autofire_copies_all_enemy_bytes)
{
    static const uint8_t manual[] = {
        0x10, 128,  100, 0,  20, 0, 0x8c, 0x21, 1,    16,   0, 0xe0,
        0xff, 0x40, 0,   32, 52, 1, 0x30, 7,    0x20, 0x06, 0, 0,
    };
    static const uint8_t automatic[] = {
        0x10, 128,  100, 0,  20, 0, 0x8c, 0x21, 1,    16,   0, 0xe0,
        0xff, 0x40, 0,   32, 52, 1, 0x2c, 0,    0x2b, 0x06, 0, 0,
    };
    for (unsigned mode = 0; mode < 2; mode++) {
        M_Begin(
            mode == 0 ? manual : automatic,
            mode == 0 ? sizeof(manual) : sizeof(automatic));
        m_Bullets.template.velocity.x = 123;
        m_Bullets.template.velocity.y = -456;
        m_Bullets.template.unused1 = 0xa1;
        m_Bullets.template.special_motion = 0x88;
        m_Bullets.template.unused2 = 0xa2;
        M_Add();
        CHECK(M_Update());
        CHECK_EQ_INT(m_Fires, 1);
        CHECK_EQ_INT(m_Fired.origin.x, 100 * 16 + 16);
        CHECK_EQ_INT(m_Fired.origin.y, 100 * 16 - 32);
        CHECK_EQ_INT(m_Fired.velocity.x, mode == 0 ? 123 : 0);
        CHECK_EQ_INT(m_Fired.velocity.y, mode == 0 ? -456 : 0);
        CHECK_EQ_INT(m_Fired.unused1, mode == 0 ? 0xa1 : 0);
        CHECK_EQ_INT(m_Fired.special_motion, mode == 0 ? 0x88 : 0);
        CHECK_EQ_INT(m_Fired.unused2, mode == 0 ? 0xa2 : 0);
        EnemyPool_End();
    }
}

TEST(finite_immediate_chain_exceeds4096_and_positive_timed_cycles_keep_yielding)
{
    static const uint8_t finite[] = {
        0x86, 1, 0x86, 1, 0x86, 1, 0x86, 1, 0x86, 1,    0x86, 1, 0x86, 1,
        0x86, 1, 0x86, 1, 0x86, 1, 0x86, 1, 0x86, 1,    0x86, 1, 0x86, 1,
        0x86, 1, 0x86, 1, 0x86, 1, 0x80, 0, 255,  0x06, 0,    0,
    };
    static const uint8_t timed[] = {
        0x10, 128, 100, 0, 20, 0, 0x8c, 0x06, 0, 0x80, 7, 1, 0x80, 7, 1,
    };
    M_Begin(finite, sizeof(finite));
    M_Add();
    CHECK(M_Update());
    CHECK_EQ_INT(m_Sounds, 17 * 256);
    EnemyPool_End();
    M_Begin(timed, sizeof(timed));
    M_Add();
    for (unsigned frame = 0; frame < 100; frame++) {
        CHECK(M_Update());
    }
    CHECK_EQ_INT(m_Hits, 100);
    EnemyPool_End();
}

TEST(
    nonyielding_cycle_fails_after_earlier_effects_without_an_instruction_budget)
{
    static const uint8_t code[] = { 0x86, 7, 0x80, 0, 1, 0x80, 0, 1 };
    M_Begin(code, sizeof(code));
    M_Add();
    CHECK(!M_Update());
    CHECK_EQ_INT(m_Sounds, 2);
    CHECK_EQ_INT(m_Homing.y, -15984);
    EnemyPool_End();
}

TEST(byte_damage_and_item_ff_keep_kill_order_and_released_animation_paths)
{
    static const uint8_t code[] = {
        0x10, 128, 1, 0, 20, 0, 0x8c, 0x06, 255, 0,
    };
    M_Begin(code, sizeof(code));
    M_Add();
    m_Damage = 256;
    CHECK(M_Update());
    CHECK_EQ_INT(g_EnemyPool->killed, 0);
    m_Damage = 257;
    CHECK(M_Update());
    CHECK_EQ_INT(g_EnemyPool->killed, 1);
    CHECK_EQ_INT(g_EnemyPool->gone, 1);
    CHECK_EQ_INT(m_Drop, ITEM_NEXT_DROP);
    CHECK_EQ_STR(m_Events, "IAQS");
    CHECK_EQ_INT(m_Homing.x, 100 * 16);
    EnemyPool_DropStageScripts();
    for (unsigned frame = 0; frame < 33; frame++) {
        CHECK(M_Update());
    }
    CHECK_EQ_INT(m_Hits, 2);
    const uint8_t cursor = g_Random->cursor;
    M_Add();
    CHECK_EQ_INT(g_Random->cursor, (uint8_t)(cursor + 1));
    CHECK(!M_Update());
    EnemyPool_End();
}

TEST(late_draw_advances_cels_and_uses_current_global_bindings)
{
    static const uint8_t code[] = {
        0x10, 128, 100, 0, 20, 0, 0x8c, 0x85, 2, 2, 0x06, 255, 0,
    };
    M_Begin(code, sizeof(code));
    M_Add();
    CHECK(M_Update());
    CHECK(Result_Ignore(EnemyPool_Draw(m_Images, false)));
    CHECK_EQ_INT(m_LastImage, 0);
    CHECK(M_Update());
    CHECK(Result_Ignore(EnemyPool_Draw(m_Images, false)));
    CHECK_EQ_INT(m_LastImage, 1);
    m_Images[128].bank = &m_LargeBank;
    CHECK(Result_Ignore(EnemyPool_Draw(m_Images, false)));
    CHECK_EQ_INT(m_LastImage, 0);
    CHECK(m_LastBank == &m_LargeBank);
    EnemyPool_End();
}

TEST(zero_animation_divisor_fails_only_at_the_admitted_draw)
{
    static const uint8_t code[] = {
        0x10, 128, 100, 0, 20, 0, 0x8c, 0x85, 2, 0, 0x06, 255, 0,
    };
    M_Begin(code, sizeof(code));
    M_Add();
    CHECK(M_Update());
    CHECK_EQ_INT(m_Draws, 0);
    CHECK(!Result_Ignore(EnemyPool_Draw(m_Images, false)));
    CHECK_EQ_INT(m_Draws, 0);
    EnemyPool_End();
}

TEST(full_pool_bypasses_all_spawn_randomness)
{
    static const uint8_t code[] = {
        0x10, 128, 100, 0, 20, 0, 0x8c, 0x06, 255, 0,
    };
    M_Begin(code, sizeof(code));
    for (unsigned i = 0; i < 32; i++) {
        EnemyPool_Add(0, (MATH16_VECTOR) { 999 * 16, 999 * 16 }, 0);
    }
    CHECK_EQ_INT(g_Random->cursor, 96);
    EnemyPool_Add(0, (MATH16_VECTOR) { 999 * 16, 999 * 16 }, 0);
    CHECK_EQ_INT(g_Random->cursor, 96);
    CHECK(M_Update());
    CHECK_EQ_INT(m_Hits, 32);
    EnemyPool_End();
}
