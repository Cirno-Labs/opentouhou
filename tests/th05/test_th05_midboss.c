#include "tests/test.h"
#include "th05/audio.h"
#include "th05/background.h"
#include "th05/bullet_pool.h"
#include "th05/display/draw.h"
#include "th05/effect_pool.h"
#include "th05/hud.h"
#include "th05/item_pool.h"
#include "th05/midboss.h"
#include "th05/point_number_pool.h"
#include "th05/score.h"
#include "th05/shot_pool.h"
#include "th05/spark_pool.h"

#include "pc98/zun/random.h"

// Expected values come from the reconstruction's midboss/lifecycle.cpp,
// render_124.cpp, render3.cpp, stage1.cpp, stage2.cpp, stage3.cpp,
// stage3_patterns.cpp, stage4.cpp, transition4.cpp, stage5.cpp,
// stage5_patterns.cpp, render5.cpp, extra.cpp, extra_patterns.cpp,
// extra_schedule_data.cpp, render_extra.cpp and stage/setup.cpp.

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
static unsigned m_DrawCount;
static unsigned m_Invalidations;
static uint16_t m_InvalidWidth;
static uint16_t m_Damage;
static unsigned m_Effects[16];
static unsigned m_Fires;
static unsigned m_SpecialFires;
static BULLET_TEMPLATE m_Fired[4];
static unsigned m_Gathers;
static uint8_t m_Zap;
static uint32_t m_Score;
static unsigned m_Points;
static unsigned m_Items[8];
static int16_t m_Shake;
static uint16_t m_SparkCount;
static int16_t m_SparkRadius;
static int16_t m_Hp;
static int16_t m_MaxHp;
static unsigned m_HudCalls;
static BOSS_INPUT m_Input;
static MATH16_VECTOR m_Homing;
static bool m_PlayerHit;

void Audio_PlayEffect(const AUDIO_EFFECT id)
{
    m_Effects[id]++;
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
}

void BulletPool_Add(
    MATH16_VECTOR player, const bool special, bool fixed_speed,
    bool *player_hit)
{
    m_Fired[m_Fires++ % 4] = m_Bullets.template;
    m_SpecialFires += special;
}

void BulletPool_SetSpecialAngle(const uint8_t value)
{
    m_Bullets.special_angle = value;
}

void BulletPool_SetSpecialControl(const uint8_t value)
{
    m_Bullets.special_control = value;
}

void BulletPool_SetClearTime(const uint8_t frames)
{
    m_Bullets.clear_time = frames;
}

void BulletPool_SetGatherTemplate(const GATHER_TEMPLATE *const value)
{
    m_Bullets.gather_template = *value;
}

void BulletPool_AddGatherStack(
    const uint16_t frame, const uint8_t color0, const uint8_t color2)
{
    m_Gathers++;
}

void BulletPool_SetZap(const uint8_t value)
{
    m_Zap = value;
}

void Hud_UpdateHp(const int16_t current, const int16_t maximum)
{
    m_Hp = current;
    m_MaxHp = maximum;
    m_HudCalls++;
}

void ItemPool_Add(MATH16_VECTOR position, const ITEM_KIND kind)
{
    m_Items[kind]++;
}

uint16_t ShotPool_Hit(
    MATH16_VECTOR center, MATH16_VECTOR radius, bool against_boss,
    const SHOT_BOMB *bomb, uint16_t frame)
{
    return m_Damage;
}

void Score_Add(const uint32_t points)
{
    m_Score += points;
}

void PointNumberPool_Add(MATH16_VECTOR center, uint16_t points, bool yellow)
{
    m_Points++;
}

void SparkPool_AddCircle(
    MATH16_VECTOR center, const int16_t radius, const uint16_t count)
{
    m_SparkRadius = radius;
    m_SparkCount = count;
}

void EffectPool_StartShake(const int16_t frames)
{
    m_Shake = frames;
}

static void M_Draw(
    const uint16_t image, const int16_t left, const int16_t top,
    const bool white)
{
    m_Draws[m_DrawCount++ % 32] = (DRAW) { image, left, top, white };
}

void Draw_PackedPattern(
    const BFNT_PATTERN_BANK *bank, const uint16_t image, const int16_t left,
    const int16_t top, bool roll)
{
    M_Draw(image, left, top, false);
}

void Draw_PackedPatternMask(
    const BFNT_PATTERN_BANK *bank, const uint16_t image, const int16_t left,
    const int16_t top, uint8_t plane, uint8_t color, bool roll)
{
    M_Draw(image, left, top, true);
}

static void M_Begin(void)
{
    memset(&m_Background, 0, sizeof(m_Background));
    memset(&m_Bullets, 0, sizeof(m_Bullets));
    m_DrawCount = 0;
    m_Invalidations = 0;
    m_Damage = 0;
    memset(m_Effects, 0, sizeof(m_Effects));
    m_Fires = 0;
    m_SpecialFires = 0;
    m_Gathers = 0;
    m_Zap = 0;
    m_Score = 0;
    m_Points = 0;
    memset(m_Items, 0, sizeof(m_Items));
    m_Shake = 0;
    m_SparkCount = 0;
    m_HudCalls = 0;
    memset(&m_Input, 0, sizeof(m_Input));
    m_Input.player = (MATH16_VECTOR) { 3072, 5000 };
    for (int i = 0; i < 256; i++) {
        m_Patterns[i] = (BFNT_PATTERN_IMAGE) { &m_Bank, (uint16_t)i };
    }
    Random_Reset();
    Midboss_Begin();
}

static void M_Update(const unsigned count)
{
    for (unsigned i = 0; i < count; i++) {
        CHECK(IS_OK(Midboss_Update(&m_Input, &m_Homing, &m_PlayerHit)));
        m_Input.frame++;
    }
}

// Runs Stage 1 to its orbit phase.
static void M_StartOrbit(void)
{
    Midboss_StartStage(STAGE_ONE);
    Midboss_Activate(2500);
    M_Update(256 + 64 + 64);
}

TEST(stage_1_starts_at_its_frame_with_its_setup)
{
    M_Begin();
    Midboss_StartStage(STAGE_ONE);
    Midboss_Activate(2499);
    CHECK(!g_Midboss->active);
    M_Update(1);
    CHECK_EQ_INT(m_HudCalls, 0);
    Midboss_Activate(2500);
    CHECK(g_Midboss->active);
    M_Update(1);
    CHECK_EQ_INT(m_Hp, 1000);
    CHECK_EQ_INT(m_MaxHp, 1000);
    CHECK_EQ_INT(m_Homing.x, 3072);
    CHECK_EQ_INT(m_Homing.y, 1536);
    CHECK(IS_OK(Midboss_Draw(m_Patterns, 5, false)));
    CHECK_EQ_INT(m_DrawCount, 1);
    CHECK_EQ_INT(m_Draws[0].pattern, 201);
    CHECK_EQ_INT(m_Draws[0].left, 208);
    CHECK_EQ_INT(m_Draws[0].top, 96);
    Midboss_End();
}

TEST(stage_1_fills_256_frames_then_approaches_twice_for_64)
{
    M_Begin();
    Midboss_StartStage(STAGE_ONE);
    Midboss_Activate(2500);
    M_Update(255);
    m_Damage = 50;
    M_Update(1);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_INVINCIBLE_HIT], 0);
    M_Update(63);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_INVINCIBLE_HIT], 63);
    CHECK_EQ_INT(m_Hp, 1000);
    m_Damage = 0;
    M_Update(1 + 64);
    m_DrawCount = 0;
    CHECK(IS_OK(Midboss_Draw(m_Patterns, 0, false)));
    CHECK_EQ_INT(m_DrawCount, 2);
    CHECK_EQ_INT(m_Draws[0].pattern, 204);
    CHECK_EQ_INT(m_Draws[1].pattern, 212);
    CHECK_EQ_INT(m_Fires, 0);
    Midboss_End();
}

TEST(stage_1_puts_nothing_for_the_patterns_only_later_stages_register)
{
    M_Begin();
    Midboss_StartStage(STAGE_ONE);
    Midboss_Activate(2500);
    M_Update(256 + 64 + 64);
    for (size_t i = 208; i < 216; i++) {
        m_Patterns[i] = (BFNT_PATTERN_IMAGE) {};
    }
    m_DrawCount = 0;
    CHECK(IS_OK(Midboss_Draw(m_Patterns, 0, false)));
    CHECK_EQ_INT(m_DrawCount, 1);
    CHECK_EQ_INT(m_Draws[0].pattern, 204);
    Midboss_End();
}

TEST(stage_1_orbit_fires_every_16_frames_from_angle_0xe0)
{
    M_Begin();
    M_StartOrbit();
    M_Update(15);
    CHECK_EQ_INT(m_Fires, 0);
    M_Update(1);
    CHECK_EQ_INT(m_Fires, 2);
    CHECK_EQ_INT(m_SpecialFires, 1);
    CHECK_EQ_INT(m_Fired[0].angle, 0xe0);
    CHECK_EQ_INT(m_Fired[0].group, BULLET_SPREAD);
    CHECK_EQ_INT(m_Fired[0].spread, 4);
    CHECK_EQ_INT(m_Fired[0].spread_delta, 2);
    CHECK_EQ_INT(m_Fired[0].speed, 32);
    CHECK_EQ_INT(m_Fired[0].special_motion, BULLET_EXACT_LINEAR);
    CHECK_EQ_INT(m_Fired[1].pattern, 44);
    CHECK_EQ_INT(m_Fired[1].spawn_type, BULLET_CLOUD_FORWARDS);
    CHECK_EQ_INT(m_Fired[1].speed, 24);
    M_Update(16);
    CHECK_EQ_INT(m_Fired[2].angle, 0xf4);
    Midboss_End();
}

TEST(stage_1_keeps_the_low_byte_of_damage_and_widens_its_orbit)
{
    M_Begin();
    M_StartOrbit();
    m_Damage = 300;
    M_Update(1);
    CHECK_EQ_INT(m_Hp, 956);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_HIT], 1);
    m_DrawCount = 0;
    CHECK(IS_OK(Midboss_Draw(m_Patterns, 0, false)));
    CHECK(m_Draws[1].white);
    m_DrawCount = 0;
    CHECK(IS_OK(Midboss_Draw(m_Patterns, 0, false)));
    CHECK(!m_Draws[1].white);
    // A radius of 44 * 1024 / 1000 = 45 at angle 0.
    CHECK_EQ_INT(m_Homing.x, 3072 + 45);
    Midboss_End();
}

TEST(stage_1_falls_with_bonus_item_and_explosion)
{
    M_Begin();
    M_StartOrbit();
    m_Damage = 250;
    M_Update(4);
    CHECK_EQ_INT(m_Hp, 0);
    CHECK_EQ_INT(m_Zap, 1);
    CHECK_EQ_INT(m_Score, 6400);
    CHECK_EQ_INT(m_Points, 5);
    CHECK_EQ_INT(m_Items[ITEM_BIG_POWER], 1);
    CHECK_EQ_INT(m_SparkRadius, 128);
    CHECK_EQ_INT(m_SparkCount, 48);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_PHASE_END], 1);
    CHECK(g_Midboss->active);
    M_Update(1);
    CHECK_EQ_INT(m_Shake, 10);
    CHECK(!g_Midboss->active);
    m_DrawCount = 0;
    CHECK(IS_OK(Midboss_Draw(m_Patterns, 0, false)));
    CHECK_EQ_INT(m_DrawCount, 16);
    CHECK_EQ_INT(m_Draws[0].pattern, 4);
    Midboss_Invalidate();
    CHECK_EQ_INT(m_InvalidWidth, 128);
    // A kill sprite every 16 frames, from 4 to 12.
    M_Update(127);
    m_HudCalls = 0;
    M_Update(1);
    CHECK_EQ_INT(m_HudCalls, 1);
    m_HudCalls = 0;
    M_Update(1);
    CHECK_EQ_INT(m_HudCalls, 0);
    Midboss_End();
}

TEST(stage_1_times_out_after_1500_frames_without_bonus)
{
    M_Begin();
    M_StartOrbit();
    M_Update(1499);
    CHECK_EQ_INT(m_SparkCount, 0);
    M_Update(1);
    CHECK_EQ_INT(m_SparkCount, 48);
    CHECK_EQ_INT(m_Score, 0);
    CHECK_EQ_INT(m_Zap, 0);
    CHECK_EQ_INT(m_Items[ITEM_BIG_POWER], 0);
    Midboss_End();
}

TEST(stage_6_turns_active_at_30000_without_a_fight)
{
    M_Begin();
    Midboss_StartStage(STAGE_SIX);
    Midboss_Activate(30000);
    CHECK(g_Midboss->active);
    M_Update(1);
    Midboss_Invalidate();
    CHECK(IS_OK(Midboss_Draw(m_Patterns, 0, false)));
    CHECK_EQ_INT(m_HudCalls, 0);
    CHECK_EQ_INT(m_Invalidations, 0);
    CHECK_EQ_INT(m_DrawCount, 0);
    Midboss_End();
}

TEST(stage_2_descends_256_frames_without_damage)
{
    M_Begin();
    Midboss_StartStage(STAGE_TWO);
    Midboss_Activate(2750);
    m_Damage = 100;
    M_Update(256);
    CHECK_EQ_INT(m_Hp, 1400);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_INVINCIBLE_HIT], 256);
    CHECK_EQ_INT(m_Homing.y, -512 + 256 * 8);
    m_DrawCount = 0;
    CHECK(IS_OK(Midboss_Draw(m_Patterns, 13, false)));
    CHECK_EQ_INT(m_Draws[0].pattern, 205);
    CHECK_EQ_INT(m_Draws[0].top, 96 - 16);
    m_Damage = 0;
    M_Update(16);
    CHECK_EQ_INT(m_Fires, 2);
    CHECK_EQ_INT(m_Fired[0].pattern, 48);
    CHECK_EQ_INT(m_Fired[0].group, BULLET_STACK);
    CHECK_EQ_INT(m_Fired[1].group, BULLET_RANDOM_SPEED);
    CHECK_EQ_INT(m_Fired[1].spread, 3);
    Midboss_End();
}

TEST(stage_2_heads_for_192_64_at_a_sixteenth_pixel_below_400_hp)
{
    M_Begin();
    Midboss_StartStage(STAGE_TWO);
    Midboss_Activate(2750);
    M_Update(256);
    m_Damage = 250;
    M_Update(4);
    CHECK_EQ_INT(m_Hp, 400);
    CHECK_EQ_INT(m_Score, 6400);
    CHECK_EQ_INT(m_Bullets.clear_time, 20);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_VOLLEY], 1);
    CHECK_EQ_INT(m_SparkRadius, 64);
    m_DrawCount = 0;
    CHECK(IS_OK(Midboss_Draw(m_Patterns, 7, false)));
    CHECK_EQ_INT(m_Draws[0].pattern, 209);
    m_Damage = 0;
    const MATH16_VECTOR before = m_Homing;
    M_Update(16);
    CHECK(abs(m_Homing.x - before.x) <= 16);
    CHECK(abs(m_Homing.y - before.y) <= 16);
    CHECK_EQ_INT(m_Fired[(m_Fires - 1) % 4].stack_delta, 15);
    m_Damage = 200;
    M_Update(2);
    CHECK_EQ_INT(m_Zap, 1);
    CHECK_EQ_INT(m_Score, 6400 + 15 * 1280);
    CHECK_EQ_INT(m_Items[ITEM_BOMB], 1);
    Midboss_End();
}

// Runs Stage 3 to the first frame of its first pattern.
static void M_StartStage3(void)
{
    Midboss_StartStage(STAGE_THREE);
    Midboss_Activate(5750);
    M_Update(192);
}

TEST(stage_3_charges_fires_three_volleys_and_dives_above_the_player)
{
    M_Begin();
    M_StartStage3();
    const int16_t top = m_Homing.y;
    M_Update(31);
    CHECK_EQ_INT(m_Gathers, 31);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_GATHER], 1);
    M_Update(1);
    CHECK_EQ_INT(m_Fires, 1);
    CHECK_EQ_INT(m_Fired[0].group, BULLET_SPREAD_STACK);
    CHECK_EQ_INT(m_Fired[0].spread, 3);
    CHECK_EQ_INT(m_Fired[0].angle, 64);
    CHECK_EQ_INT(m_Homing.y, top - 64);
    M_Update(32);
    CHECK_EQ_INT(m_Fires, 3);
    CHECK_EQ_INT(m_Fired[2].spread, 7);
    CHECK_EQ_INT(m_Homing.y, top - 192);
    m_Input.player.x = 5500;
    m_Damage = 30;
    M_Update(32);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_HIT], 31);
    M_Update(32);
    CHECK_EQ_INT(m_Homing.x, 5120);
    CHECK_EQ_INT(m_Homing.y, top);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_HIT], 31);
    Midboss_End();
}

TEST(stage_3_aimed_stacks_take_their_spread_from_the_rank)
{
    M_Begin();
    m_Input.rank = 2;
    M_StartStage3();
    M_Update(192 + 48);
    CHECK_EQ_INT(m_Fires, 5);
    const BULLET_TEMPLATE *const fired = &m_Fired[0];
    CHECK_EQ_INT(fired->group, BULLET_SPREAD_STACK_AIMED);
    CHECK_EQ_INT(fired->spread, 3);
    CHECK_EQ_INT(fired->spread_delta, 3);
    CHECK_EQ_INT(fired->stack, 8);
    Midboss_End();
}

TEST(stage_3_explodes_without_bonus_after_twelve_patterns)
{
    M_Begin();
    M_StartStage3();
    M_Update(12 * 192 - 1);
    CHECK_EQ_INT(m_SparkCount, 0);
    M_Update(1);
    CHECK_EQ_INT(m_SparkCount, 48);
    CHECK_EQ_INT(m_Score, 0);
    CHECK_EQ_INT(m_Items[ITEM_LIFE], 0);
    Midboss_End();
}

// Runs Stage 4 through its entrance.
static void M_StartStage4(void)
{
    Midboss_StartStage(STAGE_FOUR);
    Midboss_Activate(3900);
    M_Update(192);
}

TEST(stage_4_descends_192_frames_testing_shots_only_for_sound)
{
    M_Begin();
    m_Damage = 50;
    M_StartStage4();
    CHECK_EQ_INT(m_Hp, 1100);
    CHECK_EQ_INT(m_MaxHp, 1100);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_INVINCIBLE_HIT], 192);
    CHECK_EQ_INT(m_Homing.x, 3072);
    CHECK_EQ_INT(m_Homing.y, 1024);
    CHECK(IS_OK(Midboss_Draw(m_Patterns, 4, false)));
    CHECK_EQ_INT(m_Draws[0].pattern, 209);
    CHECK_EQ_INT(m_Draws[0].left, 192);
    CHECK_EQ_INT(m_Draws[0].top, 48);
    CHECK(!m_Draws[0].white);
    Midboss_End();
}

TEST(stage_4_charges_at_16_and_fires_random_clouds_from_48_to_80)
{
    M_Begin();
    M_StartStage4();
    M_Update(16);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_GATHER], 1);
    CHECK_EQ_INT(m_Bullets.template.group, BULLET_RANDOM_SPEED);
    CHECK_EQ_INT(m_Bullets.template.spread, 7);
    CHECK(IS_OK(Midboss_Draw(m_Patterns, 0, false)));
    CHECK_EQ_INT(m_Draws[0].pattern, 212);
    M_Update(31);
    CHECK_EQ_INT(m_Fires, 0);
    M_Update(1);
    CHECK_EQ_INT(m_Fires, 4);
    CHECK_EQ_INT(m_Fired[0].pattern, 0);
    CHECK_EQ_INT(m_Fired[0].speed, 8);
    CHECK_EQ_INT(m_Fired[1].pattern, 116);
    CHECK_EQ_INT(m_Fired[3].speed, 56);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_VOLLEY], 1);
    M_Update(32);
    CHECK_EQ_INT(m_Fires, 20);
    Midboss_End();
}

TEST(stage_4_vanishes_untouchable_and_white_then_fires_spiral_rings)
{
    M_Begin();
    M_StartStage4();
    M_Update(96 + 16);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_BOMB], 1);
    m_Damage = 30;
    M_Update(63);
    CHECK_EQ_INT(m_Hp, 1100);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_HIT], 0);
    m_DrawCount = 0;
    CHECK(IS_OK(Midboss_Draw(m_Patterns, 0, false)));
    CHECK(m_Draws[0].white);
    m_Damage = 0;
    M_Update(1);
    CHECK(m_Homing.x >= 1024 && m_Homing.x < 5120);
    CHECK(m_Homing.y >= 1024 && m_Homing.y < 1536);
    m_DrawCount = 0;
    CHECK(IS_OK(Midboss_Draw(m_Patterns, 0, false)));
    CHECK(!m_Draws[0].white);
    M_Update(48);
    CHECK_EQ_INT(m_Fired[0].group, BULLET_RING);
    CHECK_EQ_INT(m_Fired[0].pattern, 84);
    CHECK_EQ_INT(m_Fired[0].speed, 56);
    CHECK_EQ_INT(m_Fired[0].spawn_type, BULLET_CLOUD_FORWARDS);
    M_Update(4);
    CHECK_EQ_INT(m_Fired[1].speed, 40);
    CHECK_EQ_INT(m_Fired[1].spawn_type, BULLET_NORMAL);
    CHECK_EQ_INT(m_Fired[1].angle, (uint8_t)(m_Fired[0].angle + 4));
    Midboss_End();
}

TEST(stage_4_falls_with_bonus_and_bomb)
{
    M_Begin();
    M_StartStage4();
    m_Damage = 110;
    M_Update(10);
    CHECK_EQ_INT(m_Score, 15 * 1280);
    CHECK_EQ_INT(m_Points, 15);
    CHECK_EQ_INT(m_Items[ITEM_BOMB], 1);
    CHECK_EQ_INT(m_Zap, 1);
    CHECK_EQ_INT(m_SparkRadius, 128);
    CHECK_EQ_INT(m_SparkCount, 48);
    Midboss_End();
}

TEST(stage_4_explodes_without_bonus_after_sixteen_patterns)
{
    M_Begin();
    M_StartStage4();
    // Sixteen patterns of 96 frames, each followed by an 80-frame vanish.
    M_Update(16 * 176 - 1);
    CHECK_EQ_INT(m_SparkCount, 0);
    M_Update(1);
    CHECK_EQ_INT(m_SparkCount, 48);
    CHECK_EQ_INT(m_Score, 0);
    CHECK_EQ_INT(m_Items[ITEM_BOMB], 0);
    Midboss_End();
}

TEST(stage_5_charges_aimed_then_fires_blue_spreads_and_dashes_left)
{
    M_Begin();
    Midboss_StartStage(STAGE_FIVE);
    Midboss_Activate(4800);
    M_Update(192);
    const int16_t left = m_Homing.x;
    M_Update(31);
    CHECK_EQ_INT(m_Gathers, 31);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_GATHER], 1);
    CHECK_EQ_INT(m_Fires, 0);
    m_DrawCount = 0;
    CHECK(IS_OK(Midboss_Draw(m_Patterns, 0, false)));
    CHECK_EQ_INT(m_Draws[0].pattern, 215);
    M_Update(1);
    CHECK_EQ_INT(m_Fires, 1);
    CHECK_EQ_INT(m_Fired[0].angle, 64);
    CHECK_EQ_INT(m_Fired[0].pattern, 116);
    CHECK_EQ_INT(m_Fired[0].spread, 13);
    CHECK_EQ_INT(m_Fired[0].speed, 88);
    M_Update(64);
    CHECK_EQ_INT(m_Fires, 17);
    M_Update(32);
    CHECK_EQ_INT(m_Homing.x, left - 1024);
    M_Update(32 + 4);
    CHECK_EQ_INT(m_Fired[(m_Fires - 1) % 4].pattern, 68);
    CHECK_EQ_INT(m_Fired[(m_Fires - 1) % 4].group, BULLET_RING);
    Midboss_End();
}

TEST(stage_5_falls_with_bonus_and_life)
{
    M_Begin();
    Midboss_StartStage(STAGE_FIVE);
    Midboss_Activate(4800);
    M_Update(192);
    m_Damage = 155;
    M_Update(10);
    CHECK_EQ_INT(m_Score, 30 * 1280);
    CHECK_EQ_INT(m_Items[ITEM_LIFE], 1);
    CHECK_EQ_INT(m_Zap, 1);
    Midboss_End();
}

TEST(stage_5_explodes_without_bonus_after_sixteen_patterns)
{
    M_Begin();
    Midboss_StartStage(STAGE_FIVE);
    Midboss_Activate(4800);
    M_Update(192);
    // Six blue spreads and five green rings of 96 frames, five aimed
    // stacks of 64 and sixteen dashes of 32.
    M_Update(1887);
    CHECK_EQ_INT(m_SparkCount, 0);
    M_Update(1);
    CHECK_EQ_INT(m_SparkCount, 48);
    CHECK_EQ_INT(m_Score, 0);
    Midboss_End();
}

// Runs the Extra midboss through its entrance.
static void M_StartExtra(void)
{
    Midboss_StartStage(STAGE_EXTRA);
    Midboss_Activate(5800);
    M_Update(112);
}

TEST(extra_dashes_in_from_its_second_frame_without_the_dash_sound)
{
    M_Begin();
    Midboss_StartStage(STAGE_EXTRA);
    Midboss_Activate(5800);
    m_Damage = 50;
    M_Update(29);
    CHECK_EQ_INT(m_Homing.x, 3072);
    CHECK_EQ_INT(m_Homing.y, 730);
    CHECK_EQ_INT(m_Hp, 3000);
    CHECK_EQ_INT(m_MaxHp, 3000);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_GATHER], 0);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_INVINCIBLE_HIT], 29);
    CHECK(IS_OK(Midboss_Draw(m_Patterns, 0, false)));
    CHECK_EQ_INT(m_Draws[0].pattern, 222);
    CHECK_EQ_INT(m_Draws[0].left, 192);
    CHECK_EQ_INT(m_Draws[0].top, 29);
    m_Damage = 0;
    M_Update(112 - 29 + 63);
    m_DrawCount = 0;
    CHECK(IS_OK(Midboss_Draw(m_Patterns, 0, false)));
    CHECK_EQ_INT(m_Draws[0].pattern, 221);
    M_Update(1);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_GATHER], 1);
    CHECK_EQ_INT(m_Homing.x, 3072 + 64);
    CHECK_EQ_INT(m_Homing.y, 730);
    Midboss_End();
}

TEST(extra_turns_rings_then_fires_clouds_only_on_page_1)
{
    M_Begin();
    M_StartExtra();
    M_Update(93);
    CHECK_EQ_INT(m_Fires, 0);
    M_Update(1);
    CHECK_EQ_INT(m_Fires, 1);
    CHECK_EQ_INT(m_SpecialFires, 1);
    CHECK_EQ_INT(m_Fired[0].group, BULLET_RING);
    CHECK_EQ_INT(m_Fired[0].spread, 18);
    CHECK_EQ_INT(m_Fired[0].pattern, 47);
    CHECK_EQ_INT(m_Fired[0].special_motion, BULLET_ACCELERATE);
    CHECK_EQ_INT(m_Bullets.special_control, 2);
    M_Update(1);
    const uint8_t turn = (uint8_t)(m_Fired[1].angle - m_Fired[0].angle);
    CHECK(turn == 1 || turn == 255);
    M_Update(19);
    CHECK_EQ_INT(m_Fires, 21);
    M_Update(14 + 94);
    CHECK_EQ_INT(m_Fires, 21);
    m_Input.page = 1;
    M_Update(1);
    CHECK_EQ_INT(m_Fires, 22);
    CHECK_EQ_INT(m_SpecialFires, 21);
    CHECK_EQ_INT(m_Fired[1].group, BULLET_RANDOM_SPEED);
    CHECK_EQ_INT(m_Fired[1].spread, 12);
    Midboss_End();
}

TEST(extra_below_1000_hp_pays_10_units_and_fires_turning_spreads)
{
    M_Begin();
    M_StartExtra();
    m_Damage = 200;
    M_Update(11);
    m_Damage = 0;
    M_Update(127 - 11);
    CHECK_EQ_INT(m_Score, 0);
    M_Update(1);
    CHECK_EQ_INT(m_Score, 10 * 1280);
    CHECK_EQ_INT(m_Points, 10);
    CHECK_EQ_INT(m_Bullets.clear_time, 20);
    M_Update(96);
    CHECK_EQ_INT(m_Fires, 23);
    CHECK_EQ_INT(m_Fired[1].group, BULLET_SPREAD_STACK);
    CHECK_EQ_INT(m_Fired[1].special_motion, BULLET_TURN);
    CHECK_EQ_INT(m_Fired[1].angle, 0x80);
    CHECK_EQ_INT(m_Fired[2].angle, 0);
    CHECK_EQ_INT(m_Bullets.special_angle, 0x38);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_PATTERN_FIRE], 1);
    Midboss_End();
}

TEST(extra_falls_with_bonus_and_life)
{
    M_Begin();
    M_StartExtra();
    m_Damage = 255;
    M_Update(12);
    CHECK_EQ_INT(m_Score, 30 * 1280);
    CHECK_EQ_INT(m_Items[ITEM_LIFE], 1);
    CHECK_EQ_INT(m_Zap, 1);
    CHECK_EQ_INT(m_SparkCount, 48);
    Midboss_End();
}

TEST(extra_explodes_without_bonus_after_twenty_dashes)
{
    M_Begin();
    M_StartExtra();
    M_Update(20 * 128 - 1);
    CHECK_EQ_INT(m_SparkCount, 0);
    M_Update(1);
    CHECK_EQ_INT(m_SparkCount, 48);
    CHECK_EQ_INT(m_Score, 0);
    CHECK_EQ_INT(m_Items[ITEM_LIFE], 0);
    Midboss_End();
}
