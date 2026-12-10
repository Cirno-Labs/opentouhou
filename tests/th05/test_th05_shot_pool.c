#include "tests/test.h"
#include "th05/background.h"
#include "th05/bullet_pool.h"
#include "th05/display/draw.h"
#include "th05/hud.h"
#include "th05/score.h"
#include "th05/shot_pool.h"
#include "th05/spark_pool.h"

#include "pc98/zun/random.h"

#include <string.h>

#define PATTERN_FIRST 20
#define DRAW_CAPACITY 128

static const uint8_t m_Powers[] = { 1, 6, 12, 16, 24, 32, 48, 72, 96, 128 };
// The damage of each character's whole volley at each level on the clock's
// first frame, from the decomp's shot functions and hit test.
static const uint16_t m_Damage[CHARACTER_COUNT][10] = {
    [CHARACTER_REIMU] = { 10, 10, 9, 11, 10, 10, 10, 12, 12, 10 },
    [CHARACTER_MARISA] = { 10, 10, 26, 28, 32, 27, 30, 32, 31, 32 },
    [CHARACTER_MIMA] = { 10, 10, 11, 12, 14, 16, 16, 18, 18, 19 },
    [CHARACTER_YUUKA] = { 8, 8, 9, 10, 10, 12, 12, 14, 15, 16 },
};

static const MATH16_VECTOR m_Player = { 192 * 16, 300 * 16 };
static const MATH16_VECTOR m_Absent = { -15984, -15984 };
static const MATH16_VECTOR m_Wide = { 1600, 1600 };

static uint8_t m_Bytes[16 * 160];
static const BFNT_PATTERN_BANK m_Patterns = {
    .width = 16,
    .height = 16,
    .count = 16,
    .bytes = m_Bytes,
};

static const BACKGROUND m_Background;
static BULLET_POOL m_Bullets;

const BACKGROUND *const g_Background = &m_Background;
const BULLET_POOL *const g_BulletPool = &m_Bullets;

static uint32_t m_Score;
static unsigned m_HudCalls;
static unsigned m_Sparks;
static unsigned m_Invalidations;
static unsigned m_Reflections;
static unsigned m_Draws;
static uint16_t m_Images[DRAW_CAPACITY];
static int16_t m_Lefts[DRAW_CAPACITY];

void Score_Add(const uint32_t points)
{
    m_Score += points;
}

void Hud_DrawPower(const uint8_t power, const uint8_t level)
{
    CHECK_EQ_INT(power, g_ShotPower->power);
    CHECK_EQ_INT(level, g_ShotPower->level);
    m_HudCalls++;
}

void SparkPool_AddRandom(
    const MATH16_VECTOR center, const int16_t radius, const uint16_t count)
{
    CHECK_EQ_INT(radius, 128);
    CHECK_EQ_INT(count, 1);
    m_Sparks++;
}

void Background_Invalidate(
    const MATH16_VECTOR center, const uint16_t width, const uint16_t height)
{
    CHECK_EQ_INT(width, 16);
    CHECK_EQ_INT(height, 16);
    m_Invalidations++;
}

void BulletPool_SetTemplate(const BULLET_TEMPLATE *const value)
{
    m_Bullets.template = *value;
}

void BulletPool_Add(
    const MATH16_VECTOR player, const bool special, const bool fixed_speed,
    bool *const player_hit)
{
    CHECK(!special && !fixed_speed);
    CHECK_EQ_INT(player.x, m_Player.x);
    *player_hit = true;
    m_Reflections++;
}

void Draw_PackedTinyPattern(
    const BFNT_PATTERN_BANK *const bank, const uint16_t image,
    const int16_t left, const int16_t top, const uint8_t extent)
{
    CHECK(bank == &m_Patterns && extent == 16);
    CHECK(m_Draws < DRAW_CAPACITY);
    m_Images[m_Draws] = image;
    m_Lefts[m_Draws++] = left;
}

static void M_Begin(
    const CHARACTER character, const uint8_t rank, const bool extra)
{
    m_Score = 0;
    m_HudCalls = m_Sparks = m_Invalidations = m_Reflections = m_Draws = 0;
    memset(&m_Bullets, 0, sizeof(m_Bullets));
    Random_Init(RANDOM_RING_END_CURSOR);
    Random_Reset();
    Random_Seed(318);
    Random_Fill(RANDOM_FILL_BACKWARD);
    Random_Rewind();
    ShotPool_Begin(character, rank, extra, &m_Patterns);
}

static void M_Level(const uint8_t level)
{
    ShotPool_SetPower(m_Powers[level]);
    ShotPool_RefreshLevel();
}

// Fires the clock's first frame and moves the volley once.
static void M_Volley(void)
{
    CHECK(ShotPool_UpdateFire(true, m_Player));
    ShotPool_Update(m_Absent);
}

TEST(every_character_and_level_hits_with_its_whole_volley)
{
    for (CHARACTER character = 0; character < CHARACTER_COUNT; character++) {
        for (uint8_t level = 0; level < 10; level++) {
            M_Begin(character, 1, false);
            M_Level(level);
            CHECK_EQ_INT(g_ShotPower->level, level);
            CHECK_EQ_INT(m_HudCalls, 1);
            M_Volley();
            const uint16_t damage =
                ShotPool_Hit(m_Player, m_Wide, false, nullptr, 1);
            CHECK_EQ_INT(damage, m_Damage[character][level]);
            CHECK_EQ_INT(m_Score, damage);
            CHECK_EQ_INT(ShotPool_Hit(m_Player, m_Wide, false, nullptr, 1), 0);
            ShotPool_End();
        }
    }
}

TEST(clock_fires_on_its_cycle_frames_and_plays_three_sounds)
{
    M_Begin(CHARACTER_MIMA, 1, false);
    M_Level(2);
    // Mima's options fire every third frame, her main shot every sixth.
    static const uint16_t expected[18] = {
        11, 0, 0, 7, 0, 0, 11, 0, 0, 7, 0, 0, 11, 0, 0, 7, 0, 0,
    };
    for (unsigned frame = 0; frame < 18; frame++) {
        CHECK_EQ_INT(
            ShotPool_UpdateFire(frame == 0, m_Player),
            frame == 0 || frame == 6 || frame == 12);
        ShotPool_Update(m_Absent);
        CHECK_EQ_INT(
            ShotPool_Hit(m_Player, m_Wide, false, nullptr, 1), expected[frame]);
    }
    CHECK(!ShotPool_UpdateFire(false, m_Player));
    CHECK(ShotPool_UpdateFire(true, m_Player));
    ShotPool_ResetFiring();
    CHECK(ShotPool_UpdateFire(true, m_Player));
    // A block skips the next frame even when pressed, then the clock
    // starts again on the press after it.
    ShotPool_BlockFiring();
    CHECK(!ShotPool_UpdateFire(true, m_Player));
    CHECK(ShotPool_UpdateFire(true, m_Player));
    ShotPool_End();
}

// Takes shots until the pool is full; the volley that started it took one.
static unsigned M_Fill(void)
{
    unsigned taken = 1;
    while (ShotPool_Add() != nullptr) {
        taken++;
    }
    return taken;
}

// Runs the clock on to its next main-shot frame.
static void M_NextVolley(void)
{
    for (unsigned frame = 0; frame < 6; frame++) {
        ShotPool_UpdateFire(false, m_Player);
    }
}

TEST(add_skips_a_slot_and_takes_the_record_past_the_pool)
{
    M_Begin(CHARACTER_REIMU, 1, false);
    M_Level(0);
    CHECK(ShotPool_UpdateFire(true, m_Player));
    CHECK_EQ_INT(M_Fill(), 32);
    // The next volley takes the even slots and the record past the end.
    M_NextVolley();
    CHECK_EQ_INT(M_Fill(), 32);
    ShotPool_Update(m_Absent);
    // Two volley shots of 10, then 61 shots of no damage, which deal 1.
    CHECK_EQ_INT(ShotPool_Hit(m_Player, m_Wide, false, nullptr, 1), 76);
    ShotPool_Update(m_Absent);
    ShotPool_ResetPool();
    ShotPool_ResetFiring();
    // The record past the end stays taken.
    CHECK(ShotPool_UpdateFire(true, m_Player));
    CHECK_EQ_INT(M_Fill(), 32);
    M_NextVolley();
    CHECK_EQ_INT(M_Fill(), 31);
    ShotPool_End();
}

TEST(homing_options_snap_to_a_target_straight_ahead)
{
    for (unsigned target = 0; target < 2; target++) {
        M_Begin(CHARACTER_REIMU, 1, false);
        M_Level(2);
        CHECK(ShotPool_UpdateFire(true, m_Player));
        const MATH16_VECTOR homing = { m_Player.x - 384, 0 };
        ShotPool_Update(target != 0 ? homing : m_Absent);
        ShotPool_Draw(false);
        CHECK_EQ_INT(m_Draws, 3);
        CHECK_EQ_INT(m_Images[0], 22 - PATTERN_FIRST + 1);
        // The left option shot starts 24 pixels left of the player at
        // angle 0xb8, 8 steps left of straight up.
        const int16_t start = 192 - 24 + 24;
        if (target != 0) {
            CHECK_EQ_INT(m_Lefts[0], start);
        } else {
            CHECK(m_Lefts[0] < start);
        }
        ShotPool_End();
    }
}

TEST(hits_become_sprites_that_show_four_cels)
{
    M_Begin(CHARACTER_MARISA, 1, false);
    M_Level(2);
    M_Volley();
    CHECK_EQ_INT(ShotPool_Hit(m_Player, m_Wide, false, nullptr, 1), 26);
    CHECK_EQ_INT(m_Sparks, 2);
    ShotPool_Draw(false);
    CHECK_EQ_INT(m_Draws, 3);
    CHECK_EQ_INT(m_Images[0], 32 - PATTERN_FIRST);
    CHECK_EQ_INT(m_Images[1], 32 - PATTERN_FIRST);
    CHECK_EQ_INT(m_Images[2], 28 - PATTERN_FIRST);
    for (unsigned frame = 1; frame <= 12; frame++) {
        ShotPool_Update(m_Absent);
        m_Draws = 0;
        ShotPool_Draw(false);
        CHECK_EQ_INT(m_Draws, frame < 12 ? 3 : 0);
        if (frame < 12) {
            CHECK_EQ_INT(m_Images[2], 28 - PATTERN_FIRST + frame / 3);
        }
    }
    m_Invalidations = 0;
    ShotPool_Invalidate();
    CHECK_EQ_INT(m_Invalidations, 3);
    ShotPool_Update(m_Absent);
    m_Invalidations = 0;
    ShotPool_Invalidate();
    CHECK_EQ_INT(m_Invalidations, 0);
    ShotPool_End();
}

TEST(boss_bomb_and_extra_rules_scale_the_damage)
{
    static const struct {
        CHARACTER character;
        bool extra;
        bool against_boss;
        bool bombing;
        uint16_t frame;
        uint16_t damage;
    } cases[] = {
        { CHARACTER_REIMU, false, true, false, 1, 11 },
        { CHARACTER_REIMU, true, true, false, 1, 12 },
        { CHARACTER_REIMU, true, false, false, 1, 8 },
        { CHARACTER_MARISA, false, true, false, 1, 8 },
        { CHARACTER_MIMA, false, true, true, 0, 13 },
        { CHARACTER_MIMA, false, true, true, 1, 1 },
        { CHARACTER_YUUKA, false, true, false, 1, 10 },
        { CHARACTER_YUUKA, true, true, true, 4, 6 },
        { CHARACTER_MARISA, false, false, true, 1, 32 },
        { CHARACTER_MARISA, false, false, true, 0, 36 },
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        M_Begin(cases[i].character, 1, cases[i].extra);
        M_Level(0);
        M_Volley();
        const SHOT_BOMB bomb = { 16, m_Player };
        const uint16_t damage = ShotPool_Hit(
            m_Player, m_Wide, cases[i].against_boss,
            cases[i].bombing ? &bomb : nullptr, cases[i].frame);
        CHECK_EQ_INT(damage, cases[i].damage);
        ShotPool_End();
    }
}

TEST(reflecting_hits_skip_three_of_four_frames_at_rank_zero)
{
    for (uint8_t rank = 0; rank < 2; rank++) {
        for (uint16_t frame = 0; frame < 2; frame++) {
            M_Begin(CHARACTER_REIMU, rank, false);
            M_Level(0);
            M_Volley();
            bool hit = false;
            CHECK_EQ_INT(
                ShotPool_HitReflect(m_Player, m_Wide, m_Player, frame, &hit),
                10);
            const bool reflected = rank != 0 || frame == 0;
            CHECK_EQ_INT(m_Reflections, reflected ? 1 : 0);
            CHECK_EQ_INT(hit, reflected);
            if (reflected) {
                CHECK_EQ_INT(m_Bullets.template.origin.x, m_Player.x);
                CHECK_EQ_INT(m_Bullets.template.origin.y, m_Player.y - 192);
            }
            CHECK_EQ_INT(m_Score, 10);
            ShotPool_End();
        }
    }
}
