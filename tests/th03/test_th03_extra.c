#include "tests/test.h"
#include "th03/charge.h"
#include "th03/collision.h"
#include "th03/display/video.h"
#include "th03/effects.h"
#include "th03/extra.h"
#include "th03/player.h"
#include "th03/shots.h"

#include "core/base/arena.h"

static RANDOM m_Random;
static EXTRA_INPUT m_Input;
static const MATH16_VECTOR m_Center = { 2304, 3200 };

static void M_Begin(const uint8_t character)
{
    const uint8_t characters[2] = { character, character };
    Extra_Init(characters);
    Player_Init(characters);
    Charge_Init(characters);
    Effects_Init();
    Shots_Init();
    Collision_Init();
    Bullets_Init();
    Random_Init(&m_Random, 0x12345678);
    Random_Fill(&m_Random);
    memset(&m_Input, 0, sizeof(m_Input));
    m_Input.combat.speed = 64;
    m_Input.bullet_speed = 8;
    m_Input.kotohime_count = 6;
    m_Input.kotohime_type = BULLET_STANDARD;
    Player_RestoreCenter(0, m_Center);
    Player_RestoreCenter(1, m_Center);
}

TEST(saturated_allocations_preserve_each_familys_random_draw_order)
{
    const uint8_t draws[9] = { 16, 12, 14, 80, 32, 36, 24, 16, 16 };
    for (uint8_t c = 0; c < 9; c++) {
        for (uint8_t player = 0; player < 2; player++) {
            M_Begin(c);
            for (size_t i = 0; i < 20; i++) {
                Extra_Add(player, m_Center, &m_Random, &m_Input.combat);
            }
            CHECK_EQ_INT(m_Random.cursor, draws[c]);
            Extra_BeginRound();
            const uint8_t cursor = m_Random.cursor;
            Extra_Add(player, m_Center, &m_Random, &m_Input.combat);
            CHECK(m_Random.cursor != cursor);
        }
    }
}

TEST(all_nine_families_reach_visible_attack_frames)
{
    ARENA arena;
    Arena_Init(&arena, "TH03 Extra test", 2 * 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));
    uint8_t *const pixels = Arena_Alloc(&arena, 320 * 144);
    memset(pixels, 1, 320 * 144);
    const PI_IMAGE normal = { .width = 320, .height = 16, .pixels = pixels };
    const PI_IMAGE extra = { .width = 320, .height = 144, .pixels = pixels };
    uint8_t *const frame_pixels = Arena_Alloc(&arena, 640 * 48);
    memset(frame_pixels, 2, 640 * 48);
    const PI_IMAGE frame = { .width = 640,
                             .height = 48,
                             .pixels = frame_pixels };
    for (uint8_t c = 0; c < 9; c++) {
        for (uint8_t owner = 0; owner < 2; owner++) {
            M_Begin(c);
            Extra_Add(owner, m_Center, &m_Random, &m_Input.combat);
            bool visible = false;
            for (uint16_t tick = 0; tick < 240; tick++) {
                m_Input.combat.result_frame = tick;
                Bullets_BeginUpdate();
                Collision_Clear();
                Extra_Update(owner, &m_Random, &m_Input);
                Video_Clear();
                Extra_Draw(
                    owner, &normal, &extra, &frame,
                    m_Input.combat.foreground_shift);
                for (size_t pixel = 0; pixel < 128000; pixel++) {
                    visible |= g_Video->pages[0][pixel] != 0;
                }
            }
            CHECK(visible);
        }
    }
    Arena_Free(&arena);
}

TEST(extras_consume_real_shots_and_guard_banner_and_negative_target_y)
{
    M_Begin(0);
    const MATH16_VECTOR radius = { 256, 256 };
    Shots_Add(0, (MATH16_VECTOR) { 2304, 3072 }, 1);
    CHECK_EQ_INT(
        Combat_HitExtra(
            0, m_Center, radius, false, true, &m_Random, &m_Input.combat),
        0);
    CHECK_EQ_INT(
        Combat_HitExtra(
            0, (MATH16_VECTOR) { 2304, -1 }, radius, false, false, &m_Random,
            &m_Input.combat),
        0);
    CHECK_EQ_INT(
        Combat_HitExtra(
            0, m_Center, radius, false, false, &m_Random, &m_Input.combat),
        2);
    CHECK_EQ_INT(
        Combat_HitExtra(
            0, m_Center, radius, true, false, &m_Random, &m_Input.combat),
        1);
    m_Input.combat.result_frame = 1;
    CHECK_EQ_INT(
        Combat_HitExtra(
            0, m_Center, radius, true, false, &m_Random, &m_Input.combat),
        0);
}

TEST(extra_hit_queries_execute_all_nine_real_charge_families)
{
    const uint8_t damage[9] = { 1, 1, 1, 0, 3, 1, 4, 0, 0 };
    for (uint8_t c = 0; c < 9; c++) {
        M_Begin(c);
        Charge_Add(1, m_Center, &m_Random);
        CHECK_EQ_INT(
            Combat_HitExtra(
                1, m_Center, (MATH16_VECTOR) { 320, 320 }, false, false,
                &m_Random, &m_Input.combat),
            damage[c]);
    }
}
