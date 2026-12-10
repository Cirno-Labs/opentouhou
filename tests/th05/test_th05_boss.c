#include "tests/test.h"
#include "th05/audio.h"
#include "th05/background.h"
#include "th05/boss.h"
#include "th05/bullet_pool.h"
#include "th05/display/draw.h"
#include "th05/effect_pool.h"
#include "th05/hud.h"
#include "th05/item_pool.h"
#include "th05/laser_pool.h"
#include "th05/point_number_pool.h"
#include "th05/score.h"

#include "pc98/zun/random.h"

// Expected values come from the reconstruction's sara.cpp, generic.cpp,
// movement.cpp and explosion_spawn.cpp.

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
    CHECK(against_boss);
    CHECK_EQ_INT(radius.x, 384);
    CHECK_EQ_INT(radius.y, 384);
    return m_Damage;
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
    m_MaskColor = m_RowsColor = -1;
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
