#include "tests/test.h"
#include "tests/th03/fakes/audio.h"
#include "tests/th03/fakes/charge.h"
#include "tests/th03/fakes/gauge.h"
#include "tests/th03/fakes/shot_pool.h"
#include "th03/bomb.h"
#include "th03/collision.h"
#include "th03/effect_pool.h"
#include "th03/input.h"
#include "th03/player.h"

#include "pc98/zun/random.h"

#include <string.h>

static uint32_t m_Frame;

static void M_Begin(const uint8_t character)
{
    const uint8_t characters[2] = { character, character };
    Player_Init(characters);
    Bomb_Init(characters);
    EffectPool_Init();
    Collision_Init();
    Random_Reset();
    Random_Seed(0x12345678);
    Player_BeginRound((const uint16_t[2]) { 0, 0 });
    Settings_Set(&(const SETTINGS) {});
    Session_Init();
    CHECK(Result_Ignore(Session_BeginVersus(1)));
    m_Frame = 0;
    memset(&fake_Shots, 0, sizeof(fake_Shots));
    memset(&fake_Charge, 0, sizeof(fake_Charge));
    fake_Charge.add = (CHARGE_RESULT) { .sound = AUDIO_EFFECT_CHARGE_START };
    fake_Charge.add_hyper = (CHARGE_RESULT) {
        .sound = AUDIO_EFFECT_NONE,
        .stop_shooting = character == 2,
    };
    memset(&fake_Gauge, 0, sizeof(fake_Gauge));
    fake_Gauge.released = 1024;
    FakeAudio_Reset();
}

static PLAYER_ACTION M_Tick(const uint16_t keys)
{
    const GFX_COLOR palette[16] = {};
    Bomb_Update(0, palette);
    const PLAYER_INPUT input = {
        .frame = m_Frame++,
        .result_frame = 1,
        .palette_tone = 100,
    };
    return Player_Update(0, keys, &input);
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
        Collision_MarkColumn(0, (MATH16_VECTOR) { x * 32, 0 }, 0);
    }
    for (size_t i = 0; i < 3; i++) {
        const PLAYER_HIT hit = Player_CheckHit(0, 0, 100, 0, false);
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
    CHECK_EQ_INT(fake_Charge.adds, 0);
    CHECK(M_Tick(0).suppress_collision);
    CHECK_EQ_INT(fake_Charge.adds, 1);
    CHECK_EQ_INT(fake_Gauge.releases, 0);
    CHECK_EQ_INT(fake_Shots.adds, 1);
    CHECK_EQ_INT(fake_Shots.pairs, 1);
    CHECK_EQ_INT(FakeAudio_Count(FAKE_AUDIO_PLAY_EFFECT, FAKE_AUDIO_ANY), 3);
    CHECK_EQ_INT(
        FakeAudio_GetValue(FAKE_AUDIO_PLAY_EFFECT, 0), AUDIO_EFFECT_SHOT);
    CHECK_EQ_INT(
        FakeAudio_GetValue(FAKE_AUDIO_PLAY_EFFECT, 1), AUDIO_EFFECT_CHARGING);
    CHECK_EQ_INT(
        FakeAudio_GetValue(FAKE_AUDIO_PLAY_EFFECT, 2),
        AUDIO_EFFECT_CHARGE_START);
}

TEST(full_charge_fires_after_128_ready_ticks_and_routes_the_saved_charge)
{
    M_Begin(0);
    M_FillGauge();
    M_Advance(8, 0);
    M_Advance(256, GAME_KEY_SHOT);
    CHECK_EQ_INT(fake_Charge.adds, 0);
    CHECK(M_Tick(GAME_KEY_SHOT).suppress_collision);
    CHECK_EQ_INT(fake_Charge.adds, 1);
    CHECK_EQ_INT(fake_Gauge.releases, 1);
    CHECK_EQ_INT(fake_Gauge.charged, 4080);
    CHECK_EQ_INT(fake_Gauge.available, 4080);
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
        CHECK_EQ_INT(fake_Charge.hypers, 0);
        const int16_t start = Player_GetCenter(0).x;
        M_Tick(GAME_KEY_RIGHT);
        CHECK_EQ_INT(Player_GetCenter(0).x - start, base[c]);
        const int16_t next = Player_GetCenter(0).x;
        M_Tick(GAME_KEY_RIGHT);
        const int16_t adjustment = c == 3 ? 0 : c == 2 || c == 6 ? -16 : 32;
        CHECK_EQ_INT(Player_GetCenter(0).x - next, base[c] + adjustment);
        M_Advance(508, 0);
        CHECK_EQ_INT(fake_Charge.hyper_ends, 0);
        M_Tick(0);
        CHECK_EQ_INT(fake_Charge.hyper_ends, 1);
        M_Tick(0);
        CHECK_EQ_INT(fake_Charge.hyper_ends, 1);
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
    CHECK_EQ_INT(fake_Charge.hypers, 1);
    Player_BeginRound((const uint16_t[2]) { 0, 0 });
    M_Tick(0);
    CHECK_EQ_INT(fake_Charge.hyper_ends, 0);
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
    CHECK(!Player_IsProtected(0));
    CHECK(Result_Ignore(Session_BeginVersus(2)));
    Collision_MarkRectangle(0, Player_GetCenter(0), 6, 6);
    M_Tick(0);
    CHECK(Bomb_IsActive(0));
    CHECK_EQ_INT(g_Players->players[0].bombs, 0);
    CHECK_EQ_INT(g_Players->players[0].gauge_charged, 0);
    CHECK(Player_IsProtected(0));
}

TEST(cpu_keeps_incoming_actions_when_its_cadence_does_not_override_them)
{
    M_Begin(0);
    M_SpendBomb();
    M_SpendBomb();
    M_HurtToThree();
    CHECK(Result_Ignore(Session_BeginVersus(2)));
    M_Tick(GAME_KEY_SHOT);
    CHECK_EQ_INT(fake_Shots.adds, 1);
    M_Tick(GAME_KEY_SHOT);
    CHECK_EQ_INT(g_Players->players[0].gauge_charged, 32);
}

TEST(hyper_protects_cpu_and_hit_queries_before_its_weapon_handler_starts)
{
    M_Begin(0);
    M_SpendBomb();
    M_SpendBomb();
    M_FillGauge();
    CHECK(M_Tick(GAME_KEY_BOMB).damage_all);
    for (int16_t x = 0; x < 144; x++) {
        Collision_MarkColumn(0, (MATH16_VECTOR) { x * 32, 0 }, 0);
    }
    CHECK(!Player_CheckHit(0, 0, 100, 0, false).hit);
    CHECK(Result_Ignore(Session_BeginVersus(2)));
    CHECK(Player_IsProtected(0));
    M_Tick(0);
    CHECK_EQ_INT(fake_Charge.hypers, 0);
}
