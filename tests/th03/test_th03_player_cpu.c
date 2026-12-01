#include "tests/test.h"
#include "th03/bomb.h"
#include "th03/collision.h"
#include "th03/effects.h"
#include "th03/enemies.h"
#include "th03/input.h"
#include "th03/player.h"
#include "th03/target.h"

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

static SESSION m_Session;

static RANDOM M_Begin(const uint16_t safety)
{
    const uint8_t characters[2] = { 0, 0 };
    Player_Init(characters);
    Bomb_Init(characters);
    Effects_Init();
    Target_Init();
    Collision_Init();
    CHECK(Result_Ignore(Enemies_Begin(&m_Empty)));
    RANDOM random;
    Random_Init(&random, 0x12345678);
    Player_BeginRound(&random, (const uint16_t[2]) { safety, safety });
    memset(&m_Session, 0, sizeof(m_Session));
    const PLAYER_INPUT banner = { .banner = true };
    for (size_t i = 0; i < 50; i++) {
        Player_Update(0, 0, &random, &m_Session, &banner);
        Player_Update(1, 0, &random, &m_Session, &banner);
    }
    CHECK(!Player_IsProtected(0) && !Player_IsProtected(1));
    random.cursor = 173;
    return random;
}

// Charges as a human holding Shot, which neither moves nor draws RNG.
static void M_Charge(
    const uint8_t player, RANDOM *const random, const uint16_t charged)
{
    Player_AddGauge(player, 255);
    Player_AddGauge(player, 255);
    const PLAYER_INPUT input = { .result_frame = 1, .palette_tone = 100 };
    while (Player_GetHud(player).gauge_charged < charged) {
        Player_Update(player, GAME_KEY_SHOT, random, &m_Session, &input);
    }
    CHECK_EQ_INT(Player_GetHud(player).gauge_charged, charged);
}

static uint16_t M_Control(
    const uint8_t player, RANDOM *const random, const PLAYER_INPUT *const input)
{
    PLAYER_ACTION action = {};
    const uint16_t keys = g_CpuPlayer.control(
        player, m_Incoming, random, &m_Session, input, &action);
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
    RANDOM random = M_Begin(1);
    const PLAYER_INPUT input = { .result_frame = 32, .palette_tone = 100 };
    CHECK_EQ_INT(M_Control(0, &random, &input), GAME_KEY_SHOT);
    CHECK_EQ_INT(random.cursor, 173);
    CHECK(!Bomb_IsActive(0));
    M_CheckCenter(0, 2304, 5376);
    CHECK_EQ_INT(M_Control(0, &random, &input), GAME_KEY_SHOT);
    CHECK_EQ_INT(random.cursor, 174);
    CHECK(!Bomb_IsActive(0));
    Player_ResetControlFrames();
    M_Control(0, &random, &input);
    CHECK_EQ_INT(random.cursor, 174);
}

TEST(offensive_hits_draw_bomb_rng_only_at_or_below_charge_limit)
{
    const PLAYER_INPUT input = { .result_frame = 1, .palette_tone = 100 };
    for (uint8_t player = 0; player < 2; player++) {
        RANDOM random = M_Begin(0);
        M_Charge(player, &random, 1280);
        Collision_MarkRectangle(player, (MATH16_VECTOR) { 2304, 5376 }, 6, 6);
        CHECK_EQ_INT(M_Control(player, &random, &input), m_Incoming);
        CHECK(Bomb_IsActive(player));
        CHECK_EQ_INT(random.cursor, 175);
        random = M_Begin(0);
        M_Charge(player, &random, 1312);
        Collision_MarkRectangle(player, (MATH16_VECTOR) { 2304, 5376 }, 6, 6);
        CHECK_EQ_INT(M_Control(player, &random, &input), 0);
        CHECK(!Bomb_IsActive(player));
        CHECK_EQ_INT(random.cursor, 174);
    }
}

TEST(protection_skips_the_collision_queries)
{
    RANDOM random = M_Begin(0);
    Collision_MarkRectangle(0, (MATH16_VECTOR) { 2304, 5376 }, 6, 6);
    CHECK(!Player_UseBomb(0, &m_Session, 0));
    CHECK(Player_IsProtected(0));
    const PLAYER_INPUT input = { .result_frame = 1, .palette_tone = 100 };
    CHECK_EQ_INT(M_Control(0, &random, &input), m_Incoming);
    CHECK_EQ_INT(Player_GetHud(0).bombs, 1);
    CHECK_EQ_INT(random.cursor, 174);
}

TEST(defensive_retries_restore_position_and_keep_the_shared_target_marker)
{
    const MATH16_VECTOR boss = { 3000, 2000 };
    const PLAYER_INPUT input = { .result_frame = 28, .palette_tone = 100 };
    RANDOM random = M_Begin(1000);
    Target_Select(0, &boss);
    Collision_MarkRectangle(0, (MATH16_VECTOR) { 2304, 5376 }, 80, 80);
    CHECK_EQ_INT(M_Control(0, &random, &input), GAME_KEY_SHOT);
    CHECK(Bomb_IsActive(0));
    CHECK_EQ_INT(Target_TakeFormation(), 0);
    CHECK_EQ_INT(random.cursor, 173);
    M_CheckCenter(0, 2304, 5376);
    random = M_Begin(1000);
    M_Charge(0, &random, 1056);
    Target_Select(0, &boss);
    Collision_MarkRectangle(0, (MATH16_VECTOR) { 2304, 5376 }, 80, 80);
    CHECK_EQ_INT(M_Control(0, &random, &input), 0);
    CHECK(!Bomb_IsActive(0));
    M_CheckCenter(0, 2304, 5376);
    CHECK_EQ_INT(random.cursor, 173);
}

TEST(boss_aiming_uses_the_real_move_and_returns_the_boss_marker)
{
    RANDOM random = M_Begin(1000);
    const MATH16_VECTOR boss = { 3000, 2000 };
    const PLAYER_INPUT input = {
        .boss_target = &boss,
        .result_frame = 7,
        .palette_tone = 100,
    };
    CHECK_EQ_INT(M_Control(1, &random, &input), GAME_KEY_SHOT);
    M_CheckCenter(1, 2352, 5328);
    CHECK(!Bomb_IsActive(1));
    CHECK_EQ_INT(random.cursor, 173);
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
                         { last, sizeof(last) } },
        };
    }
    RANDOM random = M_Begin(1000);
    CHECK(Result_Ignore(Enemies_Begin(&formations)));
    Random_Seed(&random, 0x12345678);
    Enemies_BeginRound(&random, false);
    Enemies_UpdateFormations(0, false);
    const MATH16_VECTOR centers[2] = { { 2304, 5376 }, { 2304, 5376 } };
    Enemies_UpdateScripts(centers);
    MATH16_VECTOR target = Target_Select(0, nullptr);
    CHECK_EQ_INT(target.x, 2304);
    CHECK_EQ_INT(target.y, 2272);
    CHECK_EQ_INT(Target_TakeFormation(), 2);
    for (size_t i = 0; i < 4; i++) {
        Enemies_UpdateScripts(centers);
    }
    target = Target_Select(1, nullptr);
    CHECK_EQ_INT(target.x, 3328);
    CHECK_EQ_INT(target.y, 2784);
    CHECK_EQ_INT(Target_TakeFormation(), 0);
}

TEST(clipped_enemy_aim_keeps_its_marker_while_an_empty_pool_uses_none)
{
    static const uint8_t script[] = {
        16, 36, 0, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 3, 64, 0,
    };
    RANDOM random = M_Begin(1000);
    MATH16_VECTOR target = Target_Select(0, nullptr);
    CHECK_EQ_INT(Target_TakeFormation(), 255);
    CHECK_EQ_INT(target.x, 2304);
    CHECK_EQ_INT(target.y, 4800);
    FORMATIONS formations = m_Empty;
    for (size_t i = 0; i < 2; i++) {
        formations.items[i].scripts[0] =
            (ENEMY_SCRIPT) { script, sizeof(script) };
    }
    CHECK(Result_Ignore(Enemies_Begin(&formations)));
    Random_Seed(&random, 0x12345678);
    Enemies_BeginRound(&random, false);
    Enemies_UpdateFormations(0, false);
    const MATH16_VECTOR centers[2] = { { 2304, 5376 }, { 2304, 5376 } };
    Enemies_UpdateScripts(centers);
    target = Target_Select(0, nullptr);
    CHECK_EQ_INT(target.x, 2304);
    CHECK_EQ_INT(target.y, 4800);
    CHECK_EQ_INT(Target_TakeFormation(), 0);
}
