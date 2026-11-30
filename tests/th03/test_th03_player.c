#include "tests/test.h"
#include "th03/display/video.h"
#include "th03/input.h"
#include "th03/player.h"

#include "core/base/arena.h"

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
            Player_UpdateMovement(0, GAME_KEY_RIGHT);
            Player_UpdateMovement(1, GAME_KEY_LEFT);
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
    Player_UpdateMovement(0, GAME_KEY_UP_LEFT);
    Player_UpdateMovement(0, GAME_KEY_UP | GAME_KEY_LEFT);
    Player_UpdateMovement(1, GAME_KEY_SHOT | GAME_KEY_BOMB);
    M_Draw(&fixture);
    M_CheckPose(0, 138, 157, 4);
    M_CheckPose(1, 464, 160, 3);
    Player_UpdateMovement(0, GAME_KEY_UP | GAME_KEY_DOWN | GAME_KEY_UP_LEFT);
    M_Draw(&fixture);
    M_CheckPose(0, 138, 157, 1);
    Arena_Free(&arena);
}

TEST(conflicting_keys_retry_once_without_replacing_the_previous_mask)
{
    ARENA arena;
    FIXTURE fixture = M_Fixture(&arena);
    M_Begin(0);
    Player_UpdateMovement(0, GAME_KEY_LEFT);
    Player_UpdateMovement(0, GAME_KEY_LEFT | GAME_KEY_RIGHT);
    Player_UpdateMovement(0, GAME_KEY_LEFT | GAME_KEY_RIGHT);
    M_Draw(&fixture);
    M_CheckPose(0, 148, 160, 7);
    Arena_Free(&arena);
}

TEST(round_retry_keeps_history_and_pose_until_the_next_movement_call)
{
    ARENA arena;
    FIXTURE fixture = M_Fixture(&arena);
    RANDOM random = M_Begin(0);
    Player_UpdateMovement(0, GAME_KEY_LEFT);
    Player_BeginRound(&random);
    M_Draw(&fixture);
    M_CheckPose(0, 144, 160, 4);
    Player_UpdateMovement(0, GAME_KEY_LEFT | GAME_KEY_RIGHT);
    M_Draw(&fixture);
    M_CheckPose(0, 148, 160, 7);
    M_Begin(0);
    Player_UpdateMovement(0, GAME_KEY_LEFT | GAME_KEY_RIGHT);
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
        Player_UpdateMovement(0, GAME_KEY_UP_LEFT);
        Player_UpdateMovement(1, GAME_KEY_DOWN_RIGHT);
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
