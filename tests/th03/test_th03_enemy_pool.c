#include "tests/pc98/fakes/zun/random.h"
#include "tests/test.h"
#include "th03/collision.h"
#include "th03/combat.h"
#include "th03/display/video.h"
#include "th03/enemy_pool.h"

#include "core/base/arena.h"

static const uint8_t m_Linear[] = {
    0x10, 8, 8, 1, 2, 3, 3, 1, 2, 3, 4, 0, 0, 0, 1, 0, 16, 2, 3, 0, 0,
};

static const MATH16_VECTOR m_Players[2] = { { 2304, 5376 }, { 2304, 5376 } };
static const int16_t m_Shifts[2] = { 0, 0 };

static FORMATIONS M_Formations(const uint8_t *const data, const uint8_t size)
{
    FORMATIONS formations = { .count = 2 };
    for (size_t i = 0; i < 2; i++) {
        formations.items[i].count = 1;
        formations.items[i].scripts[0] = (ENEMY_SCRIPT) { data, size };
    }
    return formations;
}

static void M_Begin(const FORMATIONS *const formations)
{
    CHECK(Result_Ignore(EnemyPool_Begin(formations)));
    Random_Reset();
    Random_Seed(0x12345678);
    EnemyPool_BeginRound(false);
}

static PI_IMAGE M_Picture(ARENA *const arena)
{
    Video_Init(Arena_Allocator(arena));
    uint8_t *const pixels = Arena_Alloc(arena, 640 * 192);
    for (size_t y = 0; y < 192; y++) {
        for (size_t x = 0; x < 640; x++) {
            pixels[y * 640 + x] = 1 + (x / 16 + y / 16) % 15;
        }
    }
    return (PI_IMAGE) { .width = 640, .height = 192, .pixels = pixels };
}

static size_t M_Colored(void)
{
    size_t count = 0;
    for (size_t i = 0; i < VIDEO_VISIBLE_SIZE; i++) {
        count += g_Video->pages[0][i] != 0;
    }
    return count;
}

TEST(invalid_instruction_streams_fail_before_play)
{
    const uint8_t invalid[][4] = {
        { 0x80, 0, 0, 0 },
        { 1, 0, 0, 0 },
        { 0x10, 0, 0, 0 },
        { 3, 0, 3, 0 },
    };
    for (size_t i = 0; i < 4; i++) {
        FORMATIONS formations = M_Formations(invalid[i], sizeof(invalid[i]));
        CHECK(!Result_Ignore(EnemyPool_Begin(&formations)));
    }
    FORMATIONS formations = M_Formations(m_Linear, sizeof(m_Linear));
    formations.count = 1;
    CHECK(!Result_Ignore(EnemyPool_Begin(&formations)));
}

TEST(formation_randomization_matches_cold_and_retry_rng_draws)
{
    const FORMATIONS formations = M_Formations(m_Linear, sizeof(m_Linear));
    CHECK(Result_Ignore(EnemyPool_Begin(&formations)));
    Random_Reset();
    Random_Seed(0x12345678);
    RANDOM_STATE state = *g_Random;
    state.cursor = 93;
    FakeRandom_Set(&state);
    const RANDOM_STATE before = *g_Random;
    EnemyPool_BeginRound(false);
    CHECK_EQ_INT(g_Random->cursor, 93);
    CHECK(memcmp(g_Random->ring, before.ring, sizeof(g_Random->ring)) == 0);
    CHECK_EQ_INT(g_Random->seed, 0x1b6b8b4a);
    Random_Seed(4);
    EnemyPool_BeginRound(true);
    CHECK_EQ_INT(g_Random->seed, 0xfb9d5707);
    CHECK_EQ_INT(g_Random->cursor, 93);
}

TEST(spawn_wait_timeout_and_stop_are_visible_at_the_original_ticks)
{
    ARENA arena;
    Arena_Create(&arena, "enemy drawing", 1024 * 1024);
    const PI_IMAGE picture = M_Picture(&arena);
    const FORMATIONS formations = M_Formations(m_Linear, sizeof(m_Linear));
    M_Begin(&formations);
    EnemyPool_UpdateFormations(0, true);
    EnemyPool_UpdateScripts(m_Players);
    EnemyPool_Draw(&picture, m_Shifts);
    CHECK_EQ_INT(M_Colored(), 0);
    EnemyPool_UpdateFormations(0, false);
    EnemyPool_Draw(&picture, m_Shifts);
    CHECK_EQ_INT(M_Colored(), 0);
    for (size_t tick = 0; tick < 5; tick++) {
        EnemyPool_UpdateScripts(m_Players);
        Video_Clear();
        EnemyPool_Draw(&picture, m_Shifts);
        CHECK_EQ_INT(M_Colored(), 2 * 16 * 8);
    }
    EnemyPool_UpdateScripts(m_Players);
    Video_Clear();
    EnemyPool_Draw(&picture, m_Shifts);
    CHECK_EQ_INT(M_Colored(), 0);

    uint8_t early[sizeof(m_Linear)];
    memcpy(early, m_Linear, sizeof(early));
    early[14] = 8;
    const FORMATIONS stopped = M_Formations(early, sizeof(early));
    M_Begin(&stopped);
    EnemyPool_UpdateFormations(0, false);
    const MATH16_VECTOR targets[2] = { { 2304, 1024 }, { 2304, 1024 } };
    EnemyPool_UpdateScripts(targets);
    EnemyPool_UpdateScripts(targets);
    Video_Clear();
    EnemyPool_Draw(&picture, m_Shifts);
    CHECK_EQ_INT(M_Colored(), 0);
    Arena_Free(&arena);
}

TEST(all_speed_bands_select_sprite_size_and_health_cell_without_draw_mutation)
{
    ARENA arena;
    Arena_Create(&arena, "enemy size", 1024 * 1024);
    const PI_IMAGE picture = M_Picture(&arena);
    const FORMATIONS formations = M_Formations(m_Linear, sizeof(m_Linear));
    const int16_t source_x[4] = { 32, 32, 128, 80 };
    const int16_t source_y[4] = { 0, 16, 0, 0 };
    const uint8_t sizes[4] = { 16, 32, 48, 48 };
    for (uint8_t band = 0; band < 4; band++) {
        M_Begin(&formations);
        EnemyPool_UpdateFormations(band * 32, false);
        EnemyPool_UpdateScripts(m_Players);
        Video_Clear();
        EnemyPool_Draw(&picture, m_Shifts);
        CHECK_EQ_INT(M_Colored(), sizes[band] * sizes[band]);
        int16_t left = 0;
        int16_t top = 0;
        bool found = false;
        for (int16_t y = 0; y < 200 && !found; y++) {
            for (int16_t x = 0; x < 320; x++) {
                if (g_Video->pages[0][y * 640 + x] != 0) {
                    left = x;
                    top = y;
                    found = true;
                    break;
                }
            }
        }
        CHECK(found);
        CHECK_EQ_INT(
            g_Video->pages[0][top * 640 + left],
            picture.pixels[source_y[band] * 640 + source_x[band]]);
        const int16_t shifted[2] = { 3, -5 };
        Video_Clear();
        EnemyPool_Draw(&picture, shifted);
        CHECK_EQ_INT(
            g_Video->pages[0][top * 640 + left + 3],
            picture.pixels[source_y[band] * 640 + source_x[band]]);
        Video_Clear();
        EnemyPool_Draw(&picture, m_Shifts);
        CHECK_EQ_INT(
            g_Video->pages[0][top * 640 + left],
            picture.pixels[source_y[band] * 640 + source_x[band]]);
    }
    Arena_Free(&arena);
}

TEST(generated_movement_scripts_match_original_frame_sixteen_positions)
{
    static const struct {
        uint8_t code[7];
        uint8_t length;
        int16_t left;
        int16_t top;
    } cases[] = {
        { { 1, 64, 17, 64 }, 4, 232, 41 },
        { { 1, 32, 16, 0, 6, 64 }, 6, 225, 39 },
        { { 1, 32, 16, 0, 7, 33, 64 }, 7, 217, 43 },
        { { 2, 128, 35, 248, 64 }, 5, 242, 43 },
        { { 10, 64, 32, 8, 249, 253, 64 }, 7, 251, 39 },
        { { 4, 33, 248, 251, 64 }, 5, 222, 34 },
        { { 5, 33, 8, 251, 64 }, 5, 235, 40 },
    };
    ARENA arena;
    Arena_Create(&arena, "enemy motion", 1024 * 1024);
    const PI_IMAGE picture = M_Picture(&arena);
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        uint8_t script[22] = {};
        memcpy(script, m_Linear, 14);
        memcpy(script + 14, cases[i].code, cases[i].length);
        const FORMATIONS formations = M_Formations(script, sizeof(script));
        M_Begin(&formations);
        EnemyPool_UpdateFormations(0, false);
        for (size_t frame = 0; frame < 16; frame++) {
            EnemyPool_UpdateScripts(m_Players);
        }
        Video_Clear();
        EnemyPool_Draw(&picture, m_Shifts);
        CHECK_EQ_INT(M_Colored(), 256);
        for (size_t side = 0; side < 2; side++) {
            const int16_t left = cases[i].left + side * 320;
            for (size_t y = 0; y < 8; y++) {
                for (size_t x = 0; x < 16; x++) {
                    CHECK_EQ_INT(
                        g_Video->pages[0][(cases[i].top + y) * 640 + left + x],
                        3);
                }
            }
        }
    }
    Arena_Free(&arena);
}

TEST(enemy_scripts_stamp_spawned_enemies_into_each_players_collision_map)
{
    const FORMATIONS formations = M_Formations(m_Linear, sizeof(m_Linear));
    M_Begin(&formations);
    Collision_Clear();
    EnemyPool_UpdateFormations(0, false);
    MATH16_VECTOR position;
    CHECK(
        !Collision_Query(0, (MATH16_VECTOR) { 3584, 1024 }, 4, 100, &position));
    EnemyPool_UpdateScripts(m_Players);
    CHECK(
        Collision_Query(0, (MATH16_VECTOR) { 3584, 1024 }, 4, 100, &position));
    CHECK(
        Collision_Query(1, (MATH16_VECTOR) { 3584, 1024 }, 4, 100, &position));
    CHECK(
        !Collision_Query(0, (MATH16_VECTOR) { 1024, 1024 }, 4, 100, &position));
    Collision_Clear();
    for (size_t frame = 0; frame < 5; frame++) {
        EnemyPool_UpdateScripts(m_Players);
        Collision_Clear();
    }
    EnemyPool_UpdateScripts(m_Players);
    CHECK(
        !Collision_Query(0, (MATH16_VECTOR) { 3584, 1024 }, 4, 100, &position));
}

TEST(formations_fill_only_free_slots_when_explosions_saturate_the_pool)
{
    FORMATIONS formations = M_Formations(m_Linear, sizeof(m_Linear));
    for (uint8_t type = 0; type < formations.count; type++) {
        formations.items[type].count = 16;
        for (uint8_t script = 1; script < 16; script++) {
            formations.items[type].scripts[script] =
                formations.items[type].scripts[0];
        }
    }
    M_Begin(&formations);
    EnemyPool_UpdateFormations(0, false);
    EnemyPool_UpdateScripts(m_Players);
    const COMBAT_INPUT input = { .damage_all = { true, true } };
    Combat_HitEnemies(&input);
    for (uint8_t slot = 0; slot < 32; slot++) {
        CHECK_EQ_INT(g_EnemyPool->slots[slot].state, 9);
        CHECK_EQ_INT(g_EnemyPool->slots[slot].age, 0);
    }
    EnemyPool_UpdateScripts(m_Players);
    EnemyPool_UpdateFormations(0, false);
    EnemyPool_UpdateScripts(m_Players);
    for (uint8_t slot = 0; slot < 32; slot++) {
        CHECK_EQ_INT(g_EnemyPool->slots[slot].state, 9);
        CHECK_EQ_INT(g_EnemyPool->slots[slot].age, 2);
    }
    for (uint8_t slot = 32; slot < 40; slot++) {
        CHECK_EQ_INT(g_EnemyPool->slots[slot].state, 1);
        CHECK_EQ_INT(g_EnemyPool->slots[slot].player, 0);
    }
    EnemyPool_UpdateFormations(127, false);
    for (uint8_t slot = 0; slot < 32; slot++) {
        CHECK_EQ_INT(g_EnemyPool->slots[slot].age, 2);
    }
}
