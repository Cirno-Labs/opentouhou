#include "tests/test.h"
#include "th05/audio.h"
#include "th05/background.h"
#include "th05/bomb.h"
#include "th05/boss.h"
#include "th05/bullet_pool.h"
#include "th05/display/draw.h"
#include "th05/effect_pool.h"
#include "th05/hud.h"
#include "th05/item_pool.h"
#include "th05/laser_pool.h"
#include "th05/performance.h"
#include "th05/point_number_pool.h"
#include "th05/score.h"

#include "pc98/zun/random.h"

#include <stdlib.h>

// Expected values come from the reconstruction's sara.cpp, generic.cpp,
// movement.cpp and explosion_spawn.cpp, and for Alice from her update,
// beam, puppet and pattern sources, and for Mai and Yuki from
// mai_yuki/update.cpp and its pattern sources.

static BULLET_POOL m_Bullets;

const BULLET_POOL *const g_BulletPool = &m_Bullets;

static LASER_POOL m_Lasers;

const LASER_POOL *const g_LaserPool = &m_Lasers;

static SHOT_POWER m_Power;

const SHOT_POWER *const g_ShotPower = &m_Power;

static TRANSITION m_Transition;

const TRANSITION *const g_Transition = &m_Transition;

static BOSS_ASSETS m_Assets;
static BOSS_INPUT m_Input;
static MATH16_VECTOR m_Homing;
static bool m_PlayerHit;
static uint8_t m_Slowdown;
static uint16_t m_Damage;
static unsigned m_Effects[16];
static unsigned m_Fires;
static unsigned m_Items;
static unsigned m_Points;
static uint16_t m_PointValue;
static unsigned m_Clears;
static uint8_t m_Zap;
static uint32_t m_Score;
static int16_t m_Hp;
static BULLET_TEMPLATE m_Fired[64];
static bool m_FiredSpecial[64];
static uint8_t m_LaserAngles[32];
static unsigned m_LaserCount;
static uint8_t m_SpecialAngle;
static uint8_t m_SpecialControl;
static unsigned m_TilesDrawn;
static unsigned m_BackdropsDrawn;
static int m_MaskColor;
static int m_RowsColor;
static int m_RowsTop;
static unsigned m_RowsCount;
static uint16_t m_PuppetDamage;
static unsigned m_PuppetHits;
static MATH16_VECTOR m_PuppetCenters[2];
static unsigned m_Reflects;
static MATH16_VECTOR m_ReflectCenter;
static MATH16_VECTOR m_ReflectRadius;
static MATH16_VECTOR m_StrayNode;
static unsigned m_Curves;
static CURVE_BULLET_SLOTS *m_CurveSlots;

void Audio_PlayEffect(const AUDIO_EFFECT id)
{
    m_Effects[id]++;
}

void Background_InvalidateMask(const TRANSITION_MASKS *masks, uint8_t cel)
{
}

void Background_DrawInvalidated(void)
{
}

void Background_DrawAll(void)
{
    m_TilesDrawn++;
}

void Background_SetMaskColor(const uint8_t color)
{
    m_MaskColor = color;
}

void Background_DrawMask(const TRANSITION_MASKS *masks, const uint8_t cel)
{
}

void BulletPool_SetSpecialAngle(const uint8_t value)
{
    m_SpecialAngle = value;
}

void BulletPool_SetSpecialControl(const uint8_t value)
{
    m_SpecialControl = value;
}

void BulletPool_SetTemplate(const BULLET_TEMPLATE *const value)
{
    m_Bullets.template = *value;
}

void BulletPool_SetGatherTemplate(const GATHER_TEMPLATE *const value)
{
    m_Bullets.gather_template = *value;
}

void BulletPool_TuneTemplate(void)
{
}

void BulletPool_Add(
    MATH16_VECTOR player, bool special, bool fixed_speed, bool *player_hit)
{
    if (m_Fires < 64) {
        m_Fired[m_Fires] = m_Bullets.template;
        m_FiredSpecial[m_Fires] = special;
    }
    m_Fires++;
}

void BulletPool_Clear(void)
{
    m_Clears++;
}

void BulletPool_SetZap(const uint8_t value)
{
    m_Zap = value;
}

void BulletPool_AddGatherOnly(void)
{
}

void BulletPool_AddGatherStack(uint16_t frame, uint8_t color0, uint8_t color2)
{
}

void Draw_OpaqueSprite(
    const SPRITE_BANK *bank, uint16_t image, int16_t left, int16_t top)
{
    m_BackdropsDrawn++;
}

void Draw_PackedTinyPattern(
    const BFNT_PATTERN_BANK *bank, uint16_t image, int16_t left, int16_t top,
    uint8_t extent)
{
}

void Draw_PackedPattern(
    const BFNT_PATTERN_BANK *bank, uint16_t image, int16_t left, int16_t top,
    bool roll)
{
}

void Draw_PackedPatternMask(
    const BFNT_PATTERN_BANK *bank, uint16_t image, int16_t left, int16_t top,
    uint8_t plane, uint8_t color, bool roll)
{
}

void Draw_PackedLargePattern(
    const BFNT_PATTERN_BANK *bank, uint16_t image, int16_t left, int16_t top)
{
}

void Draw_BoxFill(
    const CLIP *clip, int16_t left, int16_t top, int16_t right, int16_t bottom,
    uint8_t color)
{
}

void Draw_BackdropRows(int16_t top, uint16_t count, uint8_t color)
{
    m_RowsColor = color;
    m_RowsTop = top;
    m_RowsCount = count;
}

void Draw_Circle(
    const CLIP *clip, MATH16_VECTOR center, uint16_t radius, uint8_t color)
{
}

void Draw_CircleFill(MATH16_VECTOR center, uint16_t radius, uint8_t color)
{
}

void EffectPool_AddCircle(MATH16_VECTOR center, bool growing)
{
}

void EffectPool_SetShakeOffset(MATH16_VECTOR offset)
{
}

void ItemPool_Add(const MATH16_VECTOR position, const ITEM_KIND kind)
{
    m_Items++;
}

void PointNumberPool_Add(MATH16_VECTOR center, uint16_t points, bool yellow)
{
    m_Points++;
    m_PointValue = points;
}

void Score_Add(const uint32_t points)
{
    m_Score += points;
}

uint16_t ShotPool_Hit(
    MATH16_VECTOR center, MATH16_VECTOR radius, bool against_boss,
    const SHOT_BOMB *bomb, uint16_t frame)
{
    if (!against_boss) {
        CHECK_EQ_INT(radius.x, 320);
        CHECK_EQ_INT(radius.y, 320);
        m_PuppetCenters[m_PuppetHits % 2] = center;
        m_PuppetHits++;
        return m_PuppetDamage;
    }
    CHECK_EQ_INT(radius.x, 384);
    CHECK_EQ_INT(radius.y, 384);
    return m_Damage;
}

uint16_t ShotPool_HitReflect(
    MATH16_VECTOR center, MATH16_VECTOR radius, MATH16_VECTOR player,
    uint16_t frame, bool *player_hit)
{
    m_Reflects++;
    m_ReflectCenter = center;
    m_ReflectRadius = radius;
    return 0;
}

void Hud_UpdateHp(const int16_t current, int16_t maximum)
{
    m_Hp = current;
}

void LaserPool_SetTemplate(const LASER_TEMPLATE *const value)
{
    m_Lasers.template = *value;
}

void LaserPool_Add(void)
{
    if (m_LaserCount < 32) {
        m_LaserAngles[m_LaserCount] = m_Lasers.template.angle;
    }
    m_LaserCount++;
}

void LaserPool_AddManual(const uint8_t slot)
{
    m_Lasers.slots[slot].state = LASER_WAIT_TO_GROW;
    m_Lasers.slots[slot].angle = m_Lasers.template.angle;
    m_Lasers.slots[slot].color = m_Lasers.template.color;
    m_Lasers.slots[slot].grow_width = m_Lasers.template.width;
}

void LaserPool_Grow(const uint8_t slot)
{
    m_Lasers.slots[slot].state = LASER_GROW;
}

void LaserPool_Stop(const uint8_t slot)
{
    m_Lasers.slots[slot].state = LASER_SHRINK;
}

void LaserPool_SetAngle(const uint8_t slot, const uint8_t angle)
{
    m_Lasers.slots[slot].angle = angle;
}

void LaserPool_AddFixed(const uint8_t slot)
{
    LaserPool_AddManual(slot);
}

void LaserPool_SetOrigin(const uint8_t slot, MATH16_VECTOR origin)
{
    m_Lasers.slots[slot].origin = origin;
}

void LaserPool_Rewind(const uint8_t slot)
{
    m_Lasers.slots[slot].state = LASER_SHRINK_AND_WAIT;
}

void Bomb_SetStrayNode(MATH16_VECTOR value)
{
    m_StrayNode = value;
}

uint8_t Performance_TuneSpeed(const uint8_t speed)
{
    return speed;
}

void CurveBullets_Add(CURVE_BULLET_SLOTS *slots)
{
    m_Curves++;
}

void CurveBullets_Update(
    CURVE_BULLET_SLOTS *slots, MATH16_VECTOR player, uint16_t frame,
    bool *player_hit)
{
    m_CurveSlots = slots;
}

void CurveBullets_Draw(const CURVE_BULLET_SLOTS *slots)
{
}

void Transition_BeginDeparture(DEPARTURE_ROUTE route)
{
}

void Transition_ResumeDeparture(void)
{
}

TRANSITION_STEP Transition_UpdateDeparture(void)
{
    return (TRANSITION_STEP) {};
}

static void M_BeginStage(const STAGE stage, const uint8_t rank)
{
    memset(&m_Bullets, 0, sizeof(m_Bullets));
    memset(&m_Lasers, 0, sizeof(m_Lasers));
    memset(m_Effects, 0, sizeof(m_Effects));
    memset(&m_Assets, 0, sizeof(m_Assets));
    m_Assets.stage = stage;
    memset(&m_Input, 0, sizeof(m_Input));
    m_Input.player = (MATH16_VECTOR) { 3072, 5120 };
    m_Input.rank = rank;
    m_Power.power = 1;
    m_PlayerHit = false;
    m_Slowdown = 1;
    m_Damage = 0;
    m_Fires = m_Items = m_Points = m_Clears = m_LaserCount = 0;
    m_TilesDrawn = m_BackdropsDrawn = 0;
    m_MaskColor = m_RowsColor = m_RowsTop = -1;
    m_RowsCount = 0;
    m_PuppetDamage = 0;
    m_PuppetHits = m_Reflects = m_Curves = 0;
    m_CurveSlots = nullptr;
    m_Zap = 0;
    m_Score = 0;
    Random_Init(RANDOM_RING_END_CURSOR);
    Random_Reset();
    Random_Seed(318);
    Random_Fill(RANDOM_FILL_BACKWARD);
    Random_Rewind();
    Boss_Begin();
    Boss_Reset();
    Boss_StartStage(&m_Assets, rank);
    Boss_Activate();
}

static void M_Begin(void)
{
    M_BeginStage(STAGE_ONE, 1);
}

static void M_Run(const unsigned frames)
{
    for (unsigned i = 0; i < frames; i++) {
        BOSS_UPDATE out;
        CHECK(IS_OK(
            Boss_Update(&m_Input, &m_Homing, &m_PlayerHit, &m_Slowdown, &out)));
        m_Input.frame++;
    }
}

TEST(sara_fills_hp_then_enters_after_256_and_32_frames)
{
    M_Begin();
    M_Run(1);
    CHECK_EQ_INT(m_Hp, 4650);
    M_Run(223);
    CHECK_EQ_INT(m_Bullets.gather_template.radius, 320 * 16);
    CHECK_EQ_INT(m_Bullets.gather_template.ring_points, 32);
    CHECK_EQ_INT(m_Bullets.gather_template.color, 8);
    M_Run(31);
    CHECK_EQ_INT(Boss_GetPhase(), BOSS_PHASE_HP_FILL);
    CHECK_EQ_INT(g_Boss->bombing_background, BOSS_BACKGROUND_TILES_ALL);
    M_Run(1);
    CHECK_EQ_INT(Boss_GetPhase(), BOSS_PHASE_ENTRANCE);
    CHECK_EQ_INT(m_Bullets.gather_template.radius, 64 * 16);
    CHECK_EQ_INT(m_Bullets.gather_template.ring_points, 8);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_BOMB], 1);
    CHECK_EQ_INT(g_Boss->bombing_background, BOSS_BACKGROUND_SARA);
    M_Run(31);
    CHECK_EQ_INT(Boss_GetPhase(), BOSS_PHASE_ENTRANCE);
    M_Run(1);
    CHECK_EQ_INT(Boss_GetPhase(), 2);
    Boss_End();
}

TEST(sara_waits_64_frames_then_flies_28_before_her_first_pattern)
{
    M_Begin();
    M_Run(256 + 32);
    M_Run(64 + 27);
    CHECK_EQ_INT(Boss_GetPhase(), 2);
    M_Run(1);
    CHECK_EQ_INT(Boss_GetPhase(), 2);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_GATHER], 0);
    M_Run(1);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_GATHER], 1);
    Boss_End();
}

// Hits at the most damage a frame takes, as the original keeps only its
// low byte, until the phase changes; returns the frames that took.
static unsigned M_HitUntilNextPhase(void)
{
    const uint8_t phase = Boss_GetPhase();
    unsigned frames = 0;
    m_Damage = 255;
    while (Boss_GetPhase() == phase && frames < 100) {
        M_Run(1);
        frames++;
    }
    m_Damage = 0;
    return frames;
}

TEST(sara_falls_to_shots_through_both_waves_with_bonus_and_drops)
{
    M_Begin();
    M_Run(256 + 32);
    m_Damage = 2100;
    M_Run(1);
    CHECK_EQ_INT(m_Hp, 4650 - 52);
    CHECK_EQ_INT(M_HitUntilNextPhase(), 9);
    CHECK_EQ_INT(Boss_GetPhase(), 3);
    CHECK_EQ_INT(m_Hp, 2550);
    CHECK_EQ_INT(m_Score, 5 * 1000);
    CHECK_EQ_INT(m_Points, 5);
    CHECK_EQ_INT(m_PointValue, 1000);
    CHECK_EQ_INT(m_Items, 5);
    CHECK_EQ_INT(m_Clears, 1);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_VOLLEY], 1);
    CHECK_EQ_INT(M_HitUntilNextPhase(), 9);
    CHECK_EQ_INT(Boss_GetPhase(), 4);
    M_Run(32);
    CHECK_EQ_INT(m_Lasers.slots[0].angle, 0xe0);
    CHECK_EQ_INT(m_Lasers.slots[1].angle, 0xa0);
    CHECK_EQ_INT(m_Lasers.slots[1].color, 8);
    CHECK_EQ_INT(m_Lasers.slots[1].grow_width, 8);
    M_Run(1);
    CHECK_EQ_INT(m_Lasers.slots[0].angle, 0xe1);
    CHECK_EQ_INT(m_Lasers.slots[1].angle, 0x9f);
    CHECK_EQ_INT(M_HitUntilNextPhase(), 2);
    CHECK_EQ_INT(Boss_GetPhase(), BOSS_PHASE_EXPLODE_SMALL);
    CHECK_EQ_INT(m_Lasers.slots[0].state, LASER_SHRINK);
    M_Run(31);
    CHECK_EQ_INT(m_Homing.x, -15984);
    M_Run(1);
    CHECK_EQ_INT(Boss_GetPhase(), BOSS_PHASE_EXPLODE_BIG);
    CHECK_EQ_INT(m_Zap, 1);
    CHECK_EQ_INT(m_Score, 20 * 1000);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_PHASE_END], 1);
    Boss_End();
}

TEST(sara_corridor_laser_stops_turning_at_0x4a)
{
    M_Begin();
    M_Run(256 + 32);
    M_HitUntilNextPhase();
    M_HitUntilNextPhase();
    M_Run(400);
    CHECK_EQ_INT(Boss_GetPhase(), 4);
    CHECK_EQ_INT(m_Lasers.slots[1].angle, 0x4a);
    CHECK_EQ_INT(m_Lasers.slots[0].angle, (uint8_t)(0xe0 + 0xa0 - 0x4a));
    M_Run(899);
    CHECK_EQ_INT(Boss_GetPhase(), 4);
    M_Run(1);
    CHECK_EQ_INT(Boss_GetPhase(), BOSS_PHASE_EXPLODE_SMALL);
    M_Run(32);
    CHECK_EQ_INT(m_Zap, 0);
    CHECK_EQ_INT(m_Score, 10 * 1000);
    Boss_End();
}

TEST(timed_out_phase_drops_nothing)
{
    M_Begin();
    BOSS_FIGHT fight = {};
    fight.timed_out = true;
    Boss_NextPhase(&fight, BOSS_EXPLOSION_CIRCLE, 7);
    CHECK_EQ_INT(m_Items, 0);
    CHECK_EQ_INT(m_Clears, 0);
    CHECK_EQ_INT(fight.state.end_hp, 7);
    CHECK_EQ_INT(fight.state.phase, 1);
    Boss_End();
}

TEST(player_touches_boss_within_16_pixels_inclusive)
{
    M_Begin();
    BOSS_FIGHT fight = { .state.current = { 3072, 1024 } };
    fight.hit_radius = (MATH16_VECTOR) { 384, 384 };
    BOSS_INPUT input = { .player = { 3072 + 256, 1024 - 256 } };
    bool hit = false;
    Boss_HitInvincible(&fight, &input, &hit);
    CHECK(hit);
    hit = false;
    input.player.x = 3072 + 257;
    Boss_HitInvincible(&fight, &input, &hit);
    CHECK(!hit);
    Boss_End();
}

TEST(random_flight_from_the_right_picks_four_angles)
{
    M_Begin();
    BOSS_FIGHT fight = { .state.current = { 300 * 16, 64 * 16 } };
    for (int i = 0; i < 64; i++) {
        fight.state.current = (MATH16_VECTOR) { 300 * 16, 64 * 16 };
        Boss_FlyRandom(&fight, 0);
        const uint8_t angle = fight.state.angle;
        CHECK(
            angle == 0x30 || angle == 0x50 || angle == 0x70 || angle == 0x90
            || angle == 0xd0 || angle == 0xb0);
        CHECK_EQ_INT(angle & 0x0f, 0);
    }
    Boss_End();
}

static void M_BeginLouise(const uint8_t rank)
{
    M_BeginStage(STAGE_TWO, rank);
}

// Runs Louise through her HP fill and entrance, and frames more.
static void M_RunLouise(const unsigned frames)
{
    M_Run(128 + 64 + frames);
}

TEST(louise_fills_hp_then_enters_after_128_and_64_frames)
{
    M_BeginLouise(1);
    M_Run(1);
    CHECK_EQ_INT(m_Hp, 4400);
    CHECK_EQ_INT(m_Bullets.gather_template.radius, 64 * 16);
    CHECK_EQ_INT(m_Bullets.gather_template.ring_points, 8);
    CHECK_EQ_INT(m_Bullets.gather_template.angle_delta, 2);
    M_Run(126);
    CHECK_EQ_INT(Boss_GetPhase(), BOSS_PHASE_HP_FILL);
    M_Run(1);
    CHECK_EQ_INT(Boss_GetPhase(), BOSS_PHASE_ENTRANCE);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_BOMB], 1);
    CHECK_EQ_INT(g_Boss->bombing_background, BOSS_BACKGROUND_LOUISE);
    M_Run(63);
    CHECK_EQ_INT(Boss_GetPhase(), BOSS_PHASE_ENTRANCE);
    M_Run(1);
    CHECK_EQ_INT(Boss_GetPhase(), 2);
    Boss_End();
}

TEST(louise_entrance_shows_tiles_then_backdrop_under_black_masks)
{
    M_BeginLouise(1);
    M_Run(128);
    BOSS_TILES tiles = BOSS_TILES_ALL;
    bool palette = false;
    M_Run(31);
    CHECK(IS_OK(Boss_DrawBackground(
        BOSS_BACKGROUND_LOUISE, nullptr, &tiles, &palette)));
    CHECK_EQ_INT(tiles, BOSS_TILES_NONE);
    CHECK_EQ_INT(m_TilesDrawn, 1);
    CHECK_EQ_INT(m_BackdropsDrawn, 0);
    CHECK_EQ_INT(m_MaskColor, 0);
    M_Run(1);
    CHECK(IS_OK(Boss_DrawBackground(
        BOSS_BACKGROUND_LOUISE, nullptr, &tiles, &palette)));
    CHECK_EQ_INT(m_TilesDrawn, 1);
    CHECK_EQ_INT(m_BackdropsDrawn, 1);
    CHECK_EQ_INT(m_RowsColor, 1);
    Boss_End();
}

TEST(louise_blue_spreads_turn_by_7_and_speed_up_by_4)
{
    M_BeginLouise(1);
    M_RunLouise(31);
    CHECK_EQ_INT(m_Fires, 0);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_GATHER], 1);
    M_Run(1);
    CHECK_EQ_INT(m_Fires, 2);
    CHECK_EQ_INT(m_Fired[0].pattern, 44);
    CHECK_EQ_INT(m_Fired[0].group, BULLET_SPREAD);
    CHECK_EQ_INT(m_Fired[0].angle, 0x20);
    CHECK_EQ_INT(m_Fired[0].speed, 0x18);
    CHECK_EQ_INT(m_Fired[0].spread, 5);
    CHECK_EQ_INT(m_Fired[0].spread_delta, 6);
    CHECK_EQ_INT(m_Fired[1].angle, 0xa0);
    M_Run(2);
    CHECK_EQ_INT(m_Fired[2].angle, 0x27);
    CHECK_EQ_INT(m_Fired[3].angle, 0xa7);
    CHECK_EQ_INT(m_Fired[2].speed, 0x1c);
    M_Run(29);
    CHECK_EQ_INT(m_Fires, 32);
    M_Run(1);
    CHECK_EQ_INT(m_Fires, 32);
    Boss_End();
}

TEST(louise_red_stacks_turn_against_the_blue_spreads_without_clouds)
{
    static const uint8_t stacks[4][2] = {
        { 10, 5 },
        { 12, 5 },
        { 12, 6 },
        { 14, 6 },
    };
    for (uint8_t rank = 0; rank < 4; rank++) {
        M_BeginLouise(rank);
        M_RunLouise(64 + 96 + 33);
        m_Fires = 0;
        M_Run(1);
        CHECK_EQ_INT(m_Fires, 1);
        CHECK_EQ_INT(m_Fired[0].spawn_type, BULLET_NORMAL);
        CHECK_EQ_INT(m_Fired[0].pattern, 84);
        CHECK_EQ_INT(m_Fired[0].group, BULLET_STACK);
        CHECK_EQ_INT(m_Fired[0].angle, 0xc0);
        CHECK_EQ_INT(m_Fired[0].speed, 32);
        CHECK_EQ_INT(m_Fired[0].stack, stacks[rank][0]);
        CHECK_EQ_INT(m_Fired[0].stack_delta, stacks[rank][1]);
        M_Run(2);
        CHECK_EQ_INT(m_Fires, 2);
        CHECK_EQ_INT(m_Fired[1].angle, 0xb8);
        Boss_End();
    }
}

TEST(louise_pause_damage_ends_the_fans_on_their_first_frame)
{
    M_BeginLouise(1);
    M_RunLouise(0);
    M_HitUntilNextPhase();
    CHECK_EQ_INT(Boss_GetPhase(), 3);
    CHECK_EQ_INT(m_Hp, 3000);
    CHECK_EQ_INT(m_Score, 10 * 1000);
    m_Damage = 20;
    M_Run(64);
    CHECK_EQ_INT(Boss_GetPhase(), 4);
    CHECK_EQ_INT(m_Hp, 3000 - 64 * 20);
    m_Damage = 0;
    M_Run(1);
    CHECK_EQ_INT(Boss_GetPhase(), 5);
    CHECK_EQ_INT(m_Hp, 1900);
    CHECK_EQ_INT(m_Score, 20 * 1000);
    Boss_End();
}

TEST(louise_mirrored_fans_fire_32_pellets_every_32_frames)
{
    M_BeginLouise(1);
    M_RunLouise(0);
    M_HitUntilNextPhase();
    M_Run(64 + 31);
    m_Fires = 0;
    M_Run(1);
    CHECK_EQ_INT(m_Fires, 32);
    CHECK_EQ_INT(m_Fired[0].spawn_type, BULLET_CLOUD_BACKWARDS);
    CHECK_EQ_INT(m_Fired[0].angle, 0x64);
    CHECK_EQ_INT(m_Fired[0].speed, 48);
    CHECK_EQ_INT(m_Fired[1].angle, 0xe4);
    CHECK_EQ_INT(m_Fired[2].angle, 0xdc);
    CHECK_EQ_INT(m_Fired[3].angle, 0x5c);
    CHECK_EQ_INT(m_Fired[4].angle, 0x6c);
    CHECK_EQ_INT(m_Fired[4].speed, 43);
    CHECK_EQ_INT(m_Fired[31].speed, 13);
    m_Fires = 0;
    M_Run(32);
    CHECK_EQ_INT(m_Fires, 32);
    CHECK_EQ_INT(m_Fired[0].angle, 0x24);
    CHECK_EQ_INT(m_Fired[2].angle, 0x9c);
    CHECK_EQ_INT(m_Fired[3].angle, 0x1c);
    Boss_End();
}

TEST(louise_sweeps_15_lasers_then_fires_turning_rings)
{
    M_BeginLouise(1);
    M_RunLouise(0);
    M_HitUntilNextPhase();
    M_Run(64);
    M_HitUntilNextPhase();
    CHECK_EQ_INT(Boss_GetPhase(), 5);
    M_Run(48 + 128);
    CHECK_EQ_INT(m_LaserCount, 15);
    CHECK_EQ_INT(m_Lasers.template.color, 8);
    CHECK_EQ_INT(m_Lasers.template.speed, 104);
    CHECK_EQ_INT(m_Lasers.template.active_age, 30);
    const bool clockwise = m_LaserAngles[0] == 0xf0;
    CHECK(clockwise || m_LaserAngles[0] == 0x90);
    CHECK_EQ_INT(m_LaserAngles[2], clockwise ? 0x04 : 0x7c);
    CHECK_EQ_INT(m_LaserAngles[14], clockwise ? 0x7c : 0x04);
    m_Fires = 0;
    M_Run(48 + 32);
    CHECK_EQ_INT(m_Fires, 1);
    CHECK(m_FiredSpecial[0]);
    CHECK_EQ_INT(m_Fired[0].group, BULLET_RING_STACK_AIMED);
    CHECK_EQ_INT(m_Fired[0].special_motion, BULLET_TURN);
    CHECK_EQ_INT(m_Fired[0].speed, 0x14);
    CHECK_EQ_INT(m_Fired[0].spread, 24);
    CHECK_EQ_INT(m_Fired[0].stack, 5);
    CHECK_EQ_INT(m_Fired[0].stack_delta, 9);
    CHECK_EQ_INT(m_SpecialControl, 1);
    CHECK(m_SpecialAngle == 0x20 || m_SpecialAngle == 0xe0);
    Boss_End();
}

TEST(louise_aims_pellet_fans_then_times_out_without_bonus)
{
    M_BeginLouise(1);
    M_RunLouise(0);
    M_HitUntilNextPhase();
    M_Run(64);
    M_HitUntilNextPhase();
    M_HitUntilNextPhase();
    CHECK_EQ_INT(Boss_GetPhase(), 6);
    M_Run(64 + 31);
    CHECK_EQ_INT(Boss_GetPhase(), 7);
    m_Fires = 0;
    M_Run(1);
    CHECK_EQ_INT(m_Fires, 1);
    CHECK(m_FiredSpecial[0]);
    CHECK_EQ_INT(m_Fired[0].group, BULLET_SPREAD_AIMED);
    CHECK_EQ_INT(m_Fired[0].angle, 0xe1);
    CHECK_EQ_INT(m_Fired[0].spread, 32);
    CHECK_EQ_INT(m_Fired[0].spread_delta, 2);
    M_Run(32);
    CHECK_EQ_INT(m_Fired[1].angle, 0x1f);
    const uint32_t score = m_Score;
    M_Run(10 * 128 - 64 - 1);
    CHECK_EQ_INT(Boss_GetPhase(), 7);
    M_Run(1);
    CHECK_EQ_INT(Boss_GetPhase(), BOSS_PHASE_EXPLODE_SMALL);
    M_Run(32);
    CHECK_EQ_INT(Boss_GetPhase(), BOSS_PHASE_EXPLODE_BIG);
    CHECK_EQ_INT(m_Score, score);
    Boss_End();
}

static void M_BeginAlice(void)
{
    M_BeginStage(STAGE_THREE, 1);
}

// Runs Alice through her HP fill and entrance, and frames more.
static void M_RunAlice(const unsigned frames)
{
    M_Run(128 + 64 + frames);
}

// Runs until the phase changes, at most limit frames, hitting Alice with
// damage; returns the frames run.
static unsigned M_RunPhase(const uint16_t damage, const unsigned limit)
{
    const uint8_t phase = Boss_GetPhase();
    unsigned frames = 0;
    m_Damage = damage;
    while (Boss_GetPhase() == phase && frames < limit) {
        M_Run(1);
        frames++;
    }
    m_Damage = 0;
    return frames;
}

TEST(alice_fills_hp_then_enters_after_128_and_64_frames)
{
    M_BeginAlice();
    M_Run(1);
    CHECK_EQ_INT(m_Hp, 9600);
    CHECK_EQ_INT(m_Bullets.gather_template.radius, 64 * 16);
    CHECK_EQ_INT(m_Bullets.template.origin.y, 64 * 16 - 128);
    M_Run(127);
    CHECK_EQ_INT(Boss_GetPhase(), BOSS_PHASE_ENTRANCE);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_BOMB], 1);
    CHECK_EQ_INT(g_Boss->bombing_background, BOSS_BACKGROUND_ALICE);
    M_Run(64);
    CHECK_EQ_INT(Boss_GetPhase(), 2);
    Boss_End();
}

TEST(alice_entrance_shows_backdrop_below_rows_under_white_masks)
{
    M_BeginAlice();
    M_Run(128 + 32);
    BOSS_TILES tiles = BOSS_TILES_ALL;
    bool palette = false;
    CHECK(IS_OK(
        Boss_DrawBackground(BOSS_BACKGROUND_ALICE, nullptr, &tiles, &palette)));
    CHECK_EQ_INT(m_BackdropsDrawn, 1);
    CHECK_EQ_INT(m_MaskColor, 15);
    CHECK_EQ_INT(m_RowsColor, 1);
    CHECK_EQ_INT(m_RowsTop, 16);
    CHECK_EQ_INT(m_RowsCount, 205);
    Boss_End();
}

TEST(alice_opening_scatters_32_bullets_on_frame_64)
{
    M_BeginAlice();
    M_RunAlice(63);
    CHECK_EQ_INT(m_Fires, 0);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_GATHER], 1);
    M_Run(1);
    CHECK_EQ_INT(m_Fires, 32);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_VOLLEY], 1);
    for (unsigned i = 0; i < 32; i++) {
        const BULLET_TEMPLATE *const fired = &m_Fired[i];
        CHECK_EQ_INT(fired->pattern, i % 2 == 0 ? 0 : 44);
        CHECK_EQ_INT(fired->group, BULLET_RANDOM_SPEED);
        CHECK_EQ_INT(fired->spawn_type, BULLET_CLOUD_FORWARDS);
        CHECK_EQ_INT(fired->spread, 2);
        CHECK(fired->speed >= 12 && fired->speed < 76);
        CHECK(fired->origin.x >= 192 * 16 - 384);
        CHECK(fired->origin.x < 192 * 16 + 384);
        CHECK(fired->origin.y >= 64 * 16 - 512);
        CHECK(fired->origin.y < 64 * 16 + 256);
    }
    Boss_End();
}

TEST(alice_puppets_spiral_in_from_frame_128_before_the_first_wave)
{
    M_BeginAlice();
    M_RunAlice(255);
    CHECK_EQ_INT(Boss_GetPhase(), 2);
    CHECK_EQ_INT(m_PuppetHits, 0);
    M_Run(1);
    CHECK_EQ_INT(Boss_GetPhase(), 3);
    CHECK_EQ_INT(m_PuppetHits, 2);
    CHECK(abs(m_PuppetCenters[0].x - 96 * 16) <= 32);
    CHECK(abs(m_PuppetCenters[0].y - 96 * 16) <= 32);
    CHECK(abs(m_PuppetCenters[1].x - 288 * 16) <= 32);
    CHECK(abs(m_PuppetCenters[1].y - 96 * 16) <= 32);
    Boss_End();
}

TEST(alice_wave_times_out_after_24_flights_without_bonus)
{
    M_BeginAlice();
    M_RunAlice(256);
    CHECK_EQ_INT(M_RunPhase(0, 4000), 23 * (36 + 96) + 36);
    CHECK_EQ_INT(Boss_GetPhase(), 4);
    CHECK_EQ_INT(m_Score, 0);
    CHECK_EQ_INT(m_Items, 0);
    CHECK_EQ_INT(m_Clears, 1);
    M_Run(1);
    CHECK_EQ_INT(m_Hp, 7400);
    Boss_End();
}

TEST(alice_fallen_puppet_returns_after_32_frames_for_300_hp)
{
    M_BeginAlice();
    M_RunAlice(256);
    m_PuppetDamage = 501;
    M_Run(1);
    m_PuppetDamage = 0;
    CHECK_EQ_INT(m_Score, 200);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_PHASE_END], 2);
    const unsigned hits = m_PuppetHits;
    M_Run(31);
    CHECK_EQ_INT(m_PuppetHits, hits);
    CHECK_EQ_INT(m_Hp, 9600);
    M_Run(1);
    CHECK_EQ_INT(m_Hp, 9000);
    CHECK_EQ_INT(m_PuppetHits, hits + 2);
    CHECK_EQ_INT(m_PuppetCenters[0].y, -256 * 16 + 240 * 16 / 32);
    Boss_End();
}

TEST(alice_beam_reflects_shots_and_hits_from_4_above_to_3_below)
{
    M_BeginAlice();
    M_RunAlice(256);
    M_RunPhase(255, 100);
    CHECK_EQ_INT(Boss_GetPhase(), 4);
    CHECK_EQ_INT(m_Score, 7000);
    CHECK_EQ_INT(m_Items, 5);
    M_RunPhase(0, 200);
    CHECK_EQ_INT(Boss_GetPhase(), 5);
    unsigned frames = 0;
    while (m_Reflects == 0 && frames < 600) {
        M_Run(1);
        frames++;
    }
    CHECK_EQ_INT(m_Reflects, 1);
    CHECK_EQ_INT(m_ReflectCenter.x, 128 * 16 + 1024);
    CHECK_EQ_INT(m_ReflectCenter.y, 128 * 16);
    CHECK_EQ_INT(m_ReflectRadius.x, 56 * 16);
    CHECK_EQ_INT(m_ReflectRadius.y, 8 * 16);
    m_Input.player = (MATH16_VECTOR) { 200 * 16, 124 * 16 };
    m_PlayerHit = false;
    M_Run(1);
    CHECK(!m_PlayerHit);
    m_Input.player.y = 132 * 16;
    M_Run(1);
    CHECK(m_PlayerHit);
    m_Input.player = (MATH16_VECTOR) { 3072, 5120 };
    CHECK_EQ_INT(M_RunPhase(0, 1000), 600 - frames - 2);
    CHECK_EQ_INT(Boss_GetPhase(), 6);
    CHECK_EQ_INT(m_Score, 12000);
    Boss_End();
}

TEST(alice_falls_through_four_waves_three_beams_and_the_final_spread)
{
    M_BeginAlice();
    M_RunAlice(256);
    unsigned frames = 0;
    while (Boss_GetPhase() < BOSS_PHASE_EXPLODE_BIG && frames < 10000) {
        const uint8_t phase = Boss_GetPhase();
        const bool attack = phase == 14 || (phase < 13 && phase % 3 == 0);
        m_Damage = attack ? 255 : 0;
        M_Run(1);
        frames++;
    }
    CHECK_EQ_INT(Boss_GetPhase(), BOSS_PHASE_EXPLODE_BIG);
    CHECK_EQ_INT(m_Score, 4 * 7000 + 3 * 5000 + 10000);
    Boss_End();
}

static void M_BeginMaiYuki(void)
{
    M_BeginStage(STAGE_FOUR, 1);
}

// Runs the pair through their HP fill and entrance, and frames more.
static void M_RunMaiYuki(const unsigned frames)
{
    M_Run(128 + 64 + frames);
}

TEST(mai_yuki_fill_4500_each_then_enter_after_128_and_64_frames)
{
    M_BeginMaiYuki();
    M_Run(1);
    CHECK_EQ_INT(m_Hp, 9000);
    CHECK_EQ_INT(m_Bullets.gather_template.radius, 64 * 16);
    M_Run(127);
    CHECK_EQ_INT(Boss_GetPhase(), BOSS_PHASE_ENTRANCE);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_BOMB], 1);
    CHECK_EQ_INT(g_Boss->bombing_background, BOSS_BACKGROUND_MAI_YUKI);
    M_Run(64);
    CHECK_EQ_INT(Boss_GetPhase(), 2);
    Boss_End();
}

TEST(mai_yuki_entrance_fills_around_the_256_pixel_backdrop)
{
    M_BeginMaiYuki();
    M_Run(128 + 32);
    BOSS_TILES tiles = BOSS_TILES_ALL;
    bool palette = false;
    CHECK(IS_OK(Boss_DrawBackground(
        BOSS_BACKGROUND_MAI_YUKI, nullptr, &tiles, &palette)));
    CHECK_EQ_INT(m_BackdropsDrawn, 1);
    CHECK_EQ_INT(m_MaskColor, 9);
    CHECK_EQ_INT(m_RowsColor, 1);
    CHECK_EQ_INT(m_RowsTop, 328);
    CHECK_EQ_INT(m_RowsCount, 56);
    Boss_End();
}

TEST(mai_yuki_charge_48_frames_then_fire_crosses_and_fans)
{
    M_BeginMaiYuki();
    M_RunMaiYuki(47);
    CHECK_EQ_INT(m_Fires, 0);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_GATHER], 1);
    M_Run(1);
    CHECK_EQ_INT(m_Fires, 2);
    CHECK_EQ_INT(m_Fired[0].pattern, 47);
    CHECK_EQ_INT(m_Fired[0].group, BULLET_STACK_AIMED);
    CHECK_EQ_INT(m_Fired[0].stack, 2);
    CHECK_EQ_INT(m_Fired[0].stack_delta, 6);
    CHECK_EQ_INT(m_Fired[0].origin.x, 96 * 16);
    CHECK_EQ_INT(m_Fired[0].origin.y, 64 * 16 - 128);
    CHECK(m_Fired[0].speed >= 16 && m_Fired[0].speed < 48);
    CHECK(!m_FiredSpecial[0]);
    CHECK_EQ_INT(m_Fired[1].pattern, 50);
    CHECK_EQ_INT(m_Fired[1].group, BULLET_SPREAD_AIMED);
    CHECK_EQ_INT(m_Fired[1].spread, 7);
    CHECK_EQ_INT(m_Fired[1].origin.x, 288 * 16);
    CHECK(m_FiredSpecial[1]);
    Boss_End();
}

TEST(mai_yuki_fly_64_frames_after_the_crosses_then_sweep_pellets)
{
    M_BeginMaiYuki();
    M_RunMaiYuki(128);
    const unsigned fired = m_Fires;
    M_Run(64 + 47);
    CHECK_EQ_INT(m_Fires, fired);
    M_Run(1);
    CHECK_EQ_INT(m_Fires, fired + 2);
    CHECK_EQ_INT(m_Fired[fired].pattern, 0);
    CHECK_EQ_INT(m_Fired[fired].spread, 5);
    CHECK_EQ_INT(m_Fired[fired].spread_delta, 10);
    CHECK_EQ_INT(m_Fired[fired].angle, 0xf0);
    CHECK_EQ_INT(m_Fired[fired + 1].group, BULLET_STACK_AIMED);
    CHECK_EQ_INT(m_Fired[fired + 1].stack_delta, 4);
    Boss_End();
}

TEST(mai_yuki_hp_gate_clears_then_aims_the_tracking_laser)
{
    M_BeginMaiYuki();
    M_RunMaiYuki(0);
    m_Damage = 255;
    M_Run(7);
    m_Damage = 0;
    CHECK_EQ_INT(m_Hp, 9000 - 14 * 255);
    CHECK_EQ_INT(m_Clears, 0);
    M_Run(1 + 16);
    CHECK_EQ_INT(m_Clears, 1);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_VOLLEY], 3);
    M_Run(96 + 47);
    CHECK_EQ_INT(m_Lasers.slots[0].state, LASER_FREE);
    M_Run(1);
    CHECK_EQ_INT(m_Lasers.slots[0].state, LASER_WAIT_TO_GROW);
    CHECK_EQ_INT(m_Lasers.slots[0].color, 8);
    CHECK_EQ_INT(m_Lasers.slots[0].grow_width, 8);
    M_Run(32);
    CHECK_EQ_INT(m_Lasers.slots[0].state, LASER_GROW);
    M_Run(80);
    CHECK_EQ_INT(m_Lasers.slots[0].state, LASER_SHRINK);
    Boss_End();
}

TEST(a_curve_bullet_flying_at_the_takeover_reads_as_a_free_snowball)
{
    M_BeginMaiYuki();
    M_RunMaiYuki(0);
    CURVE_BULLET_SLOTS *const slots = m_CurveSlots;
    CHECK(slots != nullptr);
    CURVE_BULLET_HEAD *const head = &slots->heads[0];
    head->angle = 0x40;
    head->position = (MATH16_VECTOR) { 3080, 1030 };
    head->velocity = (MATH16_VECTOR) { 0, 64 };
    head->age = 5;
    head->sprite = 3;
    head->speed = 48;
    slots->template.color = 9;
    m_Damage = 255;
    M_Run(18 + 32 + 64 + 1);
    m_Damage = 0;
    CHECK_EQ_INT(Boss_GetPhase(), 0);
    M_Run(8);
    CHECK_EQ_INT(head->state, 0);
    CHECK_EQ_INT(head->position.x, 3080);
    CHECK_EQ_INT(head->position.y, 1030);
    CHECK_EQ_INT(head->age, 5);
    CHECK_EQ_INT(slots->template.color, 216);
    Boss_End();
}

TEST(mai_falls_first_and_yuki_survives_after_her_explosions)
{
    M_BeginMaiYuki();
    M_RunMaiYuki(0);
    m_Damage = 255;
    unsigned frames = 0;
    while (Boss_GetPhase() == 2 && frames < 64) {
        M_Run(1);
        frames++;
    }
    m_Damage = 0;
    CHECK_EQ_INT(frames, 18);
    CHECK_EQ_INT(Boss_GetPhase(), BOSS_PHASE_EXPLODE_SMALL);
    M_Run(32);
    CHECK_EQ_INT(Boss_GetPhase(), BOSS_PHASE_EXPLODE_BIG);
    CHECK_EQ_INT(m_Zap, 1);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_PHASE_END], 2);
    CHECK_EQ_INT(m_Score, 0);
    M_Run(64);
    CHECK_EQ_INT(Boss_GetPhase(), BOSS_PHASE_DEPART);
    BOSS_UPDATE out;
    CHECK(IS_OK(
        Boss_Update(&m_Input, &m_Homing, &m_PlayerHit, &m_Slowdown, &out)));
    CHECK_EQ_INT(out.survivor, BOSS_SURVIVOR_YUKI);
    CHECK(out.palette_changed);
    CHECK_EQ_INT(Boss_GetPhase(), 0);
    M_Run(1);
    CHECK_EQ_INT(m_Hp, 7900);
    Boss_End();
}
