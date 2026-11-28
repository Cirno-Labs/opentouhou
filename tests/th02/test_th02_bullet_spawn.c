#include "tests/test.h"
#include "tests/th02/fakes/performance.h"
#include "tests/th02/fakes/random.h"
#include "tests/th02/th02_player_fixture.h"
#include "th02/bullets.c"
#include "th02/bullets.h"
#include "th02/player.h"
#include "th02/random.h"

#include <string.h>

TEST(spawn_checks_keep_order_and_easy_slow_cycle)
{
    Bullets_Init();
    Player_Init();
    fake_Performance.value = 0;
    m_Spawn.slow_cycle = 255;
    M_InitSpawn(0);
    CHECK_EQ_INT(m_Spawn.slow_cycle, 255);
    int16_t speed = 16;
    CHECK(!M_Tune(&speed));
    CHECK_EQ_INT(m_Spawn.slow_cycle, 0);
    CHECK_EQ_INT(speed, 16);
    CHECK(M_Tune(&speed));
    CHECK_EQ_INT(m_Spawn.slow_cycle, 1);
    CHECK_EQ_INT(speed, 6);
    CHECK(M_Skip(23, 10, false, &speed));
    m_Bomb.active = 1;
    CHECK(M_Skip(24, 10, false, &speed));
    m_Bomb.active = 0;
    CHECK(!M_Skip(24, 10, true, &speed));
    CHECK_EQ_INT(m_Spawn.slow_cycle, 1);
    CHECK_EQ_INT(speed, 6);
    M_InitSpawn(1);
    speed = 256;
    fake_Performance.value = 256;
    CHECK(!M_Tune(&speed));
    CHECK_EQ_INT(speed, 256);
    speed = 100;
    fake_Performance.value = -6;
    CHECK(!M_Tune(&speed));
    CHECK_EQ_INT(speed, 88);
}

TEST(spawn_bounds_and_layers_preserve_edges_and_partial_stops)
{
    CHECK(!M_Outside(24, 0));
    CHECK(!M_Outside(416, 383));
    CHECK(M_Outside(23, 0));
    CHECK(M_Outside(417, 383));
    CHECK(M_Outside(24, -1));
    CHECK(M_Outside(24, 384));
    Bullets_Init();
    M_InitSpawn(3);
    M_Layers(2);
    int16_t layer = 0;
    int16_t index = 17;
    int16_t speed = 33;
    CHECK(M_NextLayer(&layer, &index, &speed));
    CHECK_EQ_INT(layer, 1);
    CHECK_EQ_INT(index, 0);
    CHECK_EQ_INT(speed, 24);
    CHECK(M_NextLayer(&layer, &index, &speed));
    CHECK_EQ_INT(layer, 2);
    CHECK_EQ_INT(speed, 20);
    index = 7;
    CHECK(!M_NextLayer(&layer, &index, &speed));
    CHECK_EQ_INT(speed, 20);
    CHECK_EQ_INT(index, 7);
    layer = 0;
    speed = -3;
    CHECK(!M_NextLayer(&layer, &index, &speed));
    CHECK_EQ_INT(speed, 6);
    CHECK_EQ_INT(layer, 0);
    CHECK_EQ_INT(index, 7);
}

TEST(pattern_directions_preserve_order_mirroring_and_unknown_codes)
{
    const uint8_t angles[] = { 31, 1, 61, 227 };
    for (int16_t i = 0; i < 4; i++) {
        const BULLET_DIRECTION direction =
            M_Direction(BULLET_FAN4_WIDE_AIMED, i, 16, 48);
        CHECK_EQ_INT(direction.angle, angles[i]);
        CHECK(direction.aimed);
        CHECK(direction.last == (i == 3));
        CHECK_EQ_INT(direction.next_index, i + 1);
    }
    BULLET_DIRECTION direction = M_Direction(BULLET_MIRROR, 1, 30, 48);
    CHECK_EQ_INT(direction.angle, 98);
    CHECK(!direction.aimed);
    CHECK(direction.last);
    direction = M_Direction(BULLET_RING32, 31, 8, 48);
    CHECK_EQ_INT(direction.angle, 0);
    CHECK(direction.last);
    direction = M_Direction(BULLET_FAN3_WIDE, 4, 0, 48);
    CHECK_EQ_INT(direction.angle, 16);
    CHECK(!direction.last);
    direction = M_Direction(0x1234, INT16_MAX, 32, 48);
    CHECK(direction.aimed);
    CHECK(!direction.last);
    CHECK_EQ_INT(direction.angle, 32);
    CHECK_EQ_INT(direction.next_index, INT16_MIN);
}

TEST(random_direction_consumes_angle_then_speed_across_cursor_wrap)
{
    memset(&fake_Rng, 0, sizeof(fake_Rng));
    fake_Rng.seed = 123;
    fake_Rng.cursor = 255;
    fake_Rng.ring[255] = 32;
    fake_Rng.ring[0] = 255;
    const BULLET_DIRECTION direction =
        M_Direction(BULLET_RANDOM_SPEED, 250, 250, INT16_MAX);
    CHECK_EQ_INT(direction.angle, 26);
    CHECK_EQ_INT(direction.speed, -32738);
    CHECK_EQ_INT(direction.next_index, 251);
    CHECK(direction.last);
    CHECK(!direction.aimed);
    CHECK_EQ_INT(fake_Rng.cursor, 1);
    CHECK_EQ_INT(fake_Rng.seed, 123);
}
