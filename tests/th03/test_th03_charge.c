#include "tests/test.h"
#include "th03/charge.h"
#include "th03/display/video.h"
#include "th03/effects.h"
#include "th03/player.h"
#include "th03/target.h"

#include "core/base/arena.h"

static RANDOM m_Random;
static const MATH16_VECTOR m_Center = { 2304, 5376 };
static const MATH16_VECTOR m_Radius = { 320, 320 };

static void M_Begin(const uint8_t character)
{
    const uint8_t characters[2] = { character, character };
    Player_Init(characters);
    Random_Init(&m_Random, 0x12345678);
    Player_BeginRound(&m_Random);
    Random_Fill(&m_Random);
    Charge_Init(characters);
    Charge_BeginRound();
    Effects_Init();
    Target_Init();
}

static CHARGE_HIT M_Hit(const uint8_t player, const uint16_t frame)
{
    return Charge_Hit(player, m_Center, m_Radius, frame, &m_Random, 0);
}

TEST(all_nine_families_report_their_initial_damage_and_sound_contracts)
{
    const uint8_t damage[9] = { 1, 1, 1, 0, 3, 1, 4, 0, 0 };
    for (uint8_t character = 0; character < 9; character++) {
        for (uint8_t player = 0; player < 2; player++) {
            M_Begin(character);
            CHECK_EQ_INT(
                Charge_Add(player, m_Center, &m_Random),
                character == 2 || character == 4 ? 6 : -1);
            const uint8_t cursor = m_Random.cursor;
            const CHARGE_HIT hit = M_Hit(player, 0);
            CHECK_EQ_INT(hit.damage, damage[character]);
            CHECK_EQ_INT(hit.one_hit, character == 4);
            CHECK_EQ_INT(hit.sound, character == 8 ? 7 : -1);
            CHECK_EQ_INT(
                m_Random.cursor,
                (uint8_t)(cursor
                          + (character == 6        ? 8
                                 : hit.damage != 0 ? 2
                                                   : 0)));
        }
    }
}

TEST(reimu_hyper_changes_the_hit_cadence_for_both_player_pools)
{
    M_Begin(0);
    Charge_Add(0, m_Center, &m_Random);
    CHECK_EQ_INT(M_Hit(0, 1).damage, 0);
    Charge_AddHyper(1, m_Center, &m_Random);
    CHECK_EQ_INT(M_Hit(0, 1).damage, 1);
    Charge_Add(1, m_Center, &m_Random);
    CHECK_EQ_INT(M_Hit(0, 1).damage, 0);
    CHECK_EQ_INT(M_Hit(0, 2).damage, 1);
}

TEST(reimu_hyper_saturation_drops_the_new_projectile_until_the_round_reset)
{
    M_Begin(0);
    for (size_t i = 0; i < 12; i++) {
        Charge_AddHyper(0, m_Center, &m_Random);
    }
    const MATH16_VECTOR other = { 1200, 1200 };
    Charge_AddHyper(0, other, &m_Random);
    CHECK_EQ_INT(Charge_Hit(0, other, m_Radius, 0, &m_Random, 0).damage, 0);
    Charge_BeginRound();
    Charge_AddHyper(0, other, &m_Random);
    CHECK_EQ_INT(Charge_Hit(0, other, m_Radius, 0, &m_Random, 0).damage, 1);
}

TEST(mima_round_reset_retains_the_controller_and_resumes_its_schedule)
{
    M_Begin(1);
    Charge_Add(0, m_Center, &m_Random);
    for (size_t i = 0; i < 3; i++) {
        CHECK_EQ_INT(Charge_Update(0, nullptr), -1);
    }
    CHECK_EQ_INT(Charge_Update(0, nullptr), 13);
    Charge_BeginRound();
    CHECK_EQ_INT(M_Hit(0, 0).damage, 0);
    for (size_t i = 0; i < 3; i++) {
        CHECK_EQ_INT(Charge_Update(0, nullptr), -1);
    }
    CHECK_EQ_INT(Charge_Update(0, nullptr), 13);
    CHECK_EQ_INT(M_Hit(0, 0).damage, 1);
}

TEST(marisa_beam_hits_above_its_head_and_expires_after_thirty_seven_updates)
{
    M_Begin(2);
    CHECK_EQ_INT(Charge_Add(0, m_Center, &m_Random), 6);
    const MATH16_VECTOR above = { m_Center.x, 1200 };
    CHECK_EQ_INT(Charge_Hit(0, above, m_Radius, 0, &m_Random, 0).damage, 1);
    for (size_t i = 0; i < 36; i++) {
        Charge_Update(0, nullptr);
    }
    CHECK_EQ_INT(Charge_Hit(0, above, m_Radius, 0, &m_Random, 0).damage, 1);
    Charge_Update(0, nullptr);
    CHECK_EQ_INT(Charge_Hit(0, above, m_Radius, 0, &m_Random, 0).damage, 0);
}

TEST(ellen_waits_for_its_launch_tick_and_consumes_projectiles_on_hit)
{
    M_Begin(3);
    const uint8_t cursor = m_Random.cursor;
    Charge_Add(0, m_Center, &m_Random);
    CHECK_EQ_INT(m_Random.cursor, (uint8_t)(cursor + 32));
    CHECK_EQ_INT(M_Hit(0, 0).damage, 0);
    CHECK_EQ_INT(Charge_Update(0, nullptr), 1);
    CHECK_EQ_INT(M_Hit(0, 0).damage, 2);
    CHECK_EQ_INT(M_Hit(0, 0).damage, 0);
}

TEST(ellen_reuses_the_previous_velocity_on_the_first_active_tick)
{
    M_Begin(3);
    RANDOM expected = m_Random;
    Random_Ring(&expected);
    const uint8_t angle = (uint8_t)Random_Ring(&expected);
    Charge_AddHyper(0, m_Center, &m_Random);
    Charge_AddHyper(0, m_Center, &m_Random);
    Charge_Update(0, nullptr);
    const MATH16_VECTOR velocity = Math16_Vector(78, angle);
    Charge_Add(0, m_Center, &m_Random);
    Charge_Update(0, nullptr);
    Charge_Update(0, nullptr);
    MATH16_VECTOR target = { m_Center.x + velocity.x, m_Center.y + velocity.y };
    if (velocity.x != 0) {
        target.x += velocity.x > 0 ? 160 : -160;
    } else {
        target.y += velocity.y > 0 ? 160 : -160;
    }
    CHECK_EQ_INT(
        Charge_Hit(0, target, (MATH16_VECTOR) { 160, 160 }, 0, &m_Random, 0)
            .damage,
        2);
}

TEST(kana_field_survives_the_partial_round_reset)
{
    M_Begin(5);
    Charge_Add(0, m_Center, &m_Random);
    Charge_BeginRound();
    CHECK_EQ_INT(M_Hit(0, 0).damage, 1);
}

TEST(chiyuri_and_yumemi_separate_launch_events_from_damage)
{
    M_Begin(7);
    Charge_Add(0, m_Center, &m_Random);
    CHECK_EQ_INT(M_Hit(0, 0).damage, 0);
    CHECK_EQ_INT(Charge_Update(0, nullptr), 15);
    CHECK_EQ_INT(M_Hit(0, 0).damage, 1);
    M_Begin(8);
    Charge_Add(0, m_Center, &m_Random);
    const uint8_t cursor = m_Random.cursor;
    const CHARGE_HIT trigger = M_Hit(0, 0);
    CHECK_EQ_INT(trigger.damage, 0);
    CHECK_EQ_INT(trigger.sound, 7);
    CHECK_EQ_INT(m_Random.cursor, cursor);
    const CHARGE_HIT blast = M_Hit(0, 0);
    CHECK_EQ_INT(blast.damage, 1);
    CHECK_EQ_INT(blast.sound, -1);
}

TEST(draws_are_read_only_for_every_charge_family)
{
    ARENA arena;
    Arena_Init(&arena, "charge drawing", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));
    uint8_t *const normal_pixels = Arena_Alloc(&arena, 320 * 16);
    uint8_t *const extra_pixels = Arena_Alloc(&arena, 320 * 144);
    uint8_t *const before = Arena_Alloc(&arena, 128000);
    memset(normal_pixels, 1, 320 * 16);
    memset(extra_pixels, 1, 320 * 144);
    const PI_IMAGE normal = { .width = 320,
                              .height = 16,
                              .pixels = normal_pixels };
    const PI_IMAGE extra = { .width = 320,
                             .height = 144,
                             .pixels = extra_pixels };
    for (uint8_t character = 0; character < 9; character++) {
        M_Begin(character);
        Charge_Add(0, m_Center, &m_Random);
        Charge_Update(0, nullptr);
        const uint8_t cursor = m_Random.cursor;
        Video_Clear();
        Charge_Draw(0, &normal, &extra, 0, 0);
        size_t colored = 0;
        for (size_t i = 0; i < 128000; i++) {
            colored += g_Video->pages[0][i] != 0;
        }
        CHECK(colored != 0);
        memcpy(before, g_Video->pages[0], 128000);
        Video_Clear();
        Charge_Draw(0, &normal, &extra, 0, 0);
        CHECK(memcmp(before, g_Video->pages[0], 128000) == 0);
        CHECK_EQ_INT(m_Random.cursor, cursor);
    }
    Arena_Free(&arena);
}

TEST(rikako_hyper_field_survives_round_reset_until_hyper_ends)
{
    for (uint8_t player = 0; player < 2; player++) {
        M_Begin(6);
        Charge_AddHyper(player, m_Center, &m_Random);
        Charge_BeginRound();
        CHECK_EQ_INT(M_Hit(player, 0).damage, 4);
        Charge_EndHyper(player);
        CHECK_EQ_INT(M_Hit(player, 0).damage, 0);
    }
}
