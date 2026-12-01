#include "tests/test.h"
#include "th03/bullets.h"
#include "th03/charge.h"
#include "th03/collision.h"
#include "th03/display/video.h"
#include "th03/effects.h"
#include "th03/extra.h"
#include "th03/player.h"
#include "th03/random.h"
#include "th03/shots.h"

#include "core/base/arena.h"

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
    Random_Reset();
    Random_Seed(0x12345678);
    Random_Fill();
    memset(&m_Input, 0, sizeof(m_Input));
    m_Input.frame.speed = 64;
    m_Input.bullet_speed = 8;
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
                Extra_Add(player, m_Center, &m_Input.frame);
            }
            CHECK_EQ_INT(g_Random->cursor, draws[c]);
            Extra_BeginRound();
            const uint8_t cursor = g_Random->cursor;
            Extra_Add(player, m_Center, &m_Input.frame);
            CHECK(g_Random->cursor != cursor);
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
            Extra_Add(owner, m_Center, &m_Input.frame);
            bool visible = false;
            for (uint16_t tick = 0; tick < 240; tick++) {
                m_Input.frame.result_frame = tick;
                Bullets_BeginUpdate();
                Collision_Clear();
                Extra_Update(owner, &m_Input);
                Video_Clear();
                Extra_Draw(
                    owner, &normal, &extra, &frame,
                    m_Input.frame.foreground_shift);
                for (size_t pixel = 0; pixel < 128000; pixel++) {
                    visible |= g_Video->pages[0][pixel] != 0;
                }
            }
            CHECK(visible);
        }
    }
    Arena_Free(&arena);
}

TEST(extra_appearance_clips_a_whole_column_at_the_screen_boundary)
{
    ARENA arena;
    Arena_Init(&arena, "TH03 Extra clipping test", 2 * 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));
    uint8_t *const pixels = Arena_Alloc(&arena, 320 * 144);
    memset(pixels, 0, 320 * 144);
    const PI_IMAGE normal = { .width = 320, .height = 16, .pixels = pixels };
    const PI_IMAGE extra = { .width = 320, .height = 144, .pixels = pixels };
    uint8_t *const frame_pixels = Arena_Alloc(&arena, 640 * 48);
    memset(frame_pixels, 2, 640 * 48);
    const PI_IMAGE frame = { .width = 640,
                             .height = 48,
                             .pixels = frame_pixels };
    M_Begin(CHARACTER_MARISA);
    Extra_AddSpecial(0, (MATH16_VECTOR) { 4464, 5888 }, 0, 0, &m_Input.frame);
    Extra_Draw(0, &normal, &extra, &frame, m_Input.frame.foreground_shift);
    for (size_t y = 0; y < 200; y++) {
        for (size_t x = 0; x < 640; x++) {
            const uint8_t expected = y >= 180 && x >= 591 && x <= 622 ? 2 : 0;
            CHECK_EQ_INT(g_Video->pages[0][y * 640 + x], expected);
        }
    }
    Arena_Free(&arena);
}

TEST(kotohime_beams_clip_whole_columns_at_both_screen_edges)
{
    ARENA arena;
    Arena_Init(&arena, "TH03 Kotohime clipping test", 2 * 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));
    uint8_t *const pixels = Arena_Alloc(&arena, 320 * 128);
    memset(pixels, 3, 320 * 128);
    const PI_IMAGE normal = { .width = 320, .height = 16, .pixels = pixels };
    const PI_IMAGE extra = { .width = 320, .height = 128, .pixels = pixels };
    uint8_t *const frame_pixels = Arena_Alloc(&arena, 640 * 48);
    memset(frame_pixels, 0, 640 * 48);
    const PI_IMAGE frame = { .width = 640,
                             .height = 48,
                             .pixels = frame_pixels };
    for (uint8_t owner = 0; owner < 2; owner++) {
        for (uint8_t special = 0; special < 2; special++) {
            M_Begin(CHARACTER_KOTOHIME);
            if (special != 0) {
                Extra_AddSpecial(owner, m_Center, 0, 0, &m_Input.frame);
            } else {
                Extra_Add(owner, m_Center, &m_Input.frame);
            }
            const uint8_t other = owner ^ 1;
            int16_t shift[2] = { 160, -160 };
            int32_t first = -1;
            for (uint16_t tick = 0; tick < 240 && first < 0; tick++) {
                m_Input.frame.result_frame = tick;
                Bullets_BeginUpdate();
                Collision_Clear();
                Extra_Update(owner, &m_Input);
                Video_Clear();
                Extra_Draw(owner, &normal, &extra, &frame, shift);
                for (int32_t pixel = 0; pixel < 128000; pixel++) {
                    if (g_Video->pages[0][pixel] != 0) {
                        first = pixel;
                        break;
                    }
                }
            }
            CHECK(first >= 0);
            const int32_t left = first % 640;
            const int32_t top = first / 640;
            const int32_t width = special != 0 ? 64 : 32;
            const int32_t height = special != 0 ? 32 : 16;
            const int16_t centered_shift = shift[other];
            for (uint8_t edge = 0; edge < 2; edge++) {
                const int32_t target = edge == 0 ? -1 : 639 - width;
                shift[other] = centered_shift + target - left;
                Video_Clear();
                Extra_Draw(owner, &normal, &extra, &frame, shift);
                for (int32_t y = 0; y < 200; y++) {
                    for (int32_t x = 0; x < 640; x++) {
                        const int32_t start = edge == 0 ? 15 : target;
                        const uint8_t expected = y >= top && y < top + height
                                && x >= start && x < start + width - 16
                            ? 3
                            : 0;
                        CHECK_EQ_INT(g_Video->pages[0][y * 640 + x], expected);
                    }
                }
            }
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
        Player_HitAttack(0, m_Center, radius, false, true, &m_Input.frame), 0);
    CHECK_EQ_INT(
        Player_HitAttack(
            0, (MATH16_VECTOR) { 2304, -1 }, radius, false, false,
            &m_Input.frame),
        0);
    CHECK_EQ_INT(
        Player_HitAttack(0, m_Center, radius, false, false, &m_Input.frame), 2);
    CHECK_EQ_INT(
        Player_HitAttack(0, m_Center, radius, true, false, &m_Input.frame), 1);
    m_Input.frame.result_frame = 1;
    CHECK_EQ_INT(
        Player_HitAttack(0, m_Center, radius, true, false, &m_Input.frame), 0);
}

TEST(extra_hit_queries_execute_all_nine_real_charge_families)
{
    const uint8_t damage[9] = { 1, 1, 1, 0, 3, 1, 4, 0, 0 };
    for (uint8_t c = 0; c < 9; c++) {
        M_Begin(c);
        Charge_Add(1, m_Center);
        CHECK_EQ_INT(
            Player_HitAttack(
                1, m_Center, (MATH16_VECTOR) { 320, 320 }, false, false,
                &m_Input.frame),
            damage[c]);
    }
}
