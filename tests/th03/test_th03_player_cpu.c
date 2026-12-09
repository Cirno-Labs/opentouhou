#include "tests/pc98/fakes/zun/random.h"
#include "tests/test.h"
#include "th03/bomb.h"
#include "th03/collision.h"
#include "th03/effect_pool.h"
#include "th03/enemy_pool.h"
#include "th03/input.h"
#include "th03/player.h"

#include <string.h>

static const uint8_t m_Stop[] = { 0 };
static const FORMATIONS m_Empty = {
    .count = 2,
    .items = {
        { .count = 1, .scripts = { { m_Stop, 1 } } },
        { .count = 1, .scripts = { { m_Stop, 1 } } },
    },
};

// Passes through unless the CPU's cadence or a hit overrides it. The test
// seed's first charge thresholds stay above every gauge used here.
static const uint16_t m_Incoming = GAME_KEY_UP;

static void M_Begin(const uint16_t safety)
{
    const uint8_t characters[2] = { 0, 0 };
    Player_Init(characters);
    Bomb_Init(characters);
    EffectPool_Init();
    Collision_Init();
    CHECK(Result_Ignore(EnemyPool_Begin(&m_Empty)));
    Random_Reset();
    Random_Seed(0x12345678);
    Player_BeginRound((const uint16_t[2]) { safety, safety });
    Settings_Set(&(const SETTINGS) {});
    Session_Init();
    CHECK(Result_Ignore(Session_BeginVersus(1)));
    const PLAYER_INPUT banner = { .banner = true };
    for (size_t i = 0; i < 50; i++) {
        Player_Update(0, 0, &banner);
        Player_Update(1, 0, &banner);
    }
    CHECK(!Player_IsProtected(0) && !Player_IsProtected(1));
    RANDOM_STATE state = *g_Random;
    state.cursor = 173;
    FakeRandom_Set(&state);
}

// Charges as a human holding Shot, which neither moves nor draws RNG.
static void M_Charge(const uint8_t player, const uint16_t charged)
{
    Player_AddGauge(player, 255);
    Player_AddGauge(player, 255);
    const PLAYER_INPUT input = { .result_frame = 1, .palette_tone = 100 };
    while (g_Players->players[player].gauge_charged < charged) {
        Player_Update(player, GAME_KEY_SHOT, &input);
    }
    CHECK_EQ_INT(g_Players->players[player].gauge_charged, charged);
}

static uint16_t M_Control(const uint8_t player, const PLAYER_INPUT *const input)
{
    PLAYER_ACTION action = {};
    const uint16_t keys =
        g_PlayerCpu.control(player, m_Incoming, input, &action);
    CHECK(!action.damage_all);
    return keys;
}

static void M_CheckCenter(
    const uint8_t player, const int16_t x, const int16_t y)
{
    const MATH16_VECTOR point = Player_GetCenter(player);
    CHECK_EQ_INT(point.x, x);
    CHECK_EQ_INT(point.y, y);
}

TEST(equality_is_defensive_and_the_next_frame_consumes_offensive_aim_rng)
{
    M_Begin(1);
    const PLAYER_INPUT input = { .result_frame = 32, .palette_tone = 100 };
    CHECK_EQ_INT(M_Control(0, &input), GAME_KEY_SHOT);
    CHECK_EQ_INT(g_Random->cursor, 173);
    CHECK(!Bomb_IsActive(0));
    M_CheckCenter(0, 2304, 5376);
    CHECK_EQ_INT(M_Control(0, &input), GAME_KEY_SHOT);
    CHECK_EQ_INT(g_Random->cursor, 174);
    CHECK(!Bomb_IsActive(0));
    Player_ResetControlFrames();
    M_Control(0, &input);
    CHECK_EQ_INT(g_Random->cursor, 174);
}

TEST(offensive_hits_draw_bomb_rng_only_at_or_below_charge_limit)
{
    const PLAYER_INPUT input = { .result_frame = 1, .palette_tone = 100 };
    for (uint8_t player = 0; player < 2; player++) {
        M_Begin(0);
        M_Charge(player, 1280);
        Collision_MarkRectangle(player, (MATH16_VECTOR) { 2304, 5376 }, 6, 6);
        CHECK_EQ_INT(M_Control(player, &input), m_Incoming);
        CHECK(Bomb_IsActive(player));
        CHECK_EQ_INT(g_Random->cursor, 175);
        M_Begin(0);
        M_Charge(player, 1312);
        Collision_MarkRectangle(player, (MATH16_VECTOR) { 2304, 5376 }, 6, 6);
        CHECK_EQ_INT(M_Control(player, &input), 0);
        CHECK(!Bomb_IsActive(player));
        CHECK_EQ_INT(g_Random->cursor, 174);
    }
}

TEST(protection_skips_the_collision_queries)
{
    M_Begin(0);
    Collision_MarkRectangle(0, (MATH16_VECTOR) { 2304, 5376 }, 6, 6);
    CHECK(!Player_UseBomb(0, 0));
    CHECK(Player_IsProtected(0));
    const PLAYER_INPUT input = { .result_frame = 1, .palette_tone = 100 };
    CHECK_EQ_INT(M_Control(0, &input), m_Incoming);
    CHECK_EQ_INT(g_Players->players[0].bombs, 1);
    CHECK_EQ_INT(g_Random->cursor, 174);
}

TEST(defensive_retries_restore_position_and_keep_the_shared_target_marker)
{
    const MATH16_VECTOR boss = { 3000, 2000 };
    const PLAYER_INPUT input = { .result_frame = 28, .palette_tone = 100 };
    M_Begin(1000);
    EnemyPool_SelectTarget(0, &boss);
    Collision_MarkRectangle(0, (MATH16_VECTOR) { 2304, 5376 }, 80, 80);
    CHECK_EQ_INT(M_Control(0, &input), GAME_KEY_SHOT);
    CHECK(Bomb_IsActive(0));
    CHECK_EQ_INT(EnemyPool_TakeFormation(), 0);
    CHECK_EQ_INT(g_Random->cursor, 173);
    M_CheckCenter(0, 2304, 5376);
    M_Begin(1000);
    M_Charge(0, 1056);
    EnemyPool_SelectTarget(0, &boss);
    Collision_MarkRectangle(0, (MATH16_VECTOR) { 2304, 5376 }, 80, 80);
    CHECK_EQ_INT(M_Control(0, &input), 0);
    CHECK(!Bomb_IsActive(0));
    M_CheckCenter(0, 2304, 5376);
    CHECK_EQ_INT(g_Random->cursor, 173);
}

TEST(boss_aiming_uses_the_real_move_and_returns_the_boss_marker)
{
    M_Begin(1000);
    const MATH16_VECTOR boss = { 3000, 2000 };
    const PLAYER_INPUT input = {
        .boss_target = &boss,
        .result_frame = 7,
        .palette_tone = 100,
    };
    CHECK_EQ_INT(M_Control(1, &input), GAME_KEY_SHOT);
    M_CheckCenter(1, 2352, 5328);
    CHECK(!Bomb_IsActive(1));
    CHECK_EQ_INT(g_Random->cursor, 173);
}

TEST(enemy_target_skips_unspawned_and_outside_enemies_then_prefers_index_zero)
{
    static const uint8_t first[] = {
        3, 2, 16, 8, 8, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 3, 64, 0,
    };
    static const uint8_t outside[] = {
        16, 80, 8, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 3, 64, 0,
    };
    static const uint8_t last[] = {
        16, 16, 4, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 3, 64, 0,
    };
    FORMATIONS formations = { .count = 2 };
    for (size_t i = 0; i < 2; i++) {
        formations.items[i] = (FORMATION) {
            .count = 3,
            .scripts = { { first, sizeof(first) },
                         { outside, sizeof(outside) },
                         { last, sizeof(last) }, },
        };
    }
    M_Begin(1000);
    CHECK(Result_Ignore(EnemyPool_Begin(&formations)));
    Random_Seed(0x12345678);
    EnemyPool_BeginRound(false);
    EnemyPool_UpdateFormations(0, false);
    const MATH16_VECTOR centers[2] = { { 2304, 5376 }, { 2304, 5376 } };
    EnemyPool_UpdateScripts(centers);
    MATH16_VECTOR target = EnemyPool_SelectTarget(0, nullptr);
    CHECK_EQ_INT(target.x, 2304);
    CHECK_EQ_INT(target.y, 2272);
    CHECK_EQ_INT(EnemyPool_TakeFormation(), 2);
    for (size_t i = 0; i < 4; i++) {
        EnemyPool_UpdateScripts(centers);
    }
    target = EnemyPool_SelectTarget(1, nullptr);
    CHECK_EQ_INT(target.x, 3328);
    CHECK_EQ_INT(target.y, 2784);
    CHECK_EQ_INT(EnemyPool_TakeFormation(), 0);
}

TEST(clipped_enemy_aim_keeps_its_marker_while_an_empty_pool_uses_none)
{
    static const uint8_t script[] = {
        16, 36, 0, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 3, 64, 0,
    };
    M_Begin(1000);
    MATH16_VECTOR target = EnemyPool_SelectTarget(0, nullptr);
    CHECK_EQ_INT(EnemyPool_TakeFormation(), 255);
    CHECK_EQ_INT(target.x, 2304);
    CHECK_EQ_INT(target.y, 4800);
    FORMATIONS formations = m_Empty;
    for (size_t i = 0; i < 2; i++) {
        formations.items[i].scripts[0] =
            (ENEMY_SCRIPT) { script, sizeof(script) };
    }
    CHECK(Result_Ignore(EnemyPool_Begin(&formations)));
    Random_Seed(0x12345678);
    EnemyPool_BeginRound(false);
    EnemyPool_UpdateFormations(0, false);
    const MATH16_VECTOR centers[2] = { { 2304, 5376 }, { 2304, 5376 } };
    EnemyPool_UpdateScripts(centers);
    target = EnemyPool_SelectTarget(0, nullptr);
    CHECK_EQ_INT(target.x, 2304);
    CHECK_EQ_INT(target.y, 4800);
    CHECK_EQ_INT(EnemyPool_TakeFormation(), 0);
}
