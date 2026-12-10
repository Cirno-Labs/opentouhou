#include "tests/test.h"
#include "th05/audio.h"
#include "th05/background.h"
#include "th05/bullet_pool.h"
#include "th05/display/draw.h"
#include "th05/enemy_pool.h"
#include "th05/item_pool.h"
#include "th05/performance.h"
#include "th05/score.h"
#include "th05/session.h"
#include "th05/shot_pool.h"
#include "th05/spark_pool.h"

#include "pc98/zun/random.h"

static BACKGROUND m_Background;

const BACKGROUND *const g_Background = &m_Background;

static ITEM_POOL m_Items;

const ITEM_POOL *const g_ItemPool = &m_Items;

static SESSION m_Session;

const SESSION *const g_Session = &m_Session;

static uint8_t m_Bytes[2 * 640];
static const BFNT_PATTERN_BANK m_Bank = {
    .width = 32,
    .height = 32,
    .count = 2,
    .bytes = m_Bytes,
};

static BFNT_PATTERN_IMAGE m_Images[256];
static STAGE_SCRIPT m_Script;
static const SHOT_BOMB m_Bomb;
static MATH16_VECTOR m_Player;
static MATH16_VECTOR m_Homing;
static bool m_Hit;
static uint16_t m_Damage;
static uint8_t m_Performance;
static unsigned m_Hits;
static unsigned m_Draws;
static unsigned m_WhiteDraws;
static unsigned m_Invalidations;
static unsigned m_Fires;
static unsigned m_Sounds;
static unsigned m_Drops;
static uint16_t m_LastImage;
static int16_t m_Left;
static BULLET_TEMPLATE m_Template;
static BULLET_TEMPLATE m_Fired;
static bool m_Special;
static bool m_FixedSpeed;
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
    m_Template = *value;
}

void BulletPool_TuneTemplate(void)
{
    M_Event('T');
}

void BulletPool_Add(
    const MATH16_VECTOR player, const bool special, const bool fixed_speed,
    bool *const player_hit)
{
    CHECK_EQ_INT(player.x, m_Player.x);
    m_Fired = m_Template;
    m_Special = special;
    m_FixedSpeed = fixed_speed;
    m_Fires++;
}

uint8_t Performance_GetValue(void)
{
    return m_Performance;
}

void Audio_PlayEffect(const AUDIO_EFFECT id)
{
    m_Sounds++;
    if (id == AUDIO_EFFECT_PATTERN_FIRE) {
        M_Event('A');
    }
}

uint16_t ShotPool_Hit(
    const MATH16_VECTOR center, const MATH16_VECTOR radius,
    const bool against_boss, const SHOT_BOMB *const bomb, const uint16_t frame)
{
    CHECK(!against_boss && bomb == &m_Bomb);
    CHECK_EQ_INT(radius.x, 256);
    CHECK_EQ_INT(radius.y, 192);
    m_Hits++;
    return m_Damage;
}

void ItemPool_Add(const MATH16_VECTOR position, const ITEM_KIND kind)
{
    m_Drop = kind;
    m_Drops++;
    M_Event('I');
}

void ItemPool_SetDream(const uint8_t dream)
{
    m_Items.dream = dream;
    M_Event('D');
}

void Score_Add(const uint32_t points)
{
    CHECK_EQ_INT(points, 65535);
    M_Event('Q');
}

void SparkPool_AddRandom(
    const MATH16_VECTOR center, const int16_t radius, const uint16_t count)
{
    CHECK_EQ_INT(radius, 64);
    CHECK_EQ_INT(count, 7);
    M_Event('S');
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
    memset(&m_Items, 0, sizeof(m_Items));
    memset(&m_Session, 0, sizeof(m_Session));
    memset(m_Images, 0, sizeof(m_Images));
    m_Images[128].bank = &m_Bank;
    m_Images[129].bank = &m_Bank;
    m_Images[129].image = 1;
    m_Items.dream = 1;
    m_Player.x = 300 * 16;
    m_Player.y = 200 * 16;
    m_Damage = 0;
    m_Performance = 32;
    m_Hit = false;
    m_Hits = m_Draws = m_WhiteDraws = m_Invalidations = 0;
    m_Fires = m_Sounds = m_Drops = 0;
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

static bool M_UpdateAt(const uint16_t frame)
{
    return Result_Ignore(
        EnemyPool_Update(m_Player, &m_Bomb, frame, &m_Homing, &m_Hit));
}

static bool M_Update(void)
{
    return M_UpdateAt(1);
}

static void M_Add(const uint8_t item, const uint8_t subtype)
{
    EnemyPool_Add(0, (MATH16_VECTOR) { 100 * 16, 100 * 16 }, item, subtype);
}

TEST(homing_targets_the_lowest_enemy_even_below_the_player)
{
    static const uint8_t code[] = {
        1, 128, 100, 0, 20, 0, 2, 64, 16, 0, 9, 255,
    };
    M_Begin(code, sizeof(code));
    m_Player.y = 50 * 16;
    M_Add(0xff, 0);
    EnemyPool_Invalidate();
    CHECK_EQ_INT(m_Invalidations, 0);
    CHECK(M_Update());
    CHECK_EQ_INT(m_Homing.x, 100 * 16);
    CHECK_EQ_INT(m_Homing.y, 101 * 16);
    CHECK_EQ_INT(m_Hits, 1);
    CHECK(Result_Ignore(EnemyPool_Draw(m_Images, false)));
    CHECK_EQ_INT(m_Left, 116);
    EnemyPool_Invalidate();
    CHECK_EQ_INT(m_Invalidations, 1);
    EnemyPool_End();
}

TEST(dream_rises_on_interval_multiples_shrunk_by_targets_and_stage)
{
    static const uint8_t code[] = { 1, 128, 100, 0, 20, 0, 9, 255, 53, 2 };
    M_Begin(code, sizeof(code));
    M_Add(0xff, 0);
    CHECK(M_UpdateAt(135));
    CHECK_EQ_STR(m_Events, "");
    CHECK(M_UpdateAt(136));
    CHECK_EQ_STR(m_Events, "D");
    CHECK_EQ_INT(m_Items.dream, 2);
    m_Session.stage = STAGE_THREE;
    CHECK(M_UpdateAt(104));
    CHECK_EQ_INT(m_Items.dream, 3);
    m_Session.stage = STAGE_EXTRA;
    CHECK(M_UpdateAt(40));
    CHECK_EQ_INT(m_Items.dream, 4);
    m_Items.dream = ITEM_DREAM_MAX;
    CHECK(M_UpdateAt(40));
    CHECK_EQ_INT(m_Items.dream, ITEM_DREAM_MAX);
    EnemyPool_End();
}

TEST(turn_opcodes_pick_drift_from_the_new_y_velocity_low_byte)
{
    // Speed 16 at angle 64 gives velocity (0,16): opcode 7 drifts with the
    // next two bytes as offsets and the third as duration, length 4.
    static const uint8_t drift[] = {
        1, 128, 100, 0, 20, 0, 47, 64, 16, 7, 3, 0xfe, 0, 9, 255,
    };
    // Speed 16 at angle 0 gives velocity (16,0): opcode 8 does not drift
    // and is two bytes long.
    static const uint8_t plain[] = {
        1, 128, 100, 0, 20, 0, 47, 0, 16, 8, 0, 9, 255,
    };
    M_Begin(drift, sizeof(drift));
    M_Add(0xff, 0);
    CHECK(M_Update());
    CHECK_EQ_INT(m_Homing.x, 100 * 16 + 3);
    CHECK_EQ_INT(m_Homing.y, 100 * 16 + 14);
    CHECK(M_Update());
    CHECK_EQ_INT(m_Homing.x, 100 * 16 + 3);
    EnemyPool_End();
    M_Begin(plain, sizeof(plain));
    M_Add(0xff, 0);
    CHECK(M_Update());
    CHECK_EQ_INT(m_Homing.x, 101 * 16);
    CHECK(M_Update());
    CHECK_EQ_INT(m_Homing.x, 101 * 16);
    EnemyPool_End();
}

TEST(keep_moving_retains_the_wave_velocity_that_move_current_recomputes)
{
    static const uint8_t keep[] = {
        1, 128, 100, 0, 20, 0, 11, 0, 0, 5, 0, 54, 0, 9, 255,
    };
    static const uint8_t current[] = {
        1, 128, 100, 0, 20, 0, 11, 0, 0, 5, 0, 3, 0, 9, 255,
    };
    M_Begin(keep, sizeof(keep));
    M_Add(0xff, 0);
    CHECK(M_Update());
    CHECK_EQ_INT(m_Homing.y, 100 * 16 + 5);
    CHECK(M_Update());
    CHECK_EQ_INT(m_Homing.y, 100 * 16 + 10);
    EnemyPool_End();
    M_Begin(current, sizeof(current));
    M_Add(0xff, 0);
    CHECK(M_Update());
    CHECK(M_Update());
    CHECK_EQ_INT(m_Homing.y, 100 * 16 + 5);
    EnemyPool_End();
}

TEST(wave_opcodes_put_the_cosine_on_x_or_on_y)
{
    static const uint8_t wave_x[] = {
        1, 128, 100, 0, 20, 0, 11, 32, 0, 0xfd, 255,
    };
    static const uint8_t wave_y[] = {
        1, 128, 100, 0, 20, 0, 12, 32, 0, 0xfd, 255,
    };
    M_Begin(wave_x, sizeof(wave_x));
    M_Add(0xff, 0);
    CHECK(M_Update());
    CHECK_EQ_INT(m_Homing.x, 100 * 16 + 32);
    CHECK_EQ_INT(m_Homing.y, 100 * 16 - 3);
    EnemyPool_End();
    M_Begin(wave_y, sizeof(wave_y));
    M_Add(0xff, 0);
    CHECK(M_Update());
    CHECK_EQ_INT(m_Homing.x, 100 * 16 - 3);
    CHECK_EQ_INT(m_Homing.y, 100 * 16 + 32);
    EnemyPool_End();
}

TEST(subtype_skip_jumps_on_mismatch_and_wraps_its_length_in_8_bits)
{
    static const uint8_t code[] = {
        1, 128, 100, 0, 20, 0, 52, 1, 2, 38, 7, 38, 8, 9, 255,
    };
    static const uint8_t wrap[] = { 1, 128, 100, 0, 20, 0, 52, 1, 253 };
    M_Begin(code, sizeof(code));
    M_Add(0xff, 1);
    CHECK(M_Update());
    CHECK_EQ_INT(m_Sounds, 2);
    EnemyPool_End();
    M_Begin(code, sizeof(code));
    M_Add(0xff, 2);
    CHECK(M_Update());
    CHECK_EQ_INT(m_Sounds, 1);
    EnemyPool_End();
    M_Begin(wrap, sizeof(wrap));
    M_Add(0xff, 2);
    CHECK(!M_Update());
    EnemyPool_End();
}

TEST(fire_opcodes_reach_the_three_emitters_with_the_whole_template)
{
    static const uint8_t code[] = {
        1,    128,  100, 0, 20, 0,  18, 1, 2,  3, 42, 5,  20, 16, 0,
        0xe0, 0xff, 32,  4, 8,  33, 2,  6, 56, 9, 17, 55, 57, 9,  255,
    };
    M_Begin(code, sizeof(code));
    M_Add(0xff, 0);
    CHECK(M_Update());
    CHECK_EQ_INT(m_Fires, 3);
    CHECK_EQ_STR(m_Events, "TTT");
    CHECK(!m_Special && m_FixedSpeed);
    CHECK_EQ_INT(m_Fired.spawn_type, 1);
    CHECK_EQ_INT(m_Fired.group, 2);
    CHECK_EQ_INT(m_Fired.angle, 3);
    CHECK_EQ_INT(m_Fired.speed, 42);
    CHECK_EQ_INT(m_Fired.pattern, 5);
    CHECK_EQ_INT(m_Fired.origin.x, 100 * 16 + 16);
    CHECK_EQ_INT(m_Fired.origin.y, 100 * 16 - 32);
    CHECK_EQ_INT(m_Fired.spread, 4);
    CHECK_EQ_INT(m_Fired.spread_delta, 8);
    CHECK_EQ_INT(m_Fired.stack, 2);
    CHECK_EQ_INT(m_Fired.stack_delta, 6);
    CHECK_EQ_INT(m_Fired.special_motion, 9);
    EnemyPool_End();
}

TEST(interval_scales_around_32_and_keeps_a_wrapped_low_byte)
{
    static const struct {
        uint8_t performance;
        uint8_t frames;
        uint8_t rank;
        uint8_t interval;
    } cases[] = {
        { 48, 100, 1, 75 },  { 16, 200, 1, 250 }, { 0, 250, 1, 255 },
        { 255, 100, 1, 16 }, { 255, 50, 1, 132 }, { 32, 100, 0, 255 },
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        const uint8_t code[] = {
            1, 128, 100, 0, 20, 0, 28, cases[i].frames, 29, 9, 255, 53, 2,
        };
        M_Begin(code, sizeof(code));
        EnemyPool_End();
        EnemyPool_Begin(cases[i].rank);
        EnemyPool_StartStage(&m_Script);
        m_Performance = cases[i].performance;
        M_Add(0xff, 0);
        unsigned first = 0;
        unsigned second = 0;
        for (unsigned frame = 1; frame <= 600 && second == 0; frame++) {
            const unsigned fires = m_Fires;
            CHECK(M_Update());
            if (m_Fires != fires) {
                if (first == 0) {
                    first = frame;
                } else {
                    second = frame;
                }
            }
        }
        CHECK_EQ_INT(second - first, cases[i].interval);
        CHECK(!m_Special && !m_FixedSpeed);
        EnemyPool_End();
    }
}

TEST(kills_drop_unless_item_fe_and_spark_seven_times)
{
    static const uint8_t code[] = {
        1, 128, 1, 0, 0xff, 0xff, 9, 255,
    };
    M_Begin(code, sizeof(code));
    M_Add(0xff, 0);
    m_Damage = 1;
    CHECK(M_Update());
    CHECK_EQ_INT(g_EnemyPool->killed, 1);
    CHECK_EQ_INT(g_EnemyPool->gone, 1);
    CHECK_EQ_INT(m_Drop, ITEM_NEXT_DROP);
    CHECK_EQ_STR(m_Events, "IAQS");
    EnemyPool_DropStageScripts();
    for (unsigned frame = 0; frame < 33; frame++) {
        CHECK(M_Update());
    }
    CHECK_EQ_INT(m_Hits, 1);
    EnemyPool_End();
    M_Begin(code, sizeof(code));
    M_Add(0xfe, 0);
    m_Damage = 1;
    CHECK(M_Update());
    CHECK_EQ_INT(m_Drops, 0);
    CHECK_EQ_STR(m_Events, "AQS");
    EnemyPool_End();
}

TEST(clip_bits_remove_only_on_their_axis_and_count_as_gone)
{
    static const uint8_t code[] = {
        1, 128, 100, 0, 20, 0, 34, 44, 0, 0, 0x60, 0x18, 3, 0, 35, 3, 0, 9, 255,
    };
    M_Begin(code, sizeof(code));
    M_Add(0xff, 0);
    CHECK(M_Update());
    CHECK(M_Update());
    CHECK_EQ_INT(g_EnemyPool->gone, 0);
    CHECK(M_Update());
    CHECK_EQ_INT(g_EnemyPool->gone, 1);
    CHECK_EQ_INT(g_EnemyPool->killed, 0);
    EnemyPool_End();
}

TEST(unknown_opcodes_and_nonyielding_cycles_fail_after_earlier_effects)
{
    static const uint8_t unknown[] = { 38, 7, 59 };
    static const uint8_t cycle[] = { 38, 7, 50, 0, 1, 53, 3 };
    M_Begin(unknown, sizeof(unknown));
    M_Add(0xff, 0);
    CHECK(!M_Update());
    CHECK_EQ_INT(m_Sounds, 1);
    EnemyPool_End();
    M_Begin(cycle, sizeof(cycle));
    M_Add(0xff, 0);
    CHECK(!M_Update());
    CHECK_EQ_INT(m_Sounds, 1);
    EnemyPool_End();
}

TEST(late_draw_advances_cels_and_flashes_white_once_after_damage)
{
    static const uint8_t code[] = {
        1, 128, 100, 0, 20, 0, 37, 2, 2, 9, 255,
    };
    M_Begin(code, sizeof(code));
    M_Add(0xff, 0);
    m_Damage = 1;
    CHECK(M_Update());
    CHECK(Result_Ignore(EnemyPool_Draw(m_Images, false)));
    CHECK_EQ_INT(m_WhiteDraws, 1);
    CHECK_EQ_INT(m_LastImage, 0);
    m_Damage = 0;
    CHECK(M_Update());
    CHECK(Result_Ignore(EnemyPool_Draw(m_Images, false)));
    CHECK_EQ_INT(m_Draws, 1);
    CHECK_EQ_INT(m_LastImage, 1);
    EnemyPool_End();
}

TEST(full_pool_bypasses_all_spawn_randomness)
{
    static const uint8_t code[] = { 1, 128, 100, 0, 20, 0, 9, 255 };
    M_Begin(code, sizeof(code));
    for (unsigned i = 0; i < 32; i++) {
        EnemyPool_Add(0, (MATH16_VECTOR) { 999 * 16, 999 * 16 }, 0, 0);
    }
    CHECK_EQ_INT(g_Random->cursor, 96);
    EnemyPool_Add(0, (MATH16_VECTOR) { 999 * 16, 999 * 16 }, 0, 0);
    CHECK_EQ_INT(g_Random->cursor, 96);
    EnemyPool_End();
}
