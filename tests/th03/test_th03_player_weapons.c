#include "tests/test.h"
#include "th03/audio.h"
#include "th03/bomb.h"
#include "th03/charge.h"
#include "th03/collision.h"
#include "th03/cpu.h"
#include "th03/effects.h"
#include "th03/gauge.h"
#include "th03/input.h"
#include "th03/player.h"
#include "th03/shots.h"

static RANDOM m_Random;
static SESSION m_Session;
static uint8_t m_Character;
static uint32_t m_Frame;
static size_t m_ShotCount;
static uint8_t m_Pairs;
static size_t m_ChargeCount;
static size_t m_HyperCount;
static size_t m_HyperEnds;
static size_t m_GaugeCount;
static uint16_t m_ReleasedCharge;
static uint16_t m_Available;
static int16_t m_Sounds[8192];
static size_t m_SoundCount;
static CPU_ACTION m_CpuAction;
static CPU_INPUT m_CpuInput;

void Audio_PlayEffect(const int16_t effect)
{
    if (effect >= 0) {
        CHECK(m_SoundCount < 8192);
        m_Sounds[m_SoundCount++] = effect;
    }
}

void Shots_Add(
    const uint8_t player, const MATH16_VECTOR center, const uint8_t pairs)
{
    m_ShotCount++;
    m_Pairs = pairs;
}

CHARGE_RESULT Charge_Add(
    const uint8_t player, const MATH16_VECTOR center, RANDOM *const random)
{
    m_ChargeCount++;
    return (CHARGE_RESULT) { .sound = 6 };
}

CHARGE_RESULT Charge_AddHyper(
    const uint8_t player, const MATH16_VECTOR center, RANDOM *const random)
{
    m_HyperCount++;
    return (CHARGE_RESULT) { .sound = -1, .stop_shooting = m_Character == 2 };
}

CHARGE_RESULT Charge_Update(
    const uint8_t player, const MATH16_VECTOR center,
    const MATH16_VECTOR *const boss)
{
    return (CHARGE_RESULT) { .sound = -1 };
}

void Charge_EndHyper(const uint8_t player)
{
    m_HyperEnds++;
}

uint8_t Shots_Hit(
    const uint8_t player, const MATH16_VECTOR center,
    const MATH16_VECTOR radius, const int16_t foreground_shift)
{
    return 0;
}

CHARGE_HIT Charge_Hit(
    const uint8_t player, const MATH16_VECTOR center,
    const MATH16_VECTOR radius, const uint16_t result_frame,
    RANDOM *const random, const int16_t foreground_shift)
{
    return (CHARGE_HIT) { .sound = -1 };
}

uint16_t Gauge_ReleaseCharge(
    const uint8_t player, const uint16_t charged, const uint16_t available)
{
    m_GaugeCount++;
    m_ReleasedCharge = charged;
    m_Available = available;
    return 1024;
}

CPU_ACTION Cpu_Update(
    const uint8_t player, RANDOM *const random, const CPU_INPUT input)
{
    m_CpuInput = input;
    return m_CpuAction;
}

void Cpu_ResetFrame(const uint8_t player)
{
}

static void M_Begin(const uint8_t character)
{
    const uint8_t characters[2] = { character, character };
    Player_Init(characters);
    Bomb_Init(characters);
    Effects_Init();
    Collision_Init();
    Random_Init(&m_Random, 0x12345678);
    Player_BeginRound(&m_Random);
    memset(&m_Session, 0, sizeof(m_Session));
    memset(&m_CpuAction, 0, sizeof(m_CpuAction));
    m_CpuAction.formation = 255;
    m_Character = character;
    m_Frame = 0;
    m_ShotCount = 0;
    m_ChargeCount = 0;
    m_HyperCount = 0;
    m_HyperEnds = 0;
    m_GaugeCount = 0;
    m_SoundCount = 0;
}

static PLAYER_ACTION M_Tick(const uint16_t keys)
{
    const GFX_COLOR palette[16] = {};
    Bomb_Update(0, &m_Random, palette);
    const PLAYER_INPUT input = { .frame = m_Frame++,
                                 .result_frame = 1,
                                 .palette_tone = 100 };
    return Player_Update(0, keys, &m_Random, &m_Session, &input);
}

static void M_Advance(const size_t frames, const uint16_t keys)
{
    for (size_t i = 0; i < frames; i++) {
        M_Tick(keys);
    }
}

static void M_FillGauge(void)
{
    for (size_t i = 0; i < 16; i++) {
        Player_AddGauge(0, 255);
    }
}

static void M_SpendBomb(void)
{
    CHECK(M_Tick(GAME_KEY_BOMB).spent_bomb);
    CHECK(Bomb_IsActive(0));
    M_Advance(180, 0);
    CHECK(!Bomb_IsActive(0));
}

static void M_HurtToThree(void)
{
    for (int16_t x = 0; x < 144; x++) {
        Collision_Vertical(0, (MATH16_VECTOR) { x * 32, 0 }, 0);
    }
    for (size_t i = 0; i < 3; i++) {
        const PLAYER_HIT hit = Player_CheckHit(0, &m_Session, 0, 100, 0, false);
        CHECK(hit.hit);
        CHECK_EQ_INT(hit.halfhearts, 9 - i * 3);
        M_Advance(110, 0);
    }
    Collision_Clear();
}

TEST(held_shot_releases_charge_and_posts_neighbor_sounds_in_order)
{
    M_Begin(0);
    M_Advance(8, 0);
    M_Advance(40, GAME_KEY_SHOT);
    M_Advance(3, 0);
    CHECK_EQ_INT(m_ChargeCount, 0);
    CHECK(M_Tick(0).suppress_collision);
    CHECK_EQ_INT(m_ChargeCount, 1);
    CHECK_EQ_INT(m_GaugeCount, 0);
    CHECK_EQ_INT(m_ShotCount, 1);
    CHECK_EQ_INT(m_Pairs, 1);
    CHECK_EQ_INT(m_SoundCount, 3);
    CHECK_EQ_INT(m_Sounds[0], 1);
    CHECK_EQ_INT(m_Sounds[1], 9);
    CHECK_EQ_INT(m_Sounds[2], 6);
}

TEST(full_charge_fires_after_128_ready_ticks_and_routes_the_saved_charge)
{
    M_Begin(0);
    M_FillGauge();
    M_Advance(8, 0);
    M_Advance(256, GAME_KEY_SHOT);
    CHECK_EQ_INT(m_ChargeCount, 0);
    CHECK(M_Tick(GAME_KEY_SHOT).suppress_collision);
    CHECK_EQ_INT(m_ChargeCount, 1);
    CHECK_EQ_INT(m_GaugeCount, 1);
    CHECK_EQ_INT(m_ReleasedCharge, 4080);
    CHECK_EQ_INT(m_Available, 4080);
}

TEST(hyper_entry_and_end_keep_their_delays_and_effective_movement_speeds)
{
    const uint8_t base[9] = { 64, 72, 64, 52, 68, 56, 72, 80, 80 };
    for (uint8_t c = 0; c < 9; c++) {
        M_Begin(c);
        M_SpendBomb();
        M_SpendBomb();
        M_FillGauge();
        const PLAYER_ACTION hyper = M_Tick(GAME_KEY_BOMB);
        CHECK(hyper.damage_all);
        CHECK(!hyper.spent_bomb);
        CHECK_EQ_INT(m_HyperCount, 0);
        const int16_t start = Player_GetCenter(0).x;
        M_Tick(GAME_KEY_RIGHT);
        CHECK_EQ_INT(Player_GetCenter(0).x - start, base[c]);
        const int16_t next = Player_GetCenter(0).x;
        M_Tick(GAME_KEY_RIGHT);
        const int16_t adjustment = c == 3 ? 0 : c == 2 || c == 6 ? -16 : 32;
        CHECK_EQ_INT(Player_GetCenter(0).x - next, base[c] + adjustment);
        M_Advance(508, 0);
        CHECK_EQ_INT(m_HyperEnds, 0);
        M_Tick(0);
        CHECK_EQ_INT(m_HyperEnds, 1);
        M_Tick(0);
        CHECK_EQ_INT(m_HyperEnds, 1);
    }
}

TEST(round_retry_restores_hyper_standby_without_ending_retained_charge)
{
    M_Begin(6);
    M_SpendBomb();
    M_SpendBomb();
    M_FillGauge();
    CHECK(M_Tick(GAME_KEY_BOMB).damage_all);
    M_Tick(0);
    M_Tick(0);
    CHECK_EQ_INT(m_HyperCount, 1);
    Player_BeginRound(&m_Random);
    M_Tick(0);
    CHECK_EQ_INT(m_HyperEnds, 0);
    const int16_t start = Player_GetCenter(0).x;
    M_Tick(GAME_KEY_RIGHT);
    CHECK_EQ_INT(Player_GetCenter(0).x - start, 72);
}

TEST(cpu_spends_its_last_bomb_before_the_low_health_charge_decision)
{
    M_Begin(0);
    M_SpendBomb();
    M_HurtToThree();
    M_FillGauge();
    m_Session.cpu[0] = true;
    m_CpuAction.bomb = true;
    M_Tick(0);
    CHECK(Bomb_IsActive(0));
    m_CpuAction.bomb = false;
    M_Tick(0);
    CHECK_EQ_INT(m_CpuInput.gauge_charged, 0);
    CHECK(m_CpuInput.protected);
}

TEST(cpu_keeps_incoming_actions_when_its_cadence_does_not_override_them)
{
    M_Begin(0);
    M_SpendBomb();
    M_SpendBomb();
    M_HurtToThree();
    m_Session.cpu[0] = true;
    M_Tick(GAME_KEY_SHOT);
    CHECK_EQ_INT(m_ShotCount, 1);
    M_Tick(GAME_KEY_SHOT);
    M_Tick(GAME_KEY_SHOT);
    CHECK_EQ_INT(m_CpuInput.gauge_charged, 32);
}

TEST(hyper_protects_cpu_and_hit_queries_before_its_weapon_handler_starts)
{
    M_Begin(0);
    M_SpendBomb();
    M_SpendBomb();
    M_FillGauge();
    CHECK(M_Tick(GAME_KEY_BOMB).damage_all);
    for (int16_t x = 0; x < 144; x++) {
        Collision_Vertical(0, (MATH16_VECTOR) { x * 32, 0 }, 0);
    }
    CHECK(!Player_CheckHit(0, &m_Session, 0, 100, 0, false).hit);
    m_Session.cpu[0] = true;
    M_Tick(0);
    CHECK(m_CpuInput.protected);
    CHECK_EQ_INT(m_HyperCount, 0);
}

void Audio_ResetEffects(void)
{
}

void Audio_UpdateEffects(void)
{
}
