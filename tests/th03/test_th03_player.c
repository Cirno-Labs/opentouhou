#include "tests/test.h"
#include "th03/collision.h"
#include "th03/display/video.h"
#include "th03/effects.h"
#include "th03/input.h"
#include "th03/player.h"

#include "core/base/arena.h"

static RANDOM m_Random;

typedef struct {
    BFNT patterns[2];
    const BFNT *banks[2];
} FIXTURE;

static FIXTURE M_Fixture(ARENA *const arena)
{
    Arena_Init(arena, "player poses", 1024 * 1024);
    Video_Init(Arena_Allocator(arena));
    FIXTURE fixture = {};
    for (size_t player = 0; player < 2; player++) {
        uint8_t *const pixels = Arena_Alloc(arena, 9 * 32 * 32);
        for (size_t image = 0; image < 9; image++) {
            memset(pixels + image * 1024, 1 + player * 2 + image, 1024);
        }
        fixture.patterns[player] = (BFNT) {
            .width = 32,
            .height = 32,
            .count = 9,
            .bits_per_pixel = 4,
            .pixels = pixels,
        };
    }
    return fixture;
}

static RANDOM M_Begin(const uint8_t character)
{
    const uint8_t characters[2] = { character, character };
    Player_Init(characters);
    RANDOM random;
    Random_Init(&random, 0x12345678);
    Player_BeginRound(&random);
    m_Random = random;
    return random;
}

static void M_Draw(FIXTURE *const fixture)
{
    fixture->banks[0] = &fixture->patterns[0];
    fixture->banks[1] = &fixture->patterns[1];
    const int16_t shifts[2] = { 0, 0 };
    Video_Clear();
    Player_DrawNormal(fixture->banks, shifts);
}

static void M_CheckPose(
    const uint8_t player, const int16_t left, const int16_t top,
    const uint8_t color)
{
    size_t count = 0;
    for (int16_t y = 0; y < 200; y++) {
        for (int16_t x = player * 320; x < player * 320 + 320; x++) {
            const uint8_t pixel = g_Video->pages[0][y * 640 + x];
            const bool inside =
                x >= left && x < left + 32 && y >= top && y < top + 32;
            if (pixel != 0) {
                count++;
            }
            CHECK_EQ_INT(pixel, inside ? color : 0);
        }
    }
    CHECK_EQ_INT(count, 1024);
}

TEST(all_characters_move_both_players_at_their_compiled_base_speeds)
{
    static const int16_t right[] = {
        160, 162, 160, 157, 161, 158, 162, 164, 164
    };
    static const int16_t left[] = {
        128, 126, 128, 131, 127, 130, 126, 124, 124
    };
    ARENA arena;
    FIXTURE fixture = M_Fixture(&arena);
    for (uint8_t character = 0; character < 9; character++) {
        M_Begin(character);
        for (size_t frame = 0; frame < 4; frame++) {
            Player_UpdateHuman(0, GAME_KEY_RIGHT, &m_Random);
            Player_UpdateHuman(1, GAME_KEY_LEFT, &m_Random);
        }
        M_Draw(&fixture);
        M_CheckPose(0, right[character], 160, 7);
        M_CheckPose(1, 320 + left[character], 160, 6);
    }
    Arena_Free(&arena);
}

TEST(dedicated_and_paired_diagonals_match_and_actions_do_not_move)
{
    ARENA arena;
    FIXTURE fixture = M_Fixture(&arena);
    M_Begin(0);
    Player_UpdateHuman(0, GAME_KEY_UP_LEFT, &m_Random);
    Player_UpdateHuman(0, GAME_KEY_UP | GAME_KEY_LEFT, &m_Random);
    Player_UpdateHuman(1, GAME_KEY_SHOT | GAME_KEY_BOMB, &m_Random);
    M_Draw(&fixture);
    M_CheckPose(0, 138, 157, 4);
    M_CheckPose(1, 464, 160, 3);
    Player_UpdateHuman(
        0, GAME_KEY_UP | GAME_KEY_DOWN | GAME_KEY_UP_LEFT, &m_Random);
    M_Draw(&fixture);
    M_CheckPose(0, 138, 157, 1);
    Arena_Free(&arena);
}

TEST(conflicting_keys_retry_once_without_replacing_the_previous_mask)
{
    ARENA arena;
    FIXTURE fixture = M_Fixture(&arena);
    M_Begin(0);
    Player_UpdateHuman(0, GAME_KEY_LEFT, &m_Random);
    Player_UpdateHuman(0, GAME_KEY_LEFT | GAME_KEY_RIGHT, &m_Random);
    Player_UpdateHuman(0, GAME_KEY_LEFT | GAME_KEY_RIGHT, &m_Random);
    M_Draw(&fixture);
    M_CheckPose(0, 148, 160, 7);
    Arena_Free(&arena);
}

TEST(round_retry_keeps_history_and_pose_until_the_next_movement_call)
{
    ARENA arena;
    FIXTURE fixture = M_Fixture(&arena);
    RANDOM random = M_Begin(0);
    Player_UpdateHuman(0, GAME_KEY_LEFT, &m_Random);
    Player_BeginRound(&random);
    M_Draw(&fixture);
    M_CheckPose(0, 144, 160, 4);
    Player_UpdateHuman(0, GAME_KEY_LEFT | GAME_KEY_RIGHT, &m_Random);
    M_Draw(&fixture);
    M_CheckPose(0, 148, 160, 7);
    M_Begin(0);
    Player_UpdateHuman(0, GAME_KEY_LEFT | GAME_KEY_RIGHT, &m_Random);
    M_Draw(&fixture);
    M_CheckPose(0, 144, 160, 1);
    Arena_Free(&arena);
}

TEST(movement_clamps_both_players_at_all_four_playfield_edges)
{
    ARENA arena;
    FIXTURE fixture = M_Fixture(&arena);
    M_Begin(7);
    for (size_t frame = 0; frame < 256; frame++) {
        Player_UpdateHuman(0, GAME_KEY_UP_LEFT, &m_Random);
        Player_UpdateHuman(1, GAME_KEY_DOWN_RIGHT, &m_Random);
    }
    M_Draw(&fixture);
    M_CheckPose(0, 8, 4, 4);
    M_CheckPose(1, 600, 168, 9);
    Arena_Free(&arena);
}

TEST(normal_draw_uses_current_foreground_shift_and_does_not_advance_state)
{
    ARENA arena;
    FIXTURE fixture = M_Fixture(&arena);
    M_Begin(0);
    M_Draw(&fixture);
    const int16_t shifts[2] = { 6, -6 };
    Video_Clear();
    Player_DrawNormal(fixture.banks, shifts);
    M_CheckPose(0, 150, 160, 1);
    M_CheckPose(1, 458, 160, 3);
    M_Draw(&fixture);
    M_CheckPose(0, 144, 160, 1);
    M_CheckPose(1, 464, 160, 3);
    Arena_Free(&arena);
}

TEST(round_threshold_rolls_leave_the_random_ring_and_cursor_untouched)
{
    const uint8_t characters[2] = { 0, 8 };
    Player_Init(characters);
    RANDOM random;
    Random_Init(&random, 0x12345678);
    random.cursor = 173;
    memset(random.bytes, 93, sizeof(random.bytes));
    const RANDOM before = random;
    Player_BeginRound(&random);
    CHECK_EQ_INT(random.cursor, 173);
    CHECK(memcmp(random.bytes, before.bytes, sizeof(random.bytes)) == 0);
    CHECK_EQ_INT(random.seed, 0x965e89f8);
}

static SESSION M_Session(void)
{
    const SETTINGS settings = {};
    SESSION session;
    Session_Init(&session, &settings);
    session.mode = SESSION_TWO_PLAYER;
    session.cpu[0] = false;
    session.cpu[1] = false;
    return session;
}

static void M_Wall(const uint8_t player)
{
    for (int16_t x = 0; x < 144; x++) {
        Collision_Vertical(player, (MATH16_VECTOR) { x * 32, 0 }, 0);
    }
}

static void M_Advance(const uint8_t player, const uint16_t frames)
{
    for (uint16_t i = 0; i < frames; i++) {
        Player_UpdateHuman(player, 0, &m_Random);
    }
}

TEST(initial_invincibility_expires_before_the_current_ticks_hit_query)
{
    M_Begin(0);
    Effects_Init();
    Collision_Init();
    M_Wall(0);
    SESSION session = M_Session();
    PLAYER_HIT hit = Player_CheckHit(0, &session, 0, 100, 0, false);
    CHECK(!hit.hit);
    CHECK_EQ_INT(hit.halfhearts, 10);
    M_Advance(0, 49);
    CHECK(!Player_CheckHit(0, &session, 0, 100, 0, false).hit);
    M_Advance(0, 1);
    hit = Player_CheckHit(0, &session, 0, 100, 0, false);
    CHECK(hit.hit && !hit.defeated);
    CHECK_EQ_INT(hit.halfhearts, 9);
    CHECK_EQ_INT(session.skill, 69);
    CHECK(!Player_CheckHit(0, &session, 0, 100, 0, false).hit);
}

TEST(halfheart_survival_floor_allows_only_the_final_hit_to_defeat)
{
    ARENA arena;
    FIXTURE fixture = M_Fixture(&arena);
    M_Begin(0);
    Effects_Init();
    Collision_Init();
    M_Wall(0);
    SESSION session = M_Session();
    const uint8_t health[] = { 9, 6, 3, 1, 0 };
    M_Advance(0, 50);
    for (size_t i = 0; i < 5; i++) {
        const PLAYER_HIT hit = Player_CheckHit(0, &session, 0, 100, 0, false);
        CHECK(hit.hit);
        CHECK_EQ_INT(hit.defeated, i == 4);
        CHECK_EQ_INT(hit.halfhearts, health[i]);
        if (i != 4) {
            M_Advance(0, 110);
        }
    }
    CHECK_EQ_INT(session.skill, 65);
    CHECK(!Player_CheckHit(0, &session, 0, 100, 0, false).hit);
    M_Draw(&fixture);
    for (size_t y = 0; y < 200; y++) {
        for (size_t x = 0; x < 320; x++) {
            CHECK_EQ_INT(g_Video->pages[0][y * 640 + x], 0);
        }
    }
    M_CheckPose(1, 464, 160, 3);
    M_Begin(0);
    M_Advance(0, 50);
    const PLAYER_HIT reset = Player_CheckHit(0, &session, 0, 100, 0, false);
    CHECK_EQ_INT(reset.halfhearts, 9);
    Arena_Free(&arena);
}

TEST(cpu_hit_bonus_and_player_zero_skill_update_follow_resident_flags)
{
    M_Begin(0);
    Effects_Init();
    Collision_Init();
    M_Wall(1);
    SESSION session = M_Session();
    session.cpu[1] = true;
    M_Advance(1, 50);
    PLAYER_HIT hit = Player_CheckHit(1, &session, 3, 100, 0, false);
    CHECK_EQ_INT(hit.halfhearts, 6);
    CHECK_EQ_INT(session.skill, 70);
    M_Advance(1, 110);
    hit = Player_CheckHit(1, &session, 3, 100, 0, false);
    CHECK_EQ_INT(hit.halfhearts, 1);
    CHECK_EQ_INT(session.skill, 70);
}

TEST(knockback_moves_for_thirty_two_ticks_then_retains_other_players_velocity)
{
    ARENA arena;
    FIXTURE fixture = M_Fixture(&arena);
    M_Begin(0);
    Effects_Init();
    Collision_Init();
    M_Wall(0);
    SESSION session = M_Session();
    M_Advance(0, 50);
    CHECK(Player_CheckHit(0, &session, 0, 100, 0, false).hit);
    const uint8_t cursor = m_Random.cursor;
    for (size_t i = 0; i < 32; i++) {
        const PLAYER_MOTION motion =
            Player_UpdateHuman(0, GAME_KEY_RIGHT, &m_Random);
        CHECK(motion.knockback);
        CHECK_EQ_INT(motion.knockback_started, i == 0);
        Player_UpdateHuman(1, GAME_KEY_RIGHT, &m_Random);
    }
    CHECK_EQ_INT(m_Random.cursor, (uint8_t)(cursor + 1));
    CHECK_EQ_INT(Player_GetCenter(0).x, 1312);
    const PLAYER_MOTION still =
        Player_UpdateHuman(0, GAME_KEY_RIGHT, &m_Random);
    CHECK(still.knockback && !still.knockback_started);
    M_Draw(&fixture);
    M_CheckPose(0, 82, 160, 7);
    for (size_t i = 0; i < 31; i++) {
        CHECK(Player_UpdateHuman(0, GAME_KEY_RIGHT, &m_Random).knockback);
    }
    CHECK_EQ_INT(Player_GetCenter(0).x, 1312);
    const PLAYER_MOTION terminal =
        Player_UpdateHuman(0, GAME_KEY_RIGHT, &m_Random);
    CHECK(terminal.knockback);
    CHECK_EQ_INT(Player_GetCenter(0).x, 1376);
    CHECK(!Player_UpdateHuman(0, GAME_KEY_RIGHT, &m_Random).knockback);
    CHECK_EQ_INT(Player_GetCenter(0).x, 1440);
    Arena_Free(&arena);
}

TEST(
    both_player_hits_overwrite_the_single_white_circle_without_using_enemy_slots)
{
    ARENA arena;
    M_Fixture(&arena);
    uint8_t *const pixels = Arena_Alloc(&arena, 640 * 48);
    memset(pixels, 1, 640 * 48);
    const PI_IMAGE frame = { .width = 640, .height = 48, .pixels = pixels };
    M_Begin(0);
    Effects_Init();
    Collision_Init();
    M_Wall(0);
    M_Wall(1);
    SESSION session = M_Session();
    M_Advance(0, 50);
    M_Advance(1, 50);
    CHECK(Player_CheckHit(0, &session, 0, 100, 6, false).hit);
    CHECK(Player_CheckHit(1, &session, 0, 100, -6, false).hit);
    Video_Clear();
    Effects_Draw(&frame, 0);
    CHECK_EQ_INT(g_Video->pages[0][164 * 640 + 142], 0);
    CHECK_EQ_INT(g_Video->pages[0][164 * 640 + 450], 15);
    Effects_AddHit(0, (MATH16_VECTOR) { 2304, 5376 }, 0);
    Video_Clear();
    Effects_Draw(&frame, 1);
    CHECK_EQ_INT(g_Video->pages[0][164 * 640 + 136], 12);
    CHECK_EQ_INT(g_Video->pages[0][164 * 640 + 450], 15);
    for (size_t i = 0; i < 16; i++) {
        Effects_Update();
    }
    Video_Clear();
    Effects_Draw(&frame, 0);
    CHECK_EQ_INT(g_Video->pages[0][164 * 640 + 450], 0);
    Arena_Free(&arena);
}

TEST(human_hit_queries_update_the_collision_position_retained_after_map_clear)
{
    M_Begin(0);
    Effects_Init();
    Collision_Init();
    M_Wall(0);
    SESSION session = M_Session();
    M_Advance(0, 50);
    CHECK(Player_CheckHit(0, &session, 0, 100, 0, false).hit);
    const MATH16_VECTOR hit = Collision_GetLastHit();
    CHECK_EQ_INT(hit.x, 2048);
    CHECK_EQ_INT(hit.y, 5312);
    Collision_Clear();
    CHECK_EQ_INT(Collision_GetLastHit().x, hit.x);
    CHECK_EQ_INT(Collision_GetLastHit().y, hit.y);
    Collision_Init();
    CHECK_EQ_INT(Collision_GetLastHit().x, 0);
    CHECK_EQ_INT(Collision_GetLastHit().y, 0);
}
