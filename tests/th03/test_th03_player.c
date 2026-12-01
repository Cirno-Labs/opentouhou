#include "tests/test.h"
#include "th03/audio.h"
#include "th03/bomb.h"
#include "th03/charge.h"
#include "th03/collision.h"
#include "th03/display/video.h"
#include "th03/effects.h"
#include "th03/gauge.h"
#include "th03/input.h"
#include "th03/player.h"
#include "th03/shots.h"

#include "core/base/arena.h"

static RANDOM m_Random;
static SESSION m_ControlSession;
static size_t m_KnockbackSounds;

void Audio_PlayEffect(const int16_t effect)
{
    if (effect == 2) {
        m_KnockbackSounds++;
    }
}

static PLAYER_ACTION M_Update(
    const uint8_t player, const uint16_t keys, RANDOM *const random)
{
    const PLAYER_INPUT input = { .palette_tone = 100 };
    return Player_Update(player, keys, random, &m_ControlSession, &input);
}

typedef struct {
    BFNT patterns[2];
    const BFNT *banks[2];
    PI_IMAGE enemy;
    BFNT rings;
} FIXTURE;

static FIXTURE M_Fixture(ARENA *const arena)
{
    Arena_Init(arena, "player poses", 1024 * 1024);
    Video_Init(Arena_Allocator(arena));
    FIXTURE fixture = {};
    uint8_t *const enemy = Arena_Alloc(arena, 640 * 192);
    memset(enemy, 0, 640 * 192);
    fixture.enemy = (PI_IMAGE) { .width = 640, .height = 192, .pixels = enemy };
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
    fixture.rings = (BFNT) {
        .width = 32,
        .height = 16,
        .count = 16,
        .bits_per_pixel = 4,
        .pixels = Arena_AllocZ(arena, 16 * 32 * 16),
    };
    return fixture;
}

static RANDOM M_Begin(const uint8_t character)
{
    const uint8_t characters[2] = { character, character };
    Player_Init(characters);
    Bomb_Init(characters);
    Charge_Init(characters);
    Gauge_Init(characters);
    Shots_Init();
    const SETTINGS settings = {};
    Session_Init(&m_ControlSession, &settings);
    m_ControlSession.cpu[0] = false;
    m_ControlSession.cpu[1] = false;
    m_KnockbackSounds = 0;
    RANDOM random;
    Random_Init(&random, 0x12345678);
    Player_BeginRound(&random, (const uint16_t[2]) { 0, 0 });
    m_Random = random;
    return random;
}

static void M_Draw(FIXTURE *const fixture)
{
    fixture->banks[0] = &fixture->patterns[0];
    fixture->banks[1] = &fixture->patterns[1];
    const int16_t shifts[2] = { 0, 0 };
    Video_Clear();
    Player_Draw(
        fixture->banks, &fixture->rings, &fixture->enemy, shifts, 0, false);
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
            M_Update(0, GAME_KEY_RIGHT, &m_Random);
            M_Update(1, GAME_KEY_LEFT, &m_Random);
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
    M_Update(0, GAME_KEY_UP_LEFT, &m_Random);
    M_Update(0, GAME_KEY_UP | GAME_KEY_LEFT, &m_Random);
    M_Update(1, GAME_KEY_SHOT | GAME_KEY_BOMB, &m_Random);
    M_Draw(&fixture);
    M_CheckPose(0, 138, 157, 4);
    M_CheckPose(1, 464, 160, 3);
    M_Update(0, GAME_KEY_UP | GAME_KEY_DOWN | GAME_KEY_UP_LEFT, &m_Random);
    M_Draw(&fixture);
    M_CheckPose(0, 138, 157, 1);
    Arena_Free(&arena);
}

TEST(conflicting_keys_retry_once_without_replacing_the_previous_mask)
{
    ARENA arena;
    FIXTURE fixture = M_Fixture(&arena);
    M_Begin(0);
    M_Update(0, GAME_KEY_LEFT, &m_Random);
    M_Update(0, GAME_KEY_LEFT | GAME_KEY_RIGHT, &m_Random);
    M_Update(0, GAME_KEY_LEFT | GAME_KEY_RIGHT, &m_Random);
    M_Draw(&fixture);
    M_CheckPose(0, 148, 160, 7);
    Arena_Free(&arena);
}

TEST(round_retry_keeps_history_and_pose_until_the_next_movement_call)
{
    ARENA arena;
    FIXTURE fixture = M_Fixture(&arena);
    RANDOM random = M_Begin(0);
    M_Update(0, GAME_KEY_LEFT, &m_Random);
    Player_BeginRound(&random, (const uint16_t[2]) { 0, 0 });
    M_Draw(&fixture);
    M_CheckPose(0, 144, 160, 4);
    M_Update(0, GAME_KEY_LEFT | GAME_KEY_RIGHT, &m_Random);
    M_Draw(&fixture);
    M_CheckPose(0, 148, 160, 7);
    M_Begin(0);
    M_Update(0, GAME_KEY_LEFT | GAME_KEY_RIGHT, &m_Random);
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
        M_Update(0, GAME_KEY_UP_LEFT, &m_Random);
        M_Update(1, GAME_KEY_DOWN_RIGHT, &m_Random);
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
    Player_Draw(
        fixture.banks, &fixture.rings, &fixture.enemy, shifts, 0, false);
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
    Bomb_Init(characters);
    Charge_Init(characters);
    Gauge_Init(characters);
    Shots_Init();
    const SETTINGS settings = {};
    Session_Init(&m_ControlSession, &settings);
    m_ControlSession.cpu[0] = false;
    m_ControlSession.cpu[1] = false;
    m_KnockbackSounds = 0;
    RANDOM random;
    Random_Init(&random, 0x12345678);
    random.cursor = 173;
    memset(random.bytes, 93, sizeof(random.bytes));
    const RANDOM before = random;
    Player_BeginRound(&random, (const uint16_t[2]) { 0, 0 });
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
        Collision_MarkColumn(player, (MATH16_VECTOR) { x * 32, 0 }, 0);
    }
}

static void M_Advance(const uint8_t player, const uint16_t frames)
{
    for (uint16_t i = 0; i < frames; i++) {
        M_Update(player, 0, &m_Random);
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
        const PLAYER_ACTION motion = M_Update(0, GAME_KEY_RIGHT, &m_Random);
        CHECK(motion.suppress_collision);
        CHECK_EQ_INT(m_KnockbackSounds, 1);
        M_Update(1, GAME_KEY_RIGHT, &m_Random);
    }
    CHECK_EQ_INT(m_Random.cursor, (uint8_t)(cursor + 1));
    CHECK_EQ_INT(Player_GetCenter(0).x, 1312);
    const PLAYER_ACTION still = M_Update(0, GAME_KEY_RIGHT, &m_Random);
    CHECK(still.suppress_collision);
    CHECK_EQ_INT(m_KnockbackSounds, 1);
    M_Draw(&fixture);
    M_CheckPose(0, 82, 160, 7);
    for (size_t i = 0; i < 31; i++) {
        CHECK(M_Update(0, GAME_KEY_RIGHT, &m_Random).suppress_collision);
    }
    CHECK_EQ_INT(Player_GetCenter(0).x, 1312);
    const PLAYER_ACTION terminal = M_Update(0, GAME_KEY_RIGHT, &m_Random);
    CHECK(terminal.suppress_collision);
    CHECK_EQ_INT(Player_GetCenter(0).x, 1376);
    CHECK(!M_Update(0, GAME_KEY_RIGHT, &m_Random).suppress_collision);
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
    Effects_DrawHits(&frame, 0);
    CHECK_EQ_INT(g_Video->pages[0][164 * 640 + 142], 0);
    CHECK_EQ_INT(g_Video->pages[0][164 * 640 + 450], 15);
    Effects_AddHit(0, (MATH16_VECTOR) { 2304, 5376 }, 0);
    Video_Clear();
    Effects_DrawHits(&frame, 1);
    CHECK_EQ_INT(g_Video->pages[0][164 * 640 + 136], 12);
    CHECK_EQ_INT(g_Video->pages[0][164 * 640 + 450], 15);
    for (size_t i = 0; i < 16; i++) {
        Effects_UpdateHits();
    }
    Video_Clear();
    Effects_DrawHits(&frame, 0);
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

static void M_Defeat(const uint8_t player, SESSION *const session)
{
    M_Wall(player);
    M_Advance(player, 50);
    for (size_t i = 0; i < 5; i++) {
        const PLAYER_HIT hit =
            Player_CheckHit(player, session, 0, 100, 0, false);
        CHECK(hit.hit);
        CHECK_EQ_INT(hit.defeated, i == 4);
        if (i != 4) {
            M_Advance(player, 110);
        }
    }
}

TEST(loss_runs_forty_eight_ticks_and_finishes_without_the_final_flash_or_shake)
{
    M_Begin(0);
    Effects_Init();
    Collision_Init();
    SESSION session = M_Session();
    CHECK(!Player_UpdateLoss(0, 0, 0).active);
    M_Defeat(0, &session);
    int16_t shift = -6;
    for (uint16_t i = 0; i < 48; i++) {
        const PLAYER_LOSS loss = Player_UpdateLoss(0, shift, i);
        CHECK(loss.active);
        CHECK_EQ_INT(loss.started, i == 0);
        CHECK_EQ_INT(loss.finished, i == 47);
        CHECK_EQ_INT(loss.palette_tone, i == 47 ? 100 : 100 + (i & 1) * 30);
        CHECK_EQ_INT(
            loss.foreground_shift,
            i == 47                  ? 0
                : ((48 - i) & 3) < 2 ? 6
                                     : -6);
        shift = loss.foreground_shift;
    }
    CHECK(!Player_UpdateLoss(0, shift, 48).active);
}

static void M_LossPixels(FIXTURE *const fixture)
{
    for (size_t y = 128; y < 176; y++) {
        memset((uint8_t *)fixture->enemy.pixels + y * 640 + 416, 2, 48);
    }
}

TEST(loss_origin_captures_the_incoming_shift_before_applying_the_live_shake)
{
    ARENA arena;
    FIXTURE fixture = M_Fixture(&arena);
    M_LossPixels(&fixture);
    M_Begin(0);
    Effects_Init();
    Collision_Init();
    SESSION session = M_Session();
    M_Defeat(0, &session);
    Player_RestoreCenter(0, (MATH16_VECTOR) { 2304, 5376 });
    const PLAYER_LOSS loss = Player_UpdateLoss(0, 6, 0);
    CHECK(loss.started);
    const int16_t shifts[2] = { loss.foreground_shift, 0 };
    fixture.banks[0] = &fixture.patterns[0];
    fixture.banks[1] = &fixture.patterns[1];
    Video_Clear();
    Player_Draw(
        fixture.banks, &fixture.rings, &fixture.enemy, shifts, 0, false);
    for (size_t y = 0; y < 200; y++) {
        for (size_t x = 0; x < 320; x++) {
            CHECK_EQ_INT(
                g_Video->pages[0][y * 640 + x],
                x >= 148 && x < 196 && y >= 164 && y < 188 ? 2 : 0);
        }
    }
    M_CheckPose(1, 464, 160, 3);
    for (uint16_t i = 1; i < 48; i++) {
        Player_UpdateLoss(0, 0, i);
    }
    M_Draw(&fixture);
    CHECK_EQ_INT(g_Video->pages[0][164 * 640 + 148], 0);
    Arena_Free(&arena);
}

TEST(simultaneous_loss_starts_share_the_second_players_explosion_origin)
{
    ARENA arena;
    FIXTURE fixture = M_Fixture(&arena);
    M_LossPixels(&fixture);
    M_Begin(0);
    Effects_Init();
    Collision_Init();
    SESSION session = M_Session();
    M_Defeat(0, &session);
    M_Defeat(1, &session);
    Player_RestoreCenter(0, (MATH16_VECTOR) { 2304, 5376 });
    Player_RestoreCenter(1, (MATH16_VECTOR) { 2304, 5376 });
    const PLAYER_LOSS left = Player_UpdateLoss(0, 6, 0);
    const PLAYER_LOSS right = Player_UpdateLoss(1, -6, 0);
    CHECK(left.started && right.started);
    const int16_t shifts[2] = { left.foreground_shift, right.foreground_shift };
    fixture.banks[0] = &fixture.patterns[0];
    fixture.banks[1] = &fixture.patterns[1];
    Video_Clear();
    Player_Draw(
        fixture.banks, &fixture.rings, &fixture.enemy, shifts, 0, false);
    for (size_t y = 0; y < 200; y++) {
        for (size_t x = 0; x < 640; x++) {
            CHECK_EQ_INT(
                g_Video->pages[0][y * 640 + x],
                x >= 456 && x < 504 && y >= 164 && y < 188 ? 2 : 0);
        }
    }
    Arena_Free(&arena);
}

void Audio_ResetEffects(void)
{
}

void Audio_UpdateEffects(void)
{
}

TEST(glow_uses_the_back_page_and_current_protection_after_the_hit_phase)
{
    ARENA arena;
    FIXTURE fixture = M_Fixture(&arena);
    M_Begin(0);
    fixture.banks[0] = &fixture.patterns[0];
    fixture.banks[1] = &fixture.patterns[1];
    const int16_t shifts[2] = { 6, -6 };
    Player_Draw(fixture.banks, &fixture.rings, &fixture.enemy, shifts, 0, true);
    CHECK_EQ_INT(g_Video->pages[0][160 * 640 + 150], 2);
    CHECK_EQ_INT(g_Video->pages[0][160 * 640 + 458], 4);
    Video_Clear();
    Player_Draw(
        fixture.banks, &fixture.rings, &fixture.enemy, shifts, 0, false);
    CHECK_EQ_INT(g_Video->pages[0][160 * 640 + 150], 1);
    CHECK_EQ_INT(g_Video->pages[0][160 * 640 + 458], 3);
    M_Advance(0, 50);
    Collision_Init();
    Effects_Init();
    M_Wall(0);
    SESSION session = M_Session();
    CHECK(Player_CheckHit(0, &session, 0, 100, 0, false).hit);
    Video_Clear();
    Player_Draw(fixture.banks, &fixture.rings, &fixture.enemy, shifts, 0, true);
    CHECK_EQ_INT(g_Video->pages[0][160 * 640 + 150], 2);
    Arena_Free(&arena);
}

TEST(charge_rings_select_all_four_levels_and_four_draw_cels_without_mutation)
{
    ARENA arena;
    FIXTURE fixture = M_Fixture(&arena);
    uint8_t *const pixels = Arena_Alloc(&arena, 16 * 32 * 16);
    fixture.rings.pixels = pixels;
    for (uint8_t image = 0; image < 16; image++) {
        memset(pixels + image * 32 * 16, image % 15 + 1, 32 * 16);
    }
    fixture.banks[0] = &fixture.patterns[0];
    fixture.banks[1] = &fixture.patterns[1];
    const int16_t shifts[2] = { 0, 0 };
    const uint16_t updates[] = { 7, 8, 32, 64, 128 };
    for (uint8_t level = 0; level < 5; level++) {
        M_Begin(0);
        for (uint8_t i = 0; i < 16; i++) {
            Player_AddGauge(0, 255);
        }
        for (uint16_t frame = 0; frame < updates[level]; frame++) {
            M_Update(0, GAME_KEY_SHOT, &m_Random);
        }
        const PLAYER_HUD before = Player_GetHud(0);
        for (uint16_t frame = 0; frame < 16; frame++) {
            Video_Clear();
            Player_Draw(
                fixture.banks, &fixture.rings, &fixture.enemy, shifts, frame,
                false);
            const uint8_t color =
                level == 0 ? 0 : ((level - 1) * 4 + frame / 4) % 15 + 1;
            CHECK_EQ_INT(g_Video->pages[0][153 * 640 + 144], color);
            CHECK_EQ_INT(
                g_Video->pages[0][160 * 640 + 144], level == 0 ? 1 : color);
            CHECK_EQ_INT(g_Video->pages[0][169 * 640 + 144], 1);
            CHECK_EQ_INT(Player_GetHud(0).gauge_charged, before.gauge_charged);
            CHECK_EQ_INT(
                Player_GetHud(0).gauge_available, before.gauge_available);
        }
    }
    Arena_Free(&arena);
}

TEST(hyper_draws_its_own_glow_instead_of_the_invincibility_glow)
{
    ARENA arena;
    FIXTURE fixture = M_Fixture(&arena);
    M_Begin(0);
    Effects_Init();
    const GFX_COLOR palette[16] = {};
    for (uint8_t bomb = 0; bomb < 2; bomb++) {
        CHECK(M_Update(0, GAME_KEY_BOMB, &m_Random).spent_bomb);
        for (uint16_t frame = 0; frame < 180; frame++) {
            Bomb_Update(0, &m_Random, palette);
            M_Update(0, 0, &m_Random);
        }
    }
    for (uint8_t i = 0; i < 16; i++) {
        Player_AddGauge(0, 255);
    }
    const PLAYER_ACTION action = M_Update(0, GAME_KEY_BOMB, &m_Random);
    CHECK(action.damage_all);
    CHECK(!action.spent_bomb);
    fixture.banks[0] = &fixture.patterns[0];
    fixture.banks[1] = &fixture.patterns[1];
    const int16_t shifts[2] = { 0, 0 };
    Video_Clear();
    Player_Draw(fixture.banks, &fixture.rings, &fixture.enemy, shifts, 0, true);
    CHECK_EQ_INT(g_Video->pages[0][160 * 640 + 144], 3);
    Video_Clear();
    Player_Draw(
        fixture.banks, &fixture.rings, &fixture.enemy, shifts, 0, false);
    CHECK_EQ_INT(g_Video->pages[0][160 * 640 + 144], 1);
    Arena_Free(&arena);
}
