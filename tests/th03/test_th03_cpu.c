#include "tests/test.h"
#include "th03/collision.h"
#include "th03/cpu.h"
#include "th03/enemies.h"
#include "th03/player.h"
#include "th03/target.h"

static const uint8_t m_Stop[] = { 0 };
static const FORMATIONS m_Empty = {
    .count = 2,
    .items = {
        { .count = 1, .scripts = { { m_Stop, 1 } } },
        { .count = 1, .scripts = { { m_Stop, 1 } } },
    },
};

static RANDOM M_Begin(const uint16_t safety)
{
    const uint8_t characters[2] = { 0, 0 };
    Player_Init(characters);
    Cpu_Init();
    Target_Init();
    Collision_Clear();
    CHECK(Result_Ignore(Enemies_Begin(&m_Empty)));
    RANDOM random;
    Random_Init(&random, 0x12345678);
    Player_BeginRound(&random);
    random.cursor = 173;
    const uint16_t safeties[2] = { safety, safety };
    Cpu_BeginRound(safeties);
    return random;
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
    const CPU_INPUT input = { .result_frame = 1, .palette_tone = 100 };
    CPU_ACTION action = Cpu_Update(0, &random, input);
    CHECK_EQ_INT(random.cursor, 173);
    CHECK_EQ_INT(action.formation, 255);
    CHECK(!action.hit && !action.bomb);
    M_CheckCenter(0, 2304, 5376);
    action = Cpu_Update(0, &random, input);
    CHECK_EQ_INT(random.cursor, 174);
    CHECK_EQ_INT(action.formation, 255);
    CHECK(!action.hit && !action.bomb);
    const uint16_t safeties[2] = { 1, 1 };
    Cpu_BeginRound(safeties);
    Cpu_Update(0, &random, input);
    CHECK_EQ_INT(random.cursor, 174);
}

TEST(offensive_hits_draw_bomb_rng_only_at_or_below_charge_limit)
{
    for (uint8_t player = 0; player < 2; player++) {
        RANDOM random = M_Begin(0);
        Collision_Rectangle(player, (MATH16_VECTOR) { 2304, 5376 }, 6, 6);
        CPU_INPUT input = {
            .result_frame = 1,
            .gauge_charged = 1280,
            .palette_tone = 100,
        };
        CPU_ACTION action = Cpu_Update(player, &random, input);
        CHECK(action.bomb && !action.hit);
        CHECK_EQ_INT(random.cursor, 175);
        input.gauge_charged = 1281;
        action = Cpu_Update(player, &random, input);
        CHECK(!action.bomb && action.hit);
        CHECK_EQ_INT(random.cursor, 176);
    }
}

TEST(protection_and_missed_queries_preserve_the_incoming_hit_flag)
{
    RANDOM random = M_Begin(0);
    CPU_INPUT input = {
        .result_frame = 1,
        .gauge_charged = 1281,
        .palette_tone = 100,
        .protected = true,
        .hit = true,
    };
    CPU_ACTION action = Cpu_Update(0, &random, input);
    CHECK(action.hit && !action.bomb);
    CHECK_EQ_INT(random.cursor, 174);
    input.protected = false;
    action = Cpu_Update(0, &random, input);
    CHECK(action.hit && !action.bomb);
    CHECK_EQ_INT(random.cursor, 175);
    input.hit = false;
    action = Cpu_Update(0, &random, input);
    CHECK(!action.hit && !action.bomb);
}

TEST(defensive_retries_restore_position_and_keep_the_shared_target_marker)
{
    RANDOM random = M_Begin(1000);
    const MATH16_VECTOR boss = { 3000, 2000 };
    Target_Select(0, &boss);
    Collision_Rectangle(0, (MATH16_VECTOR) { 2304, 5376 }, 80, 80);
    CPU_INPUT input = { .result_frame = 0, .palette_tone = 100 };
    CPU_ACTION action = Cpu_Update(0, &random, input);
    CHECK(action.bomb && !action.hit);
    CHECK_EQ_INT(action.formation, 254);
    CHECK_EQ_INT(Target_TakeFormation(), 0);
    CHECK_EQ_INT(random.cursor, 173);
    M_CheckCenter(0, 2304, 5376);
    input.gauge_charged = 1025;
    action = Cpu_Update(0, &random, input);
    CHECK(!action.bomb && action.hit);
    M_CheckCenter(0, 2304, 5376);
    CHECK_EQ_INT(random.cursor, 173);
}

TEST(boss_aiming_uses_the_real_move_and_returns_the_boss_marker)
{
    RANDOM random = M_Begin(1000);
    const MATH16_VECTOR boss = { 3000, 2000 };
    const CPU_INPUT input = {
        .boss_target = &boss,
        .result_frame = 1,
        .palette_tone = 100,
    };
    const CPU_ACTION action = Cpu_Update(1, &random, input);
    M_CheckCenter(1, 2352, 5328);
    CHECK_EQ_INT(action.formation, 254);
    CHECK(!action.hit && !action.bomb);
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
