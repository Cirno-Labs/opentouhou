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
#include "th05/midboss.h"
#include "th05/performance.h"
#include "th05/point_number_pool.h"
#include "th05/score.h"
#include "th05/session.h"

#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

#include <stddef.h>
#include <stdlib.h>

// Expected values come from the reconstruction's sara.cpp, generic.cpp,
// movement.cpp and explosion_spawn.cpp, and for Alice from her update,
// beam, puppet and pattern sources, and for Mai and Yuki from
// mai_yuki/update.cpp, mai_update.cpp, yuki_update.cpp, b4ball_update.cpp
// and their pattern sources, and for Shinki from shinki/shinki.cpp,
// devil.inl, cheeto_walls.inl, balls_update_body.inl and the Shinki part
// of boss/background.cpp, and for Alice in the Extra stage from
// exalice/update.cpp, patterns.cpp, laser_patterns.cpp, final_patterns.cpp
// and the Extra part of boss/background.cpp.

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
static uint16_t m_BallDamage;
static unsigned m_BallHits;
static unsigned m_Tiny;
static uint16_t m_TinyImage;
static MATH16_VECTOR m_TinyAt;
static unsigned m_Fills;
static uint8_t m_FillColors[16];
static unsigned m_Circles;
static MATH16_VECTOR m_CircleAt;
static uint8_t m_CircleColor;
static unsigned m_GateHits;
static bool m_MidbossAttacking;
static unsigned m_Lines;
static unsigned m_Monos;
static uint8_t m_MonoColor;
static int16_t m_Shake;
static int16_t m_WingRadius;
static unsigned m_Outlines;
static uint16_t m_OutlineRadius;
static uint8_t m_OutlineColor;
static unsigned m_PointZaps;
static uint8_t m_PelletColor;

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

void BulletPool_ZapToPoints(void)
{
    m_PointZaps++;
}

void BulletPool_EndZapPoints(void)
{
}

void BulletPool_SetPelletColor(const uint8_t color)
{
    m_PelletColor = color;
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
    m_Tiny++;
    m_TinyImage = image;
    m_TinyAt.x = left;
    m_TinyAt.y = top;
}

// Stands in for every tiny image's last packet color.
uint8_t Draw_PackedTinyColor(
    const BFNT_PATTERN_BANK *bank, uint16_t image, uint8_t extent,
    uint8_t color)
{
    return 6;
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
    m_Monos++;
    m_MonoColor = color;
}

void Draw_PackedLargePattern(
    const BFNT_PATTERN_BANK *bank, uint16_t image, int16_t left, int16_t top)
{
}

void Draw_BoxFill(
    const CLIP *clip, int16_t left, int16_t top, int16_t right, int16_t bottom,
    uint8_t color)
{
    if (m_Fills < 16) {
        m_FillColors[m_Fills] = color;
    }
    m_Fills++;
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
    m_Outlines++;
    m_OutlineRadius = radius;
    m_OutlineColor = color;
}

void Draw_Line(
    const CLIP *clip, MATH16_VECTOR from, MATH16_VECTOR to, uint8_t color)
{
    m_Lines++;
}

void EffectPool_StartShake(const int16_t frames)
{
    m_Shake = frames;
}

void Draw_CircleFill(MATH16_VECTOR center, uint16_t radius, uint8_t color)
{
}

void EffectPool_AddCircle(MATH16_VECTOR center, bool growing)
{
    if (m_Circles == 0) {
        m_CircleAt = center;
    }
    m_Circles++;
}

void EffectPool_SetCircleColor(const uint8_t color)
{
    m_CircleColor = color;
}

bool Midboss_Stage5Attacking(void)
{
    return m_MidbossAttacking;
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
    if (!against_boss && radius.x == 128) {
        CHECK_EQ_INT(radius.y, 128);
        m_BallHits++;
        return m_BallDamage;
    }
    if (!against_boss && radius.x == 384) {
        CHECK_EQ_INT(radius.y, 384);
        m_GateHits++;
        return 1;
    }
    if (!against_boss) {
        CHECK_EQ_INT(radius.x, 320);
        CHECK_EQ_INT(radius.y, 320);
        m_PuppetCenters[m_PuppetHits % 2] = center;
        m_PuppetHits++;
        return m_PuppetDamage;
    }
    // Shinki's wings widen her from the wing rain to the flash.
    const uint8_t phase = Boss_GetPhase();
    const bool wide = m_WingRadius != 0 && phase >= 6 && phase <= 11;
    CHECK_EQ_INT(radius.x, wide ? m_WingRadius : 384);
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
    m_Lasers.slots[slot].origin = m_Lasers.template.origin;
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

static int m_Route = -1;

void Transition_BeginDeparture(DEPARTURE_ROUTE route)
{
    m_Route = (int)route;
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
    m_BallDamage = 0;
    m_BallHits = 0;
    m_Tiny = 0;
    m_Circles = m_GateHits = 0;
    m_MidbossAttacking = false;
    m_Lines = m_Monos = 0;
    m_Shake = 0;
    m_WingRadius = 0;
    m_Outlines = m_OutlineRadius = m_OutlineColor = 0;
    m_PointZaps = 0;
    m_PelletColor = 0;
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
    CHECK_EQ_INT(Boss_GetHp(), 4650);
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

TEST(departure_route_follows_the_stage)
{
    // Stage 6 ends the game without a dialogue, the Extra Stage after one,
    // and the others talk and go on to the next stage.
    static const struct {
        STAGE stage;
        uint8_t rank;
        DEPARTURE_ROUTE route;
    } routes[] = {
        { STAGE_ONE, 1, DEPARTURE_ORDINARY },
        { STAGE_TWO, 1, DEPARTURE_ORDINARY },
        { STAGE_THREE, 1, DEPARTURE_ORDINARY },
        { STAGE_FOUR, 1, DEPARTURE_ORDINARY },
        { STAGE_FIVE, 1, DEPARTURE_ORDINARY },
        { STAGE_SIX, 1, DEPARTURE_FINAL },
        { STAGE_EXTRA, 4, DEPARTURE_EXTRA_FINAL },
    };
    for (size_t i = 0; i < ARRAY_SIZE(routes); i++) {
        M_BeginStage(routes[i].stage, routes[i].rank);
        m_Route = -1;
        static BOSS_FIGHT fight;
        memset(&fight, 0, sizeof(fight));
        fight.state.phase = BOSS_PHASE_DEPART;
        BOSS_UPDATE out = {};
        Boss_UpdateDefeat(&fight, &m_Input, 0, &m_Homing, &m_Slowdown, &out);
        CHECK_EQ_INT(m_Route, (int)routes[i].route);
        Boss_End();
    }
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

TEST(sara_corridor_balls_take_random_angles_and_speeds)
{
    M_Begin();
    M_Run(256 + 32);
    M_HitUntilNextPhase();
    M_HitUntilNextPhase();
    M_Run(64);
    m_Fires = 0;
    M_Run(16);
    CHECK_EQ_INT(m_Fires, 2);
    CHECK(m_FiredSpecial[0]);
    CHECK_EQ_INT(m_Fired[0].group, BULLET_SPREAD);
    CHECK(!m_FiredSpecial[1]);
    CHECK_EQ_INT(m_Fired[1].group, BULLET_RANDOM_SPEED);
    CHECK_EQ_INT(m_Fired[1].speed, 16);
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
        BOSS_BACKGROUND_LOUISE, nullptr, m_Input.frame, &tiles, &palette)));
    CHECK_EQ_INT(tiles, BOSS_TILES_NONE);
    CHECK_EQ_INT(m_TilesDrawn, 1);
    CHECK_EQ_INT(m_BackdropsDrawn, 0);
    CHECK_EQ_INT(m_MaskColor, 0);
    M_Run(1);
    CHECK(IS_OK(Boss_DrawBackground(
        BOSS_BACKGROUND_LOUISE, nullptr, m_Input.frame, &tiles, &palette)));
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
    CHECK(IS_OK(Boss_DrawBackground(
        BOSS_BACKGROUND_ALICE, nullptr, m_Input.frame, &tiles, &palette)));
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
    CHECK_EQ_INT(Boss_GetHp(), 9000);
    CHECK_EQ_INT(m_Bullets.gather_template.radius, 64 * 16);
    M_Run(127);
    CHECK_EQ_INT(Boss_GetPhase(), BOSS_PHASE_ENTRANCE);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_BOMB], 1);
    CHECK_EQ_INT(g_Boss->bombing_background, BOSS_BACKGROUND_MAI_YUKI);
    M_Run(64);
    CHECK_EQ_INT(Boss_GetPhase(), 2);
    Boss_End();
}

TEST(remaining_hp_counts_damage_to_both_of_the_pair)
{
    M_BeginMaiYuki();
    M_RunMaiYuki(0);
    CHECK_EQ_INT(Boss_GetHp(), 9000);
    m_Damage = 100;
    M_Run(1);
    CHECK_EQ_INT(Boss_GetHp(), 8800);
    Boss_End();
}

TEST(mai_yuki_entrance_fills_around_the_256_pixel_backdrop)
{
    M_BeginMaiYuki();
    M_Run(128 + 32);
    BOSS_TILES tiles = BOSS_TILES_ALL;
    bool palette = false;
    CHECK(IS_OK(Boss_DrawBackground(
        BOSS_BACKGROUND_MAI_YUKI, nullptr, m_Input.frame, &tiles, &palette)));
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
    BOSS_UPDATE out = {};
    CHECK(IS_OK(
        Boss_Update(&m_Input, &m_Homing, &m_PlayerHit, &m_Slowdown, &out)));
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
    CHECK_EQ_INT(Boss_GetHp(), 165);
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
    CHECK_EQ_INT(g_Boss->survivor, BOSS_SURVIVOR_YUKI);
    CHECK(out.palette_changed);
    CHECK(IS_OK(
        Boss_Update(&m_Input, &m_Homing, &m_PlayerHit, &m_Slowdown, &out)));
    CHECK_EQ_INT(out.survivor, BOSS_SURVIVOR_NONE);
    CHECK_EQ_INT(Boss_GetPhase(), 0);
    M_Run(1);
    CHECK_EQ_INT(g_Boss->survivor, BOSS_SURVIVOR_YUKI);
    CHECK_EQ_INT(m_Hp, 7900);
    CHECK_EQ_INT(Boss_GetHp(), 7900);
    Boss_End();
}

// The fight that the boss runs, found through the curve bullet slots that
// it lends to CurveBullets_Update.
static BOSS_FIGHT *M_Fight(void)
{
    CHECK(m_CurveSlots != nullptr);
    char *const slots = (char *)m_CurveSlots;
    return (BOSS_FIGHT *)(slots - offsetof(BOSS_FIGHT, curve_bullets));
}

// Fells the other one of the pair by her HP and runs the defeat up to the
// survivor's first frame.
static BOSS_FIGHT *M_BeginSurvivor(const BOSS_SURVIVOR survivor)
{
    M_BeginMaiYuki();
    M_RunMaiYuki(0);
    BOSS_FIGHT *const fight = M_Fight();
    const bool mai = survivor == BOSS_SURVIVOR_MAI;
    BOSS_STATE *const fallen = mai ? &fight->partner : &fight->state;
    fallen->hp = fallen->end_hp;
    M_Run(1 + 32 + 64);
    BOSS_UPDATE out = {};
    CHECK(IS_OK(
        Boss_Update(&m_Input, &m_Homing, &m_PlayerHit, &m_Slowdown, &out)));
    CHECK_EQ_INT(out.survivor, survivor);
    CHECK(IS_OK(
        Boss_Update(&m_Input, &m_Homing, &m_PlayerHit, &m_Slowdown, &out)));
    m_Input.frame++;
    CHECK_EQ_INT(Boss_GetPhase(), 0);
    return fight;
}

TEST(survivor_dialogue_comes_before_the_handover_frame_ends)
{
    M_BeginMaiYuki();
    M_RunMaiYuki(0);
    BOSS_FIGHT *const fight = M_Fight();
    fight->partner.hp = fight->partner.end_hp;
    M_Run(1 + 32 + 64);
    m_Hp = -1;
    m_CurveSlots = nullptr;
    BOSS_UPDATE out = {};
    CHECK(IS_OK(
        Boss_Update(&m_Input, &m_Homing, &m_PlayerHit, &m_Slowdown, &out)));
    CHECK_EQ_INT(out.survivor, BOSS_SURVIVOR_MAI);
    CHECK_EQ_INT(Boss_GetPhase(), BOSS_PHASE_DEPART);
    CHECK_EQ_INT(m_Hp, -1);
    CHECK(m_CurveSlots == nullptr);
    CHECK(IS_OK(
        Boss_Update(&m_Input, &m_Homing, &m_PlayerHit, &m_Slowdown, &out)));
    CHECK_EQ_INT(out.survivor, BOSS_SURVIVOR_NONE);
    CHECK_EQ_INT(Boss_GetPhase(), 0);
    CHECK_EQ_INT(m_Hp, 7900 + fight->partner.hp);
    CHECK(m_CurveSlots == &fight->curve_bullets);
    Boss_End();
}

// Runs frames with damage until the phase leaves phase, up to limit, and
// returns the frames run.
static unsigned M_RunWhile(
    const uint8_t phase, const uint16_t damage, const unsigned limit)
{
    m_Damage = damage;
    unsigned frames = 0;
    while (Boss_GetPhase() == phase && frames < limit) {
        M_Run(1);
        frames++;
    }
    m_Damage = 0;
    return frames;
}

// Runs the survivor through her HP fill, wait and flight to the center.
static void M_RunSoloEntrance(void)
{
    M_Run(128);
    M_RunWhile(2, 0, 512);
    CHECK_EQ_INT(Boss_GetPhase(), 3);
}

// Shoots the survivor through her first three waves, sparing her on the
// approaches, up to her final wave.
static void M_RunToFinalWave(void)
{
    for (uint8_t phase = 3; phase < 9; phase++) {
        M_RunWhile(phase, phase % 2 == 1 ? 255 : 0, 512);
    }
    CHECK_EQ_INT(Boss_GetPhase(), 9);
}

// Runs phase until it ends, recording the solo pattern of each start, the
// first included, and returns the starts.
static unsigned M_RecordStarts(
    const BOSS_FIGHT *const fight, const uint8_t phase, uint8_t *const picks,
    const unsigned size)
{
    unsigned starts = 0;
    picks[starts++] = fight->mai_yuki.solo_pattern;
    unsigned frames = 0;
    while (Boss_GetPhase() == phase && frames < 100000) {
        const uint8_t mode = fight->state.mode;
        M_Run(1);
        frames++;
        const bool started = mode == 0 && fight->state.mode == 1;
        if (Boss_GetPhase() == phase && started) {
            if (starts < size) {
                picks[starts] = fight->mai_yuki.solo_pattern;
            }
            starts++;
        }
    }
    return starts;
}

TEST(yuki_survives_with_7900_hp_and_sweeps_rings_at_the_center)
{
    BOSS_FIGHT *const fight = M_BeginSurvivor(BOSS_SURVIVOR_YUKI);
    const unsigned bombs = m_Effects[AUDIO_EFFECT_BOMB];
    M_Run(1);
    CHECK_EQ_INT(fight->state.hp, 7900);
    CHECK_EQ_INT(fight->state.end_hp, 4600);
    CHECK_EQ_INT(fight->state.sprite, 196);
    CHECK_EQ_INT(fight->sprite_left, 198);
    CHECK_EQ_INT(fight->sprite_right, 197);
    CHECK_EQ_INT(fight->balls.template.sprite, 216);
    M_Run(62);
    CHECK_EQ_INT(Boss_GetPhase(), 0);
    M_Run(1);
    CHECK_EQ_INT(Boss_GetPhase(), 1);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_BOMB], bombs + 1);
    M_Run(63);
    CHECK_EQ_INT(Boss_GetPhase(), 1);
    M_Run(1);
    CHECK_EQ_INT(Boss_GetPhase(), 2);
    CHECK_EQ_INT(fight->state.sprite, 204);
    CHECK_EQ_INT(fight->mai_yuki.custom, BOSS_CUSTOM_BALLS);
    M_RunWhile(2, 0, 512);
    CHECK_EQ_INT(Boss_GetPhase(), 3);
    CHECK_EQ_INT(fight->state.current.x, 192 * 16);
    CHECK_EQ_INT(fight->state.current.y, 96 * 16);
    CHECK_EQ_INT(fight->partner.current.x, 192 * 16);
    CHECK_EQ_INT(fight->partner.current.y, 112 * 16);
    CHECK_EQ_INT(fight->sprite_left, 206);
    CHECK_EQ_INT(fight->sprite_right, 205);
    CHECK_EQ_INT(fight->state.mode, 1);
    // The ring sweep, the first of Yuki's solo patterns.
    CHECK_EQ_INT(fight->mai_yuki.solo_pattern, 0);
    Boss_End();
}

TEST(mai_survives_with_7800_hp_and_widens_fans_at_the_center)
{
    BOSS_FIGHT *const fight = M_BeginSurvivor(BOSS_SURVIVOR_MAI);
    M_Run(1);
    CHECK_EQ_INT(fight->state.hp, 7800);
    CHECK_EQ_INT(fight->state.end_hp, 5800);
    CHECK_EQ_INT(fight->state.sprite, 180);
    CHECK_EQ_INT(fight->sprite_left, 182);
    CHECK_EQ_INT(fight->sprite_right, 181);
    CHECK_EQ_INT(fight->balls.template.sprite, 212);
    M_Run(63 + 64);
    CHECK_EQ_INT(Boss_GetPhase(), 2);
    CHECK_EQ_INT(fight->state.sprite, 204);
    M_RunWhile(2, 0, 512);
    CHECK_EQ_INT(Boss_GetPhase(), 3);
    CHECK_EQ_INT(fight->state.current.x, 192 * 16);
    CHECK_EQ_INT(fight->state.current.y, 96 * 16);
    CHECK_EQ_INT(fight->state.sprite, 188);
    CHECK_EQ_INT(fight->sprite_left, 190);
    CHECK_EQ_INT(fight->sprite_right, 189);
    // The widening fans, the first of Mai's solo patterns.
    CHECK_EQ_INT(fight->mai_yuki.solo_pattern, 6);
    Boss_End();
}

TEST(yuki_first_wave_times_out_after_12_patterns_without_bonus)
{
    BOSS_FIGHT *const fight = M_BeginSurvivor(BOSS_SURVIVOR_YUKI);
    M_RunSoloEntrance();
    const uint32_t score = m_Score;
    uint8_t picks[12] = {};
    CHECK_EQ_INT(M_RecordStarts(fight, 3, picks, 12), 12);
    for (unsigned i = 0; i < 12; i++) {
        CHECK_EQ_INT(picks[i], i % 2);
    }
    CHECK_EQ_INT(Boss_GetPhase(), 4);
    CHECK_EQ_INT(m_Score, score);
    CHECK_EQ_INT(fight->state.hp, 4600);
    CHECK_EQ_INT(fight->state.end_hp, 3200);
    Boss_End();
}

TEST(yuki_first_wave_falls_at_4600_for_a_10000_bonus)
{
    BOSS_FIGHT *const fight = M_BeginSurvivor(BOSS_SURVIVOR_YUKI);
    M_RunSoloEntrance();
    const uint32_t score = m_Score;
    CHECK_EQ_INT(M_RunWhile(3, 255, 64), 13);
    CHECK_EQ_INT(Boss_GetPhase(), 4);
    CHECK_EQ_INT(m_Score - score, 10000);
    CHECK_EQ_INT(fight->state.hp, 4600);
    CHECK_EQ_INT(fight->state.end_hp, 3200);
    Boss_End();
}

TEST(mai_laser_cycle_times_out_early_at_its_frame_5000_without_bonus)
{
    BOSS_FIGHT *const fight = M_BeginSurvivor(BOSS_SURVIVOR_MAI);
    M_RunSoloEntrance();
    M_RunWhile(3, 255, 64);
    CHECK_EQ_INT(fight->state.end_hp, 2800);
    M_RunWhile(4, 0, 512);
    CHECK_EQ_INT(Boss_GetPhase(), 5);
    CHECK_EQ_INT(fight->state.current.x, 192 * 16);
    CHECK_EQ_INT(fight->state.current.y, 128 * 16);
    const uint32_t score = m_Score;
    unsigned frames = 0;
    int16_t last = 0;
    while (Boss_GetPhase() == 5 && frames < 6000) {
        last = fight->state.phase_frame;
        M_Run(1);
        frames++;
    }
    // The cycle's random skips bring its frame count to 5000 early.
    CHECK(frames < 5000);
    CHECK(last < 5000);
    CHECK_EQ_INT(Boss_GetPhase(), 6);
    CHECK_EQ_INT(m_Score, score);
    CHECK_EQ_INT(fight->state.hp, 2800);
    CHECK_EQ_INT(fight->state.end_hp, 1200);
    CHECK_EQ_INT(m_Lasers.slots[9].state, LASER_SHRINK);
    Boss_End();
}

TEST(yuki_final_wave_runs_36_patterns_then_falls_without_bonus)
{
    BOSS_FIGHT *const fight = M_BeginSurvivor(BOSS_SURVIVOR_YUKI);
    M_RunSoloEntrance();
    M_RunToFinalWave();
    CHECK_EQ_INT(fight->mai_yuki.yuki_angle, 0x10);
    CHECK_EQ_INT(fight->mai_yuki.yuki_step, 8);
    CHECK_EQ_INT(fight->mai_yuki.snow_step, -8);
    const uint32_t score = m_Score;
    uint8_t picks[36] = {};
    CHECK_EQ_INT(M_RecordStarts(fight, 9, picks, 36), 36);
    for (unsigned i = 0; i < 36; i++) {
        // The snow cross every fifth, else the vector stacks.
        CHECK_EQ_INT(picks[i], i % 5 == 0 ? 4 : 5);
    }
    CHECK_EQ_INT(Boss_GetPhase(), BOSS_PHASE_EXPLODE_SMALL);
    M_Run(32);
    CHECK_EQ_INT(Boss_GetPhase(), BOSS_PHASE_EXPLODE_BIG);
    CHECK_EQ_INT(m_Score, score);
    Boss_End();
}

TEST(yuki_falls_through_four_waves_for_30000_and_50000_on_defeat)
{
    BOSS_FIGHT *const fight = M_BeginSurvivor(BOSS_SURVIVOR_YUKI);
    M_RunSoloEntrance();
    const uint32_t score = m_Score;
    M_RunToFinalWave();
    CHECK_EQ_INT(m_Score - score, 30000);
    M_RunWhile(9, 255, 64);
    CHECK_EQ_INT(Boss_GetPhase(), BOSS_PHASE_EXPLODE_SMALL);
    CHECK_EQ_INT(fight->mai_yuki.custom, BOSS_CUSTOM_NONE);
    for (unsigned i = 0; i < 63; i++) {
        CHECK_EQ_INT(fight->balls.balls[i].flag, 0);
    }
    M_Run(32);
    CHECK_EQ_INT(Boss_GetPhase(), BOSS_PHASE_EXPLODE_BIG);
    CHECK_EQ_INT(m_Score - score, 30000 + 50000);
    Boss_End();
}

// Starts Yuki's HP fill with no snowballs; the balls fly there without
// patterns that add more.
static BOSS_FIGHT *M_BeginBalls(void)
{
    BOSS_FIGHT *const fight = M_BeginSurvivor(BOSS_SURVIVOR_YUKI);
    memset(fight->balls.balls, 0, sizeof(fight->balls.balls));
    m_Fires = 0;
    return fight;
}

TEST(snow_breaks_below_zero_hp_for_550_and_fires_back_at_y_240)
{
    BOSS_FIGHT *const fight = M_BeginBalls();
    BOSS_BALL *const ball = &fight->balls.balls[5];
    ball->flag = 1;
    ball->current = (MATH16_VECTOR) { 1000, 240 * 16 + 16 };
    ball->velocity = (MATH16_VECTOR) { -6, -8 };
    ball->sprite = 212;
    ball->hp = 10;
    ball->revenge = 1;
    const uint32_t score = m_Score;
    const unsigned fires = m_Fires;
    const unsigned hits = m_Effects[AUDIO_EFFECT_HIT];
    const unsigned breaks = m_Effects[AUDIO_EFFECT_PATTERN_FIRE];
    m_BallDamage = 10;
    M_Run(1);
    CHECK_EQ_INT(ball->flag, 1);
    CHECK_EQ_INT(ball->hp, 0);
    CHECK_EQ_INT(ball->damaged, 1);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_HIT], hits + 1);
    m_BallDamage = 1;
    M_Run(1);
    CHECK_EQ_INT(ball->flag, 2);
    CHECK_EQ_INT(ball->age, 0);
    CHECK_EQ_INT(ball->sprite, 224);
    CHECK_EQ_INT(ball->velocity.x, -1);
    CHECK_EQ_INT(ball->velocity.y, -2);
    CHECK_EQ_INT(m_Score - score, 550);
    CHECK_EQ_INT(m_Fires, fires + 1);
    CHECK_EQ_INT(m_Fired[fires].origin.x, 1000 - 12);
    CHECK_EQ_INT(m_Fired[fires].origin.y, 240 * 16);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_PATTERN_FIRE], breaks + 1);
    Boss_End();
}

TEST(snow_breaks_without_firing_back_below_y_240_or_without_revenge)
{
    BOSS_FIGHT *const fight = M_BeginBalls();
    BOSS_BALL *const low = &fight->balls.balls[0];
    low->flag = 1;
    low->current = (MATH16_VECTOR) { 1000, 240 * 16 + 1 };
    low->sprite = 212;
    low->revenge = 1;
    BOSS_BALL *const meek = &fight->balls.balls[1];
    meek->flag = 1;
    meek->current = (MATH16_VECTOR) { 2000, 240 * 16 };
    meek->sprite = 212;
    const uint32_t score = m_Score;
    const unsigned fires = m_Fires;
    m_BallDamage = 1;
    M_Run(1);
    CHECK_EQ_INT(low->flag, 2);
    CHECK_EQ_INT(meek->flag, 2);
    CHECK_EQ_INT(m_Score - score, 2 * 550);
    CHECK_EQ_INT(m_Fires, fires);
    Boss_End();
}

TEST(broken_snow_decays_a_cel_every_4_frames_and_frees_after_16)
{
    BOSS_FIGHT *const fight = M_BeginBalls();
    BOSS_BALL *const ball = &fight->balls.balls[0];
    ball->flag = 1;
    ball->current = (MATH16_VECTOR) { 1000, 1000 };
    ball->sprite = 212;
    m_BallDamage = 1;
    M_Run(1);
    CHECK_EQ_INT(ball->flag, 2);
    CHECK_EQ_INT(m_BallHits, 1);
    const uint32_t score = m_Score;
    M_Run(3);
    CHECK_EQ_INT(ball->sprite, 224);
    M_Run(1);
    CHECK_EQ_INT(ball->sprite, 225);
    M_Run(8);
    CHECK_EQ_INT(ball->sprite, 227);
    CHECK_EQ_INT(ball->flag, 2);
    M_Run(4);
    CHECK_EQ_INT(ball->flag, 0);
    CHECK_EQ_INT(m_BallHits, 1);
    CHECK_EQ_INT(m_Score, score);
    Boss_End();
}

TEST(yuki_snowballs_only_sound_when_shot)
{
    BOSS_FIGHT *const fight = M_BeginBalls();
    BOSS_BALL *const ball = &fight->balls.balls[0];
    ball->flag = 1;
    ball->current = (MATH16_VECTOR) { 1000, 1000 };
    ball->sprite = 216;
    ball->hp = 5;
    const unsigned hits = m_Effects[AUDIO_EFFECT_HIT];
    const unsigned sounds = m_Effects[AUDIO_EFFECT_INVINCIBLE_HIT];
    m_BallDamage = 255;
    M_Run(1);
    CHECK_EQ_INT(ball->flag, 1);
    CHECK_EQ_INT(ball->hp, 5);
    CHECK_EQ_INT(ball->damaged, 0);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_HIT], hits);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_INVINCIBLE_HIT], sounds + 1);
    Boss_End();
}

TEST(snowballs_free_16_pixels_off_the_playfield)
{
    BOSS_FIGHT *const fight = M_BeginBalls();
    const MATH16_VECTOR at[8] = {
        { -256, 1000 },           { -255, 1000 },
        { 384 * 16 + 256, 1000 }, { 384 * 16 + 255, 1000 },
        { 1000, -256 },           { 1000, -255 },
        { 1000, 368 * 16 + 256 }, { 1000, 368 * 16 + 255 },
    };
    for (unsigned i = 0; i < 8; i++) {
        fight->balls.balls[i].flag = 1;
        fight->balls.balls[i].current = at[i];
        fight->balls.balls[i].sprite = 216;
    }
    M_Run(1);
    for (unsigned i = 0; i < 8; i++) {
        CHECK_EQ_INT(fight->balls.balls[i].flag, i % 2);
    }
    Boss_End();
}

TEST(snowballs_hit_the_player_within_8_pixels)
{
    BOSS_FIGHT *const fight = M_BeginBalls();
    BOSS_BALL *const ball = &fight->balls.balls[0];
    ball->flag = 1;
    ball->sprite = 216;
    ball->current.x = Math16_Wrap(m_Input.player.x + 128);
    ball->current.y = Math16_Wrap(m_Input.player.y - 128);
    m_PlayerHit = false;
    M_Run(1);
    CHECK(m_PlayerHit);
    ball->current.x = Math16_Wrap(m_Input.player.x + 129);
    ball->current.y = m_Input.player.y;
    m_PlayerHit = false;
    M_Run(1);
    CHECK(!m_PlayerHit);
    Boss_End();
}

TEST(snowballs_draw_animated_white_when_damaged_and_decay_still)
{
    BOSS_FIGHT *const fight = M_BeginBalls();
    static const BFNT_PATTERN_BANK bank = { .width = 32, .count = 256 };
    BFNT_PATTERN_IMAGE patterns[256] = {};
    for (uint16_t i = 0; i < 256; i++) {
        patterns[i] = (BFNT_PATTERN_IMAGE) { &bank, i };
    }
    M_Run(128);
    CHECK_EQ_INT(fight->mai_yuki.custom, BOSS_CUSTOM_BALLS);
    BOSS_BALL *const ball = &fight->balls.balls[0];
    ball->flag = 1;
    ball->current = (MATH16_VECTOR) { 1000, -32 };
    ball->sprite = 212;
    ball->age = 6;
    ball->damaged = 1;
    m_Tiny = 0;
    CHECK(IS_OK(Boss_DrawCustomBullets(patterns, -1)));
    CHECK_EQ_INT(m_Tiny, 1);
    CHECK_EQ_INT(m_TinyImage, 212 + 2 + 8);
    CHECK_EQ_INT(m_TinyAt.x, 1000 / 16 + 16);
    CHECK_EQ_INT(m_TinyAt.y, 400 - 2);
    CHECK_EQ_INT(ball->damaged, 0);
    ball->sprite = 225;
    ball->damaged = 1;
    CHECK(IS_OK(Boss_DrawCustomBullets(patterns, -1)));
    CHECK_EQ_INT(m_TinyImage, 225);
    CHECK_EQ_INT(ball->damaged, 1);
    Boss_End();
}

// The runner keeps the fight right after its eight-byte view.
static BOSS_FIGHT *M_YumekoFight(void)
{
    static_assert(sizeof(BOSS) == 8 && _Alignof(BOSS_FIGHT) <= 4);
    return (BOSS_FIGHT *)((char *)g_Boss + sizeof(BOSS));
}

// Begins Stage 5 at Normal after a midboss that last attacked or flew,
// and runs her HP fill, slide and entrance.
static BOSS_FIGHT *M_BeginYumekoAfter(const bool attacking)
{
    M_BeginStage(STAGE_FIVE, 1);
    m_MidbossAttacking = attacking;
    M_Run(111 + 64);
    CHECK_EQ_INT(Boss_GetPhase(), 2);
    return M_YumekoFight();
}

static BOSS_FIGHT *M_BeginYumeko(void)
{
    return M_BeginYumekoAfter(false);
}

// Runs frames frames with damage on the first damaged of them.
static void M_RunDamaged(const unsigned damaged, const unsigned frames)
{
    m_Damage = 255;
    M_Run(damaged);
    m_Damage = 0;
    M_Run(frames - damaged);
}

TEST(yumeko_fills_8300_and_slides_in_under_the_rising_gate)
{
    M_BeginStage(STAGE_FIVE, 1);
    BOSS_FIGHT *const fight = M_YumekoFight();
    M_Run(1);
    CHECK_EQ_INT(m_Hp, 8300);
    CHECK_EQ_INT(m_Bullets.gather_template.radius, 64 * 16);
    CHECK_EQ_INT(fight->partner.current.y, 64 * 16 - 16);
    CHECK_EQ_INT(fight->yumeko.sword_interval, 10);
    CHECK_EQ_INT(fight->yumeko.laser_interval, 32);
    M_Run(109);
    CHECK_EQ_INT(Boss_GetPhase(), BOSS_PHASE_HP_FILL);
    CHECK_EQ_INT(fight->state.sprite, 188);
    M_Run(1);
    CHECK_EQ_INT(Boss_GetPhase(), BOSS_PHASE_ENTRANCE);
    CHECK_EQ_INT(fight->state.current.x, 192 * 16);
    CHECK_EQ_INT(fight->state.sprite, 180);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_BOMB], 1);
    CHECK_EQ_INT(m_GateHits, 97);
    CHECK_EQ_INT(fight->partner.current.y, -528);
    CHECK_EQ_INT(g_Boss->bombing_background, BOSS_BACKGROUND_YUMEKO);
    M_Run(64);
    CHECK_EQ_INT(Boss_GetPhase(), 2);
    CHECK(fight->yumeko.swords_drawn);
    Boss_End();
}

TEST(yumeko_fans_17_twirling_swords_from_a_48_pixel_circle)
{
    BOSS_FIGHT *const fight = M_BeginYumeko();
    M_Run(34);
    CHECK_EQ_INT(m_Circles, 1);
    CHECK_EQ_INT(m_CircleColor, 9);
    CHECK_EQ_INT(m_CircleAt.y, Math16_PolarY(64 * 16, 48 * 16, 0x70));
    const BOSS_SWORD *const sword = &fight->swords.swords[0];
    const bool mirrored = sword->angle == 0x10;
    CHECK(mirrored || sword->angle == 0x70);
    CHECK_EQ_INT(sword->speed, 80);
    CHECK_EQ_INT(sword->twirl, 47);
    CHECK_EQ_INT(sword->sprite, mirrored ? 193 + 2 + 2 : 193 + 14 + 2);
    M_Run(32);
    CHECK_EQ_INT(m_Circles, 17);
    CHECK_EQ_INT(fight->state.mode, 0);
    CHECK_EQ_INT(fight->swords.swords[1].sprite, mirrored ? 198 : 208);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_PATTERN_FIRE], 0);
    M_Run(15);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_PATTERN_FIRE], 1);
    CHECK_EQ_INT(sword->sprite, mirrored ? 195 : 207);
    const MATH16_VECTOR at = sword->current;
    M_Run(1);
    CHECK_EQ_INT(sword->current.x - at.x, Math16_ToVector(80, sword->angle).x);
    Boss_End();
}

TEST(yumeko_wave_times_out_after_20_patterns_without_a_bonus)
{
    BOSS_FIGHT *const fight = M_BeginYumeko();
    M_Run(66 + 64);
    CHECK_EQ_INT(fight->yumeko.pattern, 1);
    M_Run(2740 - 66 - 64 - 1);
    CHECK_EQ_INT(Boss_GetPhase(), 2);
    M_Run(1);
    CHECK_EQ_INT(Boss_GetPhase(), 3);
    CHECK_EQ_INT(m_Score, 0);
    CHECK_EQ_INT(m_Clears, 0);
    CHECK_EQ_INT(m_Hp, 7500);
    Boss_End();
}

TEST(yumeko_aimed_swords_speed_up_at_stale_angles_below_600_hp)
{
    BOSS_FIGHT *const fight = M_BeginYumekoAfter(true);
    M_RunDamaged(4, 4);
    CHECK_EQ_INT(Boss_GetPhase(), 3);
    CHECK_EQ_INT(m_Score, 10000);
    CHECK_EQ_INT(m_Clears, 1);
    M_Run(1);
    CHECK_EQ_INT(Boss_GetPhase(), 4);
    M_Run(16);
    CHECK_EQ_INT(m_Bullets.template.pattern, 84);
    CHECK_EQ_INT(m_Bullets.template.spawn_type, 0x12);
    CHECK_EQ_INT(fight->swords.template.speed, 76);
    m_Fires = 0;
    M_RunDamaged(5, 15);
    CHECK_EQ_INT(m_Fires, 0);
    CHECK_EQ_INT(fight->yumeko.round, 0);
    M_Run(1);
    CHECK_EQ_INT(fight->yumeko.round, 1);
    CHECK_EQ_INT(fight->yumeko.sword_interval, 8);
    CHECK_EQ_INT(fight->yumeko.volley_frames, 48);
    CHECK_EQ_INT(m_Clears, 2);
    M_Run(2);
    CHECK_EQ_INT(m_Fires, 2);
    CHECK_EQ_INT(m_Fired[0].angle, 0);
    CHECK_EQ_INT(m_Fired[1].angle, 1);
    CHECK_EQ_INT(m_Fired[0].origin.x, 160 * 16);
    CHECK_EQ_INT(m_Fired[0].origin.y, 48 * 16);
    CHECK_EQ_INT(m_Fired[1].origin.x, 224 * 16);
    Boss_End();
}

// Runs until the phase starts, with damage on every frame when damaged.
static void M_RunToPhase(const uint8_t phase, const bool damaged)
{
    m_Damage = damaged ? 255 : 0;
    for (unsigned i = 0; i < 4000 && Boss_GetPhase() != phase; i++) {
        M_Run(1);
    }
    m_Damage = 0;
    CHECK_EQ_INT(Boss_GetPhase(), phase);
}

// Begins Stage 5 at rank and damages Yumeko up to her laser swords.
static BOSS_FIGHT *M_BeginLaserSwords(const uint8_t rank)
{
    M_BeginStage(STAGE_FIVE, rank);
    M_RunToPhase(2, false);
    M_RunToPhase(6, true);
    M_RunToPhase(7, false);
    return M_YumekoFight();
}

// The first sword from slot after on that was added this frame and has
// twirled once, or -1.
static int M_NewSword(const BOSS_FIGHT *const fight, const size_t after)
{
    for (size_t i = after; i < 63; i++) {
        const BOSS_SWORD *const sword = &fight->swords.swords[i];
        if (sword->flag == 1 && sword->twirl == 31) {
            return (int)i;
        }
    }
    return -1;
}

TEST(yumeko_laser_swords_aim_a_laser_and_two_swords_every_32_frames)
{
    BOSS_FIGHT *const fight = M_BeginLaserSwords(1);
    CHECK_EQ_INT(fight->state.current.x, 192 * 16);
    CHECK_EQ_INT(fight->state.current.y, 64 * 16);
    M_Run(16);
    CHECK_EQ_INT(m_Bullets.template.pattern, 116);
    CHECK_EQ_INT(m_Bullets.template.spawn_type, 0x12);
    CHECK_EQ_INT(m_Bullets.template.speed, 96);
    CHECK_EQ_INT(m_Lasers.template.speed, 100);
    CHECK_EQ_INT(m_Lasers.template.width, 6);
    CHECK_EQ_INT(m_Lasers.template.color, 8);
    CHECK_EQ_INT(m_Lasers.template.active_age, 28);
    CHECK_EQ_INT(fight->swords.template.twirl, 32);
    CHECK_EQ_INT(fight->swords.template.speed, 76);
    CHECK_EQ_INT(fight->yumeko.volley_frames, 32);
    CHECK_EQ_INT(fight->yumeko.laser_interval, 32);
    memset(fight->swords.swords, 0, sizeof(fight->swords.swords));
    m_LaserCount = 0;
    m_Fires = 0;
    M_Run(16);
    CHECK_EQ_INT(m_LaserCount, 1);
    CHECK_EQ_INT(m_Fires, 0);
    const MATH16_VECTOR origin = m_Lasers.template.origin;
    CHECK_EQ_INT(origin.y, 32 * 16);
    CHECK(origin.x >= 64 * 16 && origin.x < 320 * 16);
    const MATH16_VECTOR player = m_Input.player;
    const uint8_t aim = Math16_AngleAbs32(
        (int16_t)(player.y - origin.y), (int16_t)(player.x - origin.x));
    CHECK_EQ_INT(m_LaserAngles[0], aim);
    int slot = -1;
    for (int i = 0; i < 2; i++) {
        slot = M_NewSword(fight, (size_t)(slot + 1));
        CHECK(slot >= 0);
        const BOSS_SWORD *const sword = &fight->swords.swords[slot];
        CHECK_EQ_INT(sword->speed, 76);
        CHECK(sword->current.y >= 0 && sword->current.y < 96 * 16);
        CHECK(sword->current.x >= 16 * 16 && sword->current.x < 368 * 16);
    }
    CHECK_EQ_INT(M_NewSword(fight, (size_t)(slot + 1)), -1);
    M_Run(32);
    CHECK_EQ_INT(m_LaserCount, 2);
    CHECK_EQ_INT(m_Fires, 2);
    CHECK_EQ_INT(m_Fired[0].pattern, 116);
    CHECK_EQ_INT(m_Fired[0].origin.x, 160 * 16);
    CHECK_EQ_INT(m_Fired[0].origin.y, 48 * 16);
    CHECK_EQ_INT(m_Fired[1].origin.x, 224 * 16);
    m_Fires = 0;
    M_Run(31);
    CHECK_EQ_INT(m_Fires, 30);
    Boss_End();
}

TEST(yumeko_laser_swords_speed_up_below_500_hp_with_a_short_lunatic_volley)
{
    static const uint8_t intervals[4] = { 34, 28, 20, 20 };
    static const uint8_t volleys[4] = { 40, 48, 52, 48 };
    for (uint8_t rank = 0; rank < 4; rank++) {
        BOSS_FIGHT *const fight = M_BeginLaserSwords(rank);
        const BOSS_STATE *const state = &fight->state;
        M_Run(32);
        const unsigned clears = m_Clears;
        m_Damage = 255;
        while (state->hp - state->end_hp >= 500) {
            M_Run(1);
        }
        m_Damage = 0;
        CHECK_EQ_INT(fight->yumeko.round, 0);
        M_Run(1);
        CHECK_EQ_INT(Boss_GetPhase(), 7);
        CHECK_EQ_INT(fight->yumeko.round, 1);
        CHECK_EQ_INT(fight->yumeko.laser_interval, intervals[rank]);
        CHECK_EQ_INT(fight->yumeko.volley_frames, volleys[rank]);
        CHECK_EQ_INT(m_Clears, clears + 1);
        Boss_End();
    }
}

TEST(yumeko_sweeps_swords_down_then_bursts_four_times_then_at_stale_angles)
{
    BOSS_FIGHT *const fight = M_BeginLaserSwords(1);
    M_RunToPhase(8, true);
    M_Run(16);
    CHECK_EQ_INT(m_Bullets.template.pattern, 52);
    CHECK_EQ_INT(m_Bullets.template.spawn_type, 0x10);
    CHECK_EQ_INT(m_Bullets.template.group, BULLET_SPREAD);
    CHECK_EQ_INT(m_Bullets.template.spread, 5);
    CHECK_EQ_INT(m_Bullets.template.spread_delta, 16);
    CHECK_EQ_INT(m_Bullets.template.speed, 128);
    CHECK_EQ_INT(fight->swords.template.twirl, 32);
    CHECK_EQ_INT(fight->swords.template.speed, 64);
    CHECK_EQ_INT(fight->yumeko.angle_a, 30);
    const int16_t row = fight->partner.current.y;
    CHECK(row >= 0 && row < 32 * 16);
    const int rows = (376 * 16 - row + 479) / 480;
    memset(fight->swords.swords, 0, sizeof(fight->swords.swords));
    M_Run(16);
    for (int i = 0; i < rows; i++) {
        const int slot = M_NewSword(fight, 0);
        CHECK(slot >= 0);
        const BOSS_SWORD *const sword = &fight->swords.swords[slot];
        CHECK_EQ_INT(sword->current.x, i % 2 == 0 ? 16 * 16 : 368 * 16);
        CHECK_EQ_INT(sword->current.y, row + i * 480);
        CHECK_EQ_INT(sword->angle, i % 2 == 0 ? 0 : 0x80);
        CHECK_EQ_INT(sword->speed, 64);
        CHECK_EQ_INT(fight->yumeko.round, i == rows - 1 ? 1 : 0);
        if (i < rows - 1) {
            M_Run(8);
        }
    }
    const MATH16_VECTOR origin = fight->state.current;
    const MATH16_VECTOR player = m_Input.player;
    const uint8_t aim = Math16_AngleAbs32(
        (int16_t)(player.y - origin.y), (int16_t)(player.x - origin.x));
    m_Fires = 0;
    const unsigned volleys = m_Effects[AUDIO_EFFECT_VOLLEY];
    M_Run(4 * 48);
    CHECK_EQ_INT(m_Fires, 48);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_VOLLEY], volleys + 4);
    for (unsigned i = 0; i < 48; i++) {
        CHECK_EQ_INT(m_Fired[i].speed, 16 + 8 * (i % 12));
        CHECK_EQ_INT(m_Fired[i].angle, aim);
    }
    M_Run(4);
    CHECK_EQ_INT(fight->yumeko.round, 0);
    CHECK_EQ_INT(m_Fires, 48);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_VOLLEY], volleys + 5);
    CHECK_EQ_INT(m_Bullets.template.speed, 8);
    M_Run(4);
    const int slot = M_NewSword(fight, 0);
    CHECK(slot >= 0);
    CHECK_EQ_INT(fight->swords.swords[slot].angle, rows % 2 == 0 ? 0 : 0x80);
    while (fight->yumeko.round == 0) {
        M_Run(1);
    }
    m_Input.player.x = 0;
    while (m_Fires == 48) {
        M_Run(1);
    }
    CHECK_EQ_INT(m_Fired[48].speed, 16);
    CHECK_EQ_INT(m_Fired[48].angle, aim);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_VOLLEY], volleys + 5);
    M_Run(4 * 12);
    CHECK_EQ_INT(m_Fires, 61);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_VOLLEY], volleys + 6);
    CHECK(m_Fired[60].angle != aim);
    Boss_End();
}

TEST(swords_hit_the_player_within_7_pixels_and_decay_when_cleared)
{
    BOSS_FIGHT *const fight = M_BeginYumeko();
    memset(&fight->swords, 0, sizeof(fight->swords));
    fight->yumeko.pattern = 5;
    fight->state.phase = 8;
    fight->state.phase_frame = 100;
    BOSS_SWORD *const sword = &fight->swords.swords[2];
    sword->flag = 1;
    sword->sprite = 200;
    sword->current.x = Math16_Wrap(m_Input.player.x + 112);
    sword->current.y = Math16_Wrap(m_Input.player.y - 112);
    m_PlayerHit = false;
    M_Run(1);
    CHECK(m_PlayerHit);
    CHECK_EQ_INT(sword->flag, 2);
    sword->velocity = (MATH16_VECTOR) { 9, -9 };
    M_Run(1);
    CHECK_EQ_INT(sword->sprite, 225);
    CHECK_EQ_INT(sword->velocity.x, 4);
    CHECK_EQ_INT(sword->velocity.y, -4);
    M_Run(15);
    CHECK_EQ_INT(sword->sprite, 228);
    M_Run(1);
    CHECK_EQ_INT(sword->flag, 0);
    BOSS_SWORD *const other = &fight->swords.swords[3];
    other->flag = 1;
    other->twirl = 5;
    other->current = (MATH16_VECTOR) { 100 * 16, 100 * 16 };
    m_Bullets.clear_time = 3;
    M_Run(1);
    CHECK_EQ_INT(other->flag, 2);
    CHECK_EQ_INT(other->twirl, 0);
    Boss_End();
}

TEST(yumeko_final_ring_fires_74_mirrored_rings_and_times_out_unbonused)
{
    BOSS_FIGHT *const fight = M_BeginYumeko();
    fight->state.phase = 10;
    fight->state.phase_frame = 0;
    fight->state.phase_state = 0;
    M_Run(16);
    CHECK_EQ_INT(m_Bullets.template.spread, 18);
    CHECK_EQ_INT(m_Bullets.template.special_motion, BULLET_TURN);
    CHECK_EQ_INT(m_SpecialControl, 2);
    m_Fires = 0;
    M_Run(16);
    CHECK_EQ_INT(m_Fires, 1);
    CHECK(m_FiredSpecial[0]);
    CHECK_EQ_INT(m_Fired[0].angle, 0);
    CHECK_EQ_INT(m_SpecialAngle, 0xc0);
    M_Run(16);
    CHECK_EQ_INT(m_Fired[1].angle, 0x80 - 1);
    CHECK_EQ_INT(m_SpecialAngle, 0x40);
    M_Run(1200 - 48);
    CHECK_EQ_INT(m_Fires, 74);
    CHECK_EQ_INT(Boss_GetPhase(), BOSS_PHASE_EXPLODE_SMALL);
    CHECK_EQ_INT(fight->state.phase_state, 0);
    CHECK(!fight->yumeko.swords_drawn);
    Boss_End();
}

TEST(yumeko_draws_the_clipped_gate_swords_and_fills_below_the_backdrop)
{
    BOSS_FIGHT *const fight = M_BeginYumeko();
    static const BFNT_PATTERN_BANK bank = { .width = 32, .count = 256 };
    BFNT_PATTERN_IMAGE patterns[256] = {};
    for (uint16_t i = 0; i < 256; i++) {
        patterns[i] = (BFNT_PATTERN_IMAGE) { &bank, i };
    }
    memset(&fight->swords, 0, sizeof(fight->swords));
    BOSS_SWORD *const sword = &fight->swords.swords[0];
    sword->flag = 2;
    sword->sprite = 226;
    sword->current = (MATH16_VECTOR) { 1000, -32 };
    m_Tiny = 0;
    CHECK(IS_OK(Boss_DrawCustomBullets(patterns, -1)));
    CHECK_EQ_INT(m_Tiny, 1);
    CHECK_EQ_INT(m_TinyImage, 226);
    CHECK_EQ_INT(m_TinyAt.x, 1000 / 16 + 16);
    CHECK_EQ_INT(m_TinyAt.y, 400 - 2);
    BOSS_TILES tiles = BOSS_TILES_NONE;
    bool palette_changed = false;
    CHECK(IS_OK(Boss_DrawBackground(
        BOSS_BACKGROUND_YUMEKO, patterns, m_Input.frame, &tiles,
        &palette_changed)));
    CHECK_EQ_INT(m_RowsTop, 208);
    CHECK_EQ_INT(m_RowsCount, 176);
    CHECK_EQ_INT(m_RowsColor, 1);
    Boss_End();
}

// The particle cels at global patterns 172..175 and a white bank for the
// rest.
static BFNT_PATTERN_IMAGE m_ShinkiPatterns[256];

static BOSS_FIGHT *M_BeginShinki(const CHARACTER character)
{
    static uint8_t bytes[4 * 160];
    static const BFNT_PATTERN_BANK particles = {
        .width = 16,
        .height = 16,
        .count = 4,
        .bytes = bytes,
    };
    static const BFNT_PATTERN_BANK bank = { .width = 32, .count = 256 };
    for (uint16_t i = 0; i < 256; i++) {
        m_ShinkiPatterns[i] = (BFNT_PATTERN_IMAGE) { &bank, i };
    }
    for (uint16_t i = 0; i < 4; i++) {
        m_ShinkiPatterns[172 + i] = (BFNT_PATTERN_IMAGE) { &particles, i };
    }
    static const int16_t wing_radii[CHARACTER_COUNT] = {
        50 * 16,
        35 * 16,
        45 * 16,
        50 * 16,
    };
    Session_BeginNormal(character);
    Palette_SetColor(0, 0x10, 0x20, 0x30);
    M_BeginStage(STAGE_SIX, 1);
    m_WingRadius = wing_radii[character];
    m_Lasers.template.width = 6;
    m_Lasers.template.color = 7;
    M_Run(1);
    return M_Fight();
}

// Runs until the phase starts, hitting hard on the way only when damaged;
// returns the frames that took.
static unsigned M_RunToShinkiPhase(const uint8_t phase, const bool damaged)
{
    unsigned frames = 0;
    while (Boss_GetPhase() < phase && frames < 20000) {
        m_Damage = damaged ? 255 : 0;
        M_Run(1);
        frames++;
    }
    m_Damage = 0;
    CHECK_EQ_INT(Boss_GetPhase(), phase);
    return frames;
}

static void M_DrawShinki(void)
{
    BOSS_TILES tiles = BOSS_TILES_ALL;
    bool palette_changed = false;
    CHECK(IS_OK(Boss_DrawBackground(
        BOSS_BACKGROUND_SHINKI, m_ShinkiPatterns, m_Input.frame, &tiles,
        &palette_changed)));
    CHECK_EQ_INT(tiles, BOSS_TILES_NONE);
}

TEST(shinki_fills_hp_for_192_frames_and_blackens_color_0_in_her_entrance)
{
    M_BeginShinki(CHARACTER_REIMU);
    CHECK_EQ_INT(m_Hp, 22800);
    CHECK_EQ_INT(m_Bullets.gather_template.radius, 64 * 16);
    M_Run(190);
    CHECK_EQ_INT(Boss_GetPhase(), BOSS_PHASE_HP_FILL);
    M_DrawShinki();
    CHECK_EQ_INT(m_BackdropsDrawn, 1);
    CHECK_EQ_INT(m_RowsTop, 312);
    CHECK_EQ_INT(m_RowsCount, 72);
    CHECK_EQ_INT(m_RowsColor, 1);
    M_Run(1);
    CHECK_EQ_INT(Boss_GetPhase(), BOSS_PHASE_ENTRANCE);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_BOMB], 1);
    CHECK_EQ_INT(g_Boss->bombing_background, BOSS_BACKGROUND_SHINKI);
    M_Run(31);
    CHECK_EQ_INT(g_Palette->colors[0][2], 0x30);
    M_Run(1);
    CHECK_EQ_INT(g_Palette->colors[0][0], 0);
    CHECK_EQ_INT(g_Palette->colors[0][2], 0);
    M_DrawShinki();
    CHECK_EQ_INT(m_MaskColor, 15);
    CHECK_EQ_INT(m_RowsTop, 16);
    CHECK_EQ_INT(m_RowsCount, 368);
    M_Run(31);
    CHECK_EQ_INT(Boss_GetPhase(), BOSS_PHASE_ENTRANCE);
    M_Run(1);
    CHECK_EQ_INT(Boss_GetPhase(), 2);
    Boss_End();
}

TEST(shinki_fires_eight_faster_curving_rings_after_her_charge)
{
    M_BeginShinki(CHARACTER_REIMU);
    M_RunToShinkiPhase(2, false);
    m_Fires = 0;
    M_Run(2);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_GATHER], 1);
    CHECK_EQ_INT(m_Bullets.template.speed, 60);
    CHECK_EQ_INT(m_Bullets.template.pattern, 48);
    M_Run(29);
    CHECK_EQ_INT(m_Fires, 0);
    M_Run(29);
    CHECK_EQ_INT(m_Fires, 8);
    CHECK(m_FiredSpecial[0]);
    CHECK_EQ_INT(m_Fired[0].pattern, 45);
    CHECK_EQ_INT(m_Fired[0].spread, 16);
    CHECK_EQ_INT(m_Fired[0].group, BULLET_RING);
    CHECK_EQ_INT(m_Fired[0].special_motion, BULLET_EXACT_LINEAR);
    CHECK_EQ_INT(m_Fired[0].speed, 32);
    CHECK_EQ_INT(m_Fired[7].speed, 32 + 7 * 8);
    const uint8_t turn = (uint8_t)(m_Fired[1].angle - m_Fired[0].angle);
    CHECK(turn == 2 || turn == 254);
    CHECK_EQ_INT(
        (uint8_t)(m_Fired[7].angle - m_Fired[0].angle), (uint8_t)(turn * 7));
    CHECK_EQ_INT(Boss_GetPhaseFrame(), 0);
    Boss_End();
}

TEST(shinki_ends_her_first_wave_by_hp_and_opens_the_second_with_kunai)
{
    M_BeginShinki(CHARACTER_REIMU);
    M_RunToShinkiPhase(2, false);
    m_Score = 0;
    M_RunToShinkiPhase(3, true);
    CHECK_EQ_INT(m_Score, 10000);
    CHECK_EQ_INT(m_Hp, 20600);
    m_Fires = 0;
    M_Run(32);
    CHECK_EQ_INT(m_Fires, 2);
    CHECK_EQ_INT(m_Fired[0].pattern, 52);
    CHECK_EQ_INT(m_Fired[1].pattern, 116);
    CHECK_EQ_INT(m_Fired[1].origin.x - m_Fired[0].origin.x, 32 * 16);
    CHECK_EQ_INT(m_Fired[0].group, BULLET_RANDOM_SPEED);
    CHECK_EQ_INT(m_Fired[0].spread, 3);
    Boss_End();
}

TEST(shinki_sweeps_six_lasers_into_wings_that_widen_her_hitbox)
{
    BOSS_FIGHT *const fight = M_BeginShinki(CHARACTER_MARISA);
    M_RunToShinkiPhase(4, true);
    M_RunToShinkiPhase(5, false);
    m_Fires = 0;
    M_Run(16);
    static const uint8_t angles[6] = { 0x50, 0x48, 0x40, 0x40, 0x38, 0x30 };
    for (int i = 0; i < 6; i++) {
        CHECK_EQ_INT(m_Lasers.slots[i].state, LASER_WAIT_TO_GROW);
        CHECK_EQ_INT(m_Lasers.slots[i].angle, angles[i]);
        CHECK_EQ_INT(m_Lasers.slots[i].grow_width, 6);
        CHECK_EQ_INT(m_Lasers.slots[i].color, 7);
    }
    unsigned sweep = 0;
    while (m_Lasers.slots[2].angle < 0x80 && sweep < 200) {
        M_Run(1);
        sweep++;
    }
    CHECK(sweep == 127 || sweep == 128);
    CHECK_EQ_INT(m_Lasers.slots[0].angle, 0x90);
    CHECK_EQ_INT(m_Lasers.slots[5].angle, 0xf0);
    CHECK_EQ_INT(g_Palette->tone, 100 + 63);
    CHECK_EQ_INT(m_Fires, 0);
    M_Run(1);
    CHECK_EQ_INT(m_Fires, 50);
    CHECK_EQ_INT(m_Lasers.slots[0].state, LASER_GROW);
    CHECK_EQ_INT(m_Shake, 8);
    for (unsigned i = 0; i < 50 && i < 64; i++) {
        CHECK(m_Fired[i].angle >= 0x10 && m_Fired[i].angle < 0x70);
        CHECK(m_Fired[i].speed >= 24 && m_Fired[i].speed < 88);
    }
    M_Run(7);
    CHECK_EQ_INT(Boss_GetPhase(), 5);
    M_Run(1);
    CHECK_EQ_INT(Boss_GetPhase(), 6);
    CHECK_EQ_INT(m_Lasers.slots[5].state, LASER_SHRINK);
    CHECK_EQ_INT(g_Palette->tone, 100);
    CHECK_EQ_INT(fight->hit_radius.x, 35 * 16);
    Boss_End();
}

TEST(shinki_orbs_shrink_from_a_cloud_then_hit_the_player_and_decay)
{
    BOSS_FIGHT *const fight = M_BeginShinki(CHARACTER_REIMU);
    M_RunToShinkiPhase(4, true);
    M_RunToShinkiPhase(6, false);
    M_Run(136);
    const BOSS_ORB *const orb = &fight->orbs.orbs[0];
    CHECK_EQ_INT(orb->flag, 1);
    CHECK_EQ_INT(orb->sprite, 200);
    CHECK_EQ_INT(orb->cloud_radius, 48 * 16 - 32);
    CHECK(orb->current.y >= 512 && orb->current.y < 1536);
    CHECK_EQ_INT(orb->velocity.x, 0);
    CHECK(orb->velocity.y >= 48 && orb->velocity.y < 80);
    M_Run(15);
    CHECK_EQ_INT(orb->flag, 1);
    CHECK_EQ_INT(orb->cloud_radius, 256);
    const MATH16_VECTOR at = orb->current;
    m_Input.player = (MATH16_VECTOR) { at.x + 128, at.y + orb->velocity.y };
    m_PlayerHit = false;
    M_Run(1);
    CHECK_EQ_INT(orb->current.y, at.y + orb->velocity.y);
    CHECK(m_PlayerHit);
    CHECK_EQ_INT(orb->flag, 3);
    const int16_t speed = orb->velocity.y;
    M_Run(1);
    CHECK_EQ_INT(orb->sprite, 204);
    CHECK_EQ_INT(orb->velocity.y, speed / 2);
    M_Run(16);
    CHECK_EQ_INT(orb->flag, 0);
    Boss_End();
}

TEST(shinki_curve_bullets_write_the_orb_template_in_the_shared_slots)
{
    BOSS_FIGHT *const fight = M_BeginShinki(CHARACTER_REIMU);
    M_RunToShinkiPhase(4, true);
    M_RunToShinkiPhase(6, false);
    M_RunToShinkiPhase(7, true);
    m_Curves = 0;
    m_Fires = 0;
    M_Run(128);
    CHECK_EQ_INT(m_Curves, 0);
    CHECK_EQ_INT(m_Fires, 2);
    CHECK_EQ_INT(m_Fired[0].angle, 0x68);
    CHECK_EQ_INT(m_Fired[1].angle, 0x18);
    CHECK_EQ_INT(m_Fired[0].spread, 6);
    M_Run(16);
    CHECK_EQ_INT(m_Curves, 1);
    CHECK_EQ_INT(fight->orbs.template.sprite, 11);
    CHECK_EQ_INT(fight->orbs.template.speed, 64);
    CHECK_EQ_INT(fight->orbs.template.angle % 0x40, 0);
    M_Run(48);
    CHECK_EQ_INT(m_Curves, 2);
    Boss_End();
}

TEST(shinki_loses_only_one_hp_a_frame_to_bombs_in_her_late_wing_phases)
{
    BOSS_FIGHT *const fight = M_BeginShinki(CHARACTER_REIMU);
    M_RunToShinkiPhase(4, true);
    M_RunToShinkiPhase(6, false);
    M_RunToShinkiPhase(8, true);
    M_RunToShinkiPhase(9, false);
    const SHOT_BOMB bomb = {};
    m_Input.bomb = &bomb;
    const int16_t hp = m_Hp;
    M_Run(1);
    CHECK_EQ_INT(m_Hp, hp - 1);
    m_Damage = 255;
    for (int i = 0; i < 100; i++) {
        M_Run(1);
    }
    CHECK_EQ_INT(m_Hp, hp - 101);
    fight->state.hp = 8000;
    M_Run(1);
    CHECK_EQ_INT(m_Hp, 7999);
    CHECK_EQ_INT(Boss_GetPhase(), 9);
    m_Input.bomb = nullptr;
    M_Run(1);
    CHECK_EQ_INT(Boss_GetPhase(), 10);
    Boss_End();
}

TEST(shinki_devil_spawns_four_column_lasers_once_her_hp_falls_to_5600)
{
    BOSS_FIGHT *const fight = M_BeginShinki(CHARACTER_REIMU);
    M_RunToShinkiPhase(4, true);
    M_RunToShinkiPhase(6, false);
    M_RunToShinkiPhase(8, true);
    M_RunToShinkiPhase(9, false);
    M_RunToShinkiPhase(10, true);
    memset(m_Lasers.slots, 0, sizeof(m_Lasers.slots));
    m_Fires = 0;
    M_Run(192);
    CHECK_EQ_INT(m_Fires, 4);
    CHECK_EQ_INT(m_Fired[0].spread, 1);
    CHECK_EQ_INT(m_Fired[0].speed, 112);
    CHECK_EQ_INT(m_Fired[0].origin.x - m_Fired[3].origin.x, 3 * 64 * 16);
    CHECK_EQ_INT(m_Lasers.slots[0].state, LASER_FREE);
    fight->state.hp = 5600;
    M_Run(1);
    for (int i = 0; i < 4; i++) {
        CHECK_EQ_INT(m_Lasers.slots[i].state, LASER_WAIT_TO_GROW);
        CHECK_EQ_INT(m_Lasers.slots[i].angle, 0x40);
        CHECK_EQ_INT(m_Lasers.slots[i].color, 14);
        CHECK_EQ_INT(m_Lasers.slots[i].grow_width, 6);
    }
    CHECK_EQ_INT(
        m_Lasers.slots[0].origin.x - m_Lasers.slots[3].origin.x, 3 * 64 * 16);
    CHECK_EQ_INT(m_Lasers.slots[0].origin.x - fight->state.current.x, 96 * 16);
    M_Run(62);
    CHECK_EQ_INT(m_Lasers.slots[0].state, LASER_WAIT_TO_GROW);
    M_Run(1);
    CHECK_EQ_INT(m_Lasers.slots[0].state, LASER_GROW);
    CHECK_EQ_INT(fight->shinki.laser_delay, 65);
    Boss_End();
}

TEST(shinki_final_phase_keeps_the_flash_frames_and_times_out_without_bonus)
{
    BOSS_FIGHT *const fight = M_BeginShinki(CHARACTER_YUUKA);
    M_RunToShinkiPhase(4, true);
    M_RunToShinkiPhase(6, false);
    M_RunToShinkiPhase(8, true);
    M_RunToShinkiPhase(9, false);
    M_RunToShinkiPhase(10, true);
    M_RunToShinkiPhase(11, true);
    CHECK_EQ_INT(m_Shake, 16);
    M_RunToShinkiPhase(12, false);
    CHECK_EQ_INT(Boss_GetPhaseFrame(), 17);
    CHECK_EQ_INT(fight->hit_radius.x, 24 * 16);
    CHECK_EQ_INT(g_Palette->colors[0][0], 0x60);
    CHECK_EQ_INT(g_Palette->colors[0][2], 0);
    M_DrawShinki();
    CHECK_EQ_INT(m_RowsTop, 16);
    CHECK_EQ_INT(m_RowsCount, 240);
    CHECK_EQ_INT(m_MonoColor, 6);
    M_Run(3000 - 18);
    CHECK_EQ_INT(Boss_GetPhase(), 12);
    M_Run(1);
    CHECK_EQ_INT(Boss_GetPhase(), BOSS_PHASE_EXPLODE_SMALL);
    CHECK_EQ_INT(fight->state.phase_state, 0);
    Boss_End();
}

TEST(shinki_corridor_starts_a_particle_every_fourth_frame_between_lines)
{
    BOSS_FIGHT *const fight = M_BeginShinki(CHARACTER_REIMU);
    M_RunToShinkiPhase(2, false);
    for (int i = 0; i < 8; i++) {
        M_DrawShinki();
        M_Run(1);
    }
    CHECK_EQ_INT(fight->shinki.particle_count, 2);
    CHECK_EQ_INT(m_Lines, 8 * 8);
    CHECK_EQ_INT(m_Monos, 4 * 1 + 4 * 2);
    CHECK_EQ_INT(m_MonoColor, 8);
    CHECK_EQ_INT(fight->shinki.line_sets[0].radii[0], 16 + 8 * 4 * 16);
    CHECK_EQ_INT(fight->shinki.line_sets[0].radii[1], 16 + 7 * 4 * 16);
    CHECK_EQ_INT(fight->shinki.line_sets[1].angles[0], 0xc0);
    Boss_End();
}

TEST(shinki_falling_background_counts_the_frame_that_draws_it)
{
    BOSS_FIGHT *const fight = M_BeginShinki(CHARACTER_REIMU);
    M_RunToShinkiPhase(4, true);
    CHECK(!fight->shinki.lines_started);
    m_Input.frame = 100;
    M_DrawShinki();
    CHECK_EQ_INT(fight->shinki.particles[0].velocity.y, 0);
    CHECK_EQ_INT(fight->shinki.line_sets[0].velocity_y, -1);
    m_Input.frame = 101;
    M_DrawShinki();
    CHECK_EQ_INT(fight->shinki.particles[0].velocity.y, 1);
    CHECK_EQ_INT(fight->shinki.line_sets[0].velocity_y, -1);
    m_Input.frame = 102;
    M_DrawShinki();
    CHECK_EQ_INT(fight->shinki.particles[0].velocity.y, 1);
    CHECK_EQ_INT(fight->shinki.line_sets[0].velocity_y, -1);
    m_Input.frame = 104;
    M_DrawShinki();
    CHECK_EQ_INT(fight->shinki.line_sets[0].velocity_y, -2);
    Boss_End();
}

TEST(shinki_rising_background_counts_the_frame_that_draws_it)
{
    BOSS_FIGHT *const fight = M_BeginShinki(CHARACTER_REIMU);
    M_RunToShinkiPhase(4, true);
    m_Input.frame = 102;
    M_DrawShinki();
    CHECK_EQ_INT(fight->shinki.particles[0].velocity.y, 0);
    CHECK_EQ_INT(fight->shinki.line_sets[0].velocity_y, 0);
    M_RunToShinkiPhase(6, false);
    M_RunToShinkiPhase(8, true);
    CHECK(!fight->shinki.particles_rising);
    m_Input.frame = 200;
    M_DrawShinki();
    CHECK_EQ_INT(fight->shinki.particles[0].velocity.y, 0);
    CHECK_EQ_INT(fight->shinki.line_sets[0].velocity_y, 0);
    m_Input.frame = 201;
    M_DrawShinki();
    CHECK_EQ_INT(fight->shinki.particles[0].velocity.y, -1);
    CHECK_EQ_INT(fight->shinki.line_sets[0].velocity_y, 1);
    CHECK(!fight->shinki.particles_rising);
    m_Input.frame = 202;
    M_DrawShinki();
    CHECK_EQ_INT(fight->shinki.particles[0].velocity.y, -1);
    CHECK_EQ_INT(fight->shinki.line_sets[0].velocity_y, 1);
    CHECK(fight->shinki.particles_rising);
    Boss_End();
}

static BFNT_PATTERN_IMAGE m_ExAlicePatterns[256];

// Starts Alice's Extra fight and runs its first frame.
static BOSS_FIGHT *M_BeginExAlice(void)
{
    static const BFNT_PATTERN_BANK bank = { .width = 64, .count = 256 };
    for (uint16_t i = 0; i < 256; i++) {
        m_ExAlicePatterns[i] = (BFNT_PATTERN_IMAGE) { &bank, i };
    }
    Session_BeginExtra(CHARACTER_REIMU);
    Palette_SetColor(0, 0x10, 0x20, 0x30);
    M_BeginStage(STAGE_EXTRA, 4);
    M_Run(1);
    return M_Fight();
}

// Runs until the phase starts, hitting hard on the way only when damaged.
static void M_RunToExAlicePhase(const uint8_t phase, const bool damaged)
{
    unsigned frames = 0;
    while (Boss_GetPhase() < phase && frames < 40000) {
        m_Damage = damaged ? 255 : 0;
        M_Run(1);
        frames++;
    }
    m_Damage = 0;
    CHECK_EQ_INT(Boss_GetPhase(), phase);
}

static void M_DrawExAlice(void)
{
    BOSS_TILES tiles = BOSS_TILES_ALL;
    bool palette_changed = false;
    CHECK(IS_OK(Boss_DrawBackground(
        BOSS_BACKGROUND_EX_ALICE, m_ExAlicePatterns, m_Input.frame, &tiles,
        &palette_changed)));
    CHECK_EQ_INT(tiles, BOSS_TILES_NONE);
}

TEST(ex_alice_fills_26500_for_192_frames_then_charges_a_random_fan)
{
    BOSS_FIGHT *const fight = M_BeginExAlice();
    CHECK_EQ_INT(m_Hp, 26500);
    CHECK_EQ_INT(m_Bullets.gather_template.radius, 128 * 16);
    M_Run(190);
    CHECK_EQ_INT(Boss_GetPhase(), BOSS_PHASE_HP_FILL);
    M_Run(1);
    CHECK_EQ_INT(Boss_GetPhase(), BOSS_PHASE_ENTRANCE);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_BOMB], 1);
    CHECK_EQ_INT(g_Boss->bombing_background, BOSS_BACKGROUND_EX_ALICE);
    CHECK_EQ_INT(g_Palette->colors[0][0], 0);
    CHECK_EQ_INT(g_Palette->colors[0][2], 0);
    M_Run(63);
    CHECK_EQ_INT(Boss_GetPhase(), BOSS_PHASE_ENTRANCE);
    M_Run(1);
    CHECK_EQ_INT(Boss_GetPhase(), 2);
    M_Run(48);
    CHECK_EQ_INT(fight->state.sprite, 181);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_GATHER], 1);
    M_Run(15);
    CHECK_EQ_INT(m_Fires, 0);
    M_Run(1);
    CHECK_EQ_INT(m_Fires, 1);
    CHECK_EQ_INT(m_Fired[0].pattern, 84);
    CHECK_EQ_INT(m_Fired[0].group, BULLET_SPREAD_AIMED);
    CHECK_EQ_INT(m_Fired[0].spread, 5);
    CHECK_EQ_INT(m_Fired[0].spread_delta, 12);
    CHECK(m_Fired[0].speed >= 40 && m_Fired[0].speed < 72);
    CHECK_EQ_INT((uint8_t)(m_Fired[0].angle + 0x40) & 7, 0);
    CHECK_EQ_INT(m_Effects[AUDIO_EFFECT_PATTERN_FIRE], 1);
    M_Run(64);
    CHECK_EQ_INT(m_Fires, 65);
    CHECK_EQ_INT(fight->state.mode, 0);
    Boss_End();
}

TEST(ex_alice_wave_times_out_on_its_32nd_flight_without_bonus)
{
    BOSS_FIGHT *const fight = M_BeginExAlice();
    M_RunToExAlicePhase(3, false);
    CHECK_EQ_INT(m_Score, 0);
    CHECK_EQ_INT(m_Items, 0);
    CHECK_EQ_INT(m_PointZaps, 0);
    CHECK_EQ_INT(fight->state.hp, 23800);
    CHECK_EQ_INT(fight->state.end_hp, 21000);
    CHECK_EQ_INT(fight->state.phase_state, 0);
    Boss_End();
}

TEST(ex_alice_bombs_keep_her_from_being_hit_for_39_frames)
{
    static const SHOT_BOMB bomb = {};
    BOSS_FIGHT *const fight = M_BeginExAlice();
    M_RunToExAlicePhase(2, false);
    m_Damage = 10;
    m_Input.bomb = &bomb;
    M_Run(1);
    m_Input.bomb = nullptr;
    CHECK_EQ_INT(fight->bomb_invincibility, 39);
    M_Run(38);
    CHECK_EQ_INT(fight->state.hp, 26500);
    CHECK_EQ_INT(fight->bomb_invincibility, 1);
    M_Run(1);
    CHECK_EQ_INT(fight->state.hp, 26490);
    m_Damage = 0;
    Boss_End();
}

TEST(ex_alice_draws_three_hexagrams_that_flip_their_turn_at_320_pixels)
{
    BOSS_FIGHT *const fight = M_BeginExAlice();
    M_RunToExAlicePhase(2, false);
    M_DrawExAlice();
    CHECK_EQ_INT(m_Outlines, 3);
    CHECK_EQ_INT(m_Lines, 18);
    CHECK_EQ_INT(m_OutlineRadius, 6);
    CHECK_EQ_INT(m_OutlineColor, 15);
    CHECK_EQ_INT(fight->ex_alice.hexagram.radii[0], 16 + 5 * 16);
    CHECK_EQ_INT(fight->ex_alice.hexagram.radii[18], 16);
    for (unsigned i = 1; i < 64; i++) {
        M_DrawExAlice();
    }
    CHECK_EQ_INT(fight->ex_alice.hexagram.radii[0], 16);
    CHECK_EQ_INT(fight->ex_alice.hexagram_turn, 2);
    CHECK_EQ_INT(fight->ex_alice.hexagram.angles[0], 62);
    fight->state.phase = 9;
    M_DrawExAlice();
    CHECK_EQ_INT(m_OutlineColor, 9);
    Boss_End();
}

TEST(ex_alice_fire_wave_bands_take_the_grcg_color_the_edges_leave)
{
    static const uint8_t bytes[64 * 16 / 8 * 5] = {};
    static const BFNT_PATTERN_BANK edges = {
        .width = 64,
        .height = 16,
        .count = 256,
        .bytes = bytes,
    };
    M_BeginExAlice();
    M_RunToExAlicePhase(2, false);
    m_ExAlicePatterns[168] = (BFNT_PATTERN_IMAGE) { &edges, 168 };
    Boss_AddFirewave(128, false);
    bool player_hit = false;
    for (unsigned i = 0; i < 15; i++) {
        Boss_UpdateFirewaves((MATH16_VECTOR) { 6000, 0 }, &player_hit);
    }
    m_Fills = 0;
    m_Tiny = 0;
    CHECK(IS_OK(Boss_DrawCustomBullets(m_ExAlicePatterns, -1)));
    // Bottom 76: bands at 64, 48, 32 and 16. The first fills in the
    // hexagram's color, the rest in the color the edge before left.
    CHECK_EQ_INT(m_Tiny, 4);
    CHECK_EQ_INT(m_Fills, 4);
    CHECK_EQ_INT(m_FillColors[0], 15);
    CHECK_EQ_INT(m_FillColors[1], 6);
    CHECK_EQ_INT(m_FillColors[3], 6);
    // The color that the player's draw left fills the first band.
    m_Fills = 0;
    CHECK(IS_OK(Boss_DrawCustomBullets(m_ExAlicePatterns, 3)));
    CHECK_EQ_INT(m_FillColors[0], 3);
    CHECK_EQ_INT(m_FillColors[1], 6);
    m_ExAlicePatterns[168] = m_ExAlicePatterns[167];
    m_ExAlicePatterns[168].image = 168;
    Boss_End();
}

TEST(ex_alice_third_wave_opens_on_turning_fixed_lasers)
{
    BOSS_FIGHT *const fight = M_BeginExAlice();
    M_RunToExAlicePhase(10, true);
    CHECK_EQ_INT(m_PelletColor, 9);
    CHECK(m_PointZaps > 0);
    M_Run(64);
    const MATH16_VECTOR origin = fight->state.current;
    const uint8_t aim = Math16_AngleAbs32(
        Math16_Wrap(m_Input.player.y - origin.y),
        Math16_Wrap(m_Input.player.x - origin.x));
    CHECK_EQ_INT(m_Lasers.slots[0].state, LASER_WAIT_TO_GROW);
    CHECK_EQ_INT(m_Lasers.slots[0].color, 3);
    CHECK_EQ_INT(m_Lasers.slots[0].grow_width, 8);
    CHECK_EQ_INT(m_Lasers.template.active_age, 47);
    CHECK_EQ_INT(m_Lasers.template.shrink_age, 80);
    CHECK_EQ_INT(m_Lasers.slots[0].angle, (uint8_t)(aim + 0x30 - 1));
    M_Run(8);
    CHECK_EQ_INT(m_Lasers.slots[0].angle, (uint8_t)(aim + 0x30 - 9));
    CHECK_EQ_INT(m_Lasers.slots[1].angle, (uint8_t)(aim - 0x30 + 1));
    CHECK_EQ_INT(fight->ex_alice.laser_slot, 2);
    Boss_End();
}

TEST(ex_alice_third_wave_alternates_fixed_lasers_and_speedup_fans)
{
    BOSS_FIGHT *const fight = M_BeginExAlice();
    M_RunToExAlicePhase(10, true);
    unsigned frames = 0;
    while ((fight->state.phase_state < 2 || fight->state.mode == 0)
           && frames < 2000) {
        M_Run(1);
        frames++;
    }
    CHECK_EQ_INT(fight->state.phase_state, 2);
    CHECK_EQ_INT(fight->ex_alice.laser_slot, 0);
    m_Fires = 0;
    M_Run(64);
    CHECK_EQ_INT(fight->ex_alice.laser_slot, 1);
    CHECK_EQ_INT(m_Fires, 1);
    CHECK_EQ_INT(m_Fired[0].spread, 32);
    Boss_End();
}

TEST(ex_alice_final_fan_lags_her_hp_by_a_frame_and_times_out_unbonused)
{
    BOSS_FIGHT *const fight = M_BeginExAlice();
    M_RunToExAlicePhase(17, true);
    CHECK_EQ_INT(fight->state.hp, 3400);
    M_Run(127);
    m_Fires = 0;
    M_Run(1);
    CHECK_EQ_INT(m_Fires, 2);
    CHECK_EQ_INT(m_Fired[0].pattern, 116);
    CHECK_EQ_INT(m_Fired[0].group, BULLET_SPREAD);
    CHECK_EQ_INT(m_Fired[0].spread, 5);
    CHECK_EQ_INT(m_Fired[0].spread_delta, 21);
    CHECK_EQ_INT(m_Fired[0].speed, 40);
    CHECK_EQ_INT((uint8_t)(m_Fired[1].angle - m_Fired[0].angle), 0x80);
    m_Damage = 170;
    M_Run(1);
    m_Damage = 0;
    CHECK_EQ_INT(fight->state.hp, 3230);
    M_Run(1);
    CHECK_EQ_INT(m_Fired[2].speed, 43);
    CHECK_EQ_INT(fight->state.current.x, 192 * 16);
    CHECK_EQ_INT(fight->state.velocity.x, 51);
    M_Run(1);
    CHECK_EQ_INT(fight->state.current.x, Math16_PolarY(192 * 16, 51, 6));
    M_Run(5000 - 131);
    CHECK_EQ_INT(Boss_GetPhase(), 17);
    M_Run(1);
    CHECK_EQ_INT(Boss_GetPhase(), BOSS_PHASE_EXPLODE_SMALL);
    CHECK_EQ_INT(fight->state.phase_state, 0);
    Boss_End();
}
