#include "tests/test.h"
#include "th03/bullets.h"
#include "th03/charge.h"
#include "th03/collision.h"
#include "th03/combat.h"
#include "th03/display/video.h"
#include "th03/effects.h"
#include "th03/enemies.h"
#include "th03/extra.h"
#include "th03/gauge.h"
#include "th03/player.h"
#include "th03/score.h"
#include "th03/shots.h"

#include "core/base/arena.h"

static FORMATIONS m_Formations;
static RANDOM m_Random;
static SESSION m_Session;
static PLAYFIELD_FRAME m_Frame;

static MATH16_VECTOR M_BeginWithCount(const uint8_t count)
{
    static const uint8_t script[] = {
        0x10, 18, 24, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 255, 0, 0,
    };
    memset(&m_Formations, 0, sizeof(m_Formations));
    m_Formations.count = 2;
    for (size_t i = 0; i < 2; i++) {
        m_Formations.items[i].count = count;
        for (uint8_t j = 0; j < count; j++) {
            m_Formations.items[i].scripts[j] =
                (ENEMY_SCRIPT) { script, sizeof(script) };
        }
    }
    const SETTINGS settings = {};
    Session_Init(&m_Session, &settings);
    m_Session.mode = SESSION_STORY;
    Score_Begin(&m_Session);
    const uint8_t characters[2] = { 0, 0 };
    const uint8_t levels[2] = { 1, 1 };
    Player_Init(characters);
    Charge_Init(characters);
    Extra_Init(characters);
    Effects_Init();
    Shots_Init();
    Random_Init(&m_Random, 1);
    Player_BeginRound(&m_Random, (const uint16_t[2]) { 0, 0 });
    Gauge_Init(characters);
    Gauge_BeginRound(levels, 0);
    Combat_Init();
    Bullets_Init();
    Bullets_BeginUpdate();
    Collision_Init();
    CHECK(Result_Ignore(Enemies_Begin(&m_Formations)));
    Enemies_BeginRound(&m_Random, false);
    Enemies_UpdateFormations(0, false);
    const MATH16_VECTOR centers[2] = { Player_GetCenter(0),
                                       Player_GetCenter(1) };
    Enemies_UpdateScripts(centers);
    const COMBAT_INPUT hit_input = { .damage_all = { true, false } };
    Combat_HitEnemies(&m_Random, &hit_input);
    for (size_t i = 0; i < 256; i++) {
        m_Random.bytes[i] = (uint8_t)(i * 13 + 7);
    }
    m_Random.cursor = 255;
    memset(&m_Frame, 0, sizeof(m_Frame));
    const ENEMY_SLOT effect = Enemies_GetSlot(0);
    CHECK_EQ_INT(effect.state, 9);
    CHECK_EQ_INT(effect.age, 0);
    CHECK_EQ_INT(effect.player, 0);
    return effect.center;
}

static MATH16_VECTOR M_Begin(void)
{
    return M_BeginWithCount(1);
}

static MATH16_VECTOR M_Respawn(const uint8_t health)
{
    static uint8_t script[] = {
        0x10, 18, 24, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 255, 0, 0,
    };
    script[7] = health;
    for (size_t i = 0; i < 2; i++) {
        m_Formations.items[i].scripts[0] =
            (ENEMY_SCRIPT) { script, sizeof(script) };
    }
    CHECK(Result_Ignore(Enemies_Begin(&m_Formations)));
    Enemies_BeginRound(&m_Random, true);
    Enemies_UpdateFormations(0, false);
    const MATH16_VECTOR centers[2] = { Player_GetCenter(0),
                                       Player_GetCenter(1) };
    Enemies_UpdateScripts(centers);
    CHECK_EQ_INT(Enemies_GetSlot(0).state, 1);
    return Enemies_GetSlot(0).center;
}

static void M_Arrive(const MATH16_VECTOR from, const int16_t target)
{
    const int16_t target_x = 336 + Math16_ToPixel(target);
    const MATH16_VECTOR velocity = Math16_Aim(
        (MATH16_VECTOR) { (16 + Math16_ToPixel(from.x)) * 16, from.y },
        (MATH16_VECTOR) { target_x * 16, 0 }, 70, 0);
    const int16_t boundary = (target_x - 16) * 16;
    const int ticks = (boundary - from.x + velocity.x - 1) / velocity.x;
    const bool bombs[2] = {};
    for (int i = 0; i < ticks; i++) {
        Combat_UpdateFireballs(bombs);
    }
}

TEST(enemies_lose_one_health_step_per_hit_even_when_four_pairs_overlap)
{
    M_Begin();
    const MATH16_VECTOR center = M_Respawn(2);
    const COMBAT_INPUT input = {};
    for (size_t i = 0; i < 3; i++) {
        Shots_Add(0, (MATH16_VECTOR) { center.x, center.y - 128 }, 4);
        Combat_HitEnemies(&m_Random, &input);
        CHECK_EQ_INT(Enemies_GetSlot(0).state, i == 2 ? 9 : 1);
        CHECK_EQ_INT(Enemies_GetSlot(0).age, 0);
    }
    Score_Commit(&m_Session, 0);
    CHECK_EQ_INT(m_Session.scores[0][0], 0);
    CHECK_EQ_INT(m_Session.scores[0][1], 1);
    Combat_HitEnemies(&m_Random, &input);
}

TEST(damage_all_and_banner_hits_do_not_award_direct_kill_rewards)
{
    M_Begin();
    const MATH16_VECTOR center = M_Respawn(0);
    COMBAT_INPUT input = { .banner = true };
    Shots_Add(0, (MATH16_VECTOR) { center.x, center.y - 128 }, 1);
    Combat_HitEnemies(&m_Random, &input);
    CHECK_EQ_INT(Enemies_GetSlot(0).state, 1);
    input.damage_all[0] = true;
    Combat_HitEnemies(&m_Random, &input);
    CHECK_EQ_INT(Enemies_GetSlot(0).state, 9);
    Score_Commit(&m_Session, 0);
    CHECK_EQ_INT(m_Session.scores[0][0], 0);
    CHECK_EQ_INT(m_Session.scores[0][1], 0);
    CHECK_EQ_INT(Shots_Hit(0, center, (MATH16_VECTOR) { 160, 160 }, 0), 2);
}

TEST(direct_fireball_hits_check_health_before_decrementing_and_transfer_red)
{
    const MATH16_VECTOR center = M_Begin();
    RANDOM expected = m_Random;
    Random_RingU16(&expected);
    const int16_t target = Random_RingU16(&expected) % 4608;
    for (size_t i = 0; i < 5; i++) {
        Combat_CheckPellet(0, center, &m_Random, &m_Frame);
    }
    M_Arrive(center, target);
    const COMBAT_INPUT input = {};
    for (size_t i = 0; i < 3; i++) {
        Shots_Add(1, (MATH16_VECTOR) { target, 16 }, 4);
        Combat_HitFireballs(&m_Random, &input);
        Score_Commit(&m_Session, 1);
        CHECK_EQ_INT(m_Session.scores[1][1], i == 2 ? 5 : 0);
    }
    Combat_HitFireballs(&m_Random, &input);
    Score_Commit(&m_Session, 1);
    CHECK_EQ_INT(m_Session.scores[1][0], 0);
    CHECK_EQ_INT(m_Session.scores[1][1], 5);
    ARENA arena;
    Arena_Init(&arena, "Fireball transfer test", 2 * 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));
    uint8_t *const pixels = Arena_Alloc(&arena, 640 * 192);
    memset(pixels, 0, 640 * 192);
    for (size_t y = 32; y < 48; y++) {
        memset(pixels + y * 640 + 32, 3, 32);
    }
    const PI_IMAGE enemy = { .width = 640, .height = 192, .pixels = pixels };
    const PI_IMAGE frame = { .width = 640, .height = 48, .pixels = pixels };
    Combat_DrawFireballs(&enemy, &frame, m_Frame.foreground_shift);
    size_t colored = 0;
    for (size_t i = 0; i < 128000; i++) {
        colored += g_Video->pages[0][i] == 3;
    }
    CHECK_EQ_INT(colored, 16 * 8);
    Arena_Free(&arena);
}

TEST(a_player_aimed_fireball_arrival_beyond_the_edge_does_not_wrap_screen_rows)
{
    const MATH16_VECTOR center = M_Begin();
    Player_RestoreCenter(1, (MATH16_VECTOR) { 4480, 5632 });
    m_Frame.result_frame = 300;
    memset(m_Random.bytes, 255, sizeof(m_Random.bytes));
    for (size_t i = 0; i < 5; i++) {
        Combat_CheckPellet(0, center, &m_Random, &m_Frame);
    }
    M_Arrive(center, 4991);
    ARENA arena;
    Arena_Init(&arena, "Fireball edge test", 2 * 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));
    uint8_t *const pixels = Arena_Alloc(&arena, 640 * 192);
    memset(pixels, 1, 640 * 192);
    const PI_IMAGE enemy = { .width = 640, .height = 192, .pixels = pixels };
    const PI_IMAGE frame = { .width = 640, .height = 48, .pixels = pixels };
    Combat_DrawFireballs(&enemy, &frame, m_Frame.foreground_shift);
    for (size_t i = 0; i < 128000; i++) {
        CHECK_EQ_INT(g_Video->pages[0][i], 0);
    }
    Arena_Free(&arena);
}

TEST(pellet_collision_awards_score_and_allocates_a_transfer_in_the_same_update)
{
    const MATH16_VECTOR center = M_Begin();
    Bullets_SetOrigin(0, center);
    Bullets_SetType(BULLET_PELLET);
    Bullets_SetPattern(BULLET_SINGLE);
    Bullets_SetSpeed(16);
    Bullets_SetAngle(64);
    Bullets_Add(0, &m_Random, 0, 0, m_Frame.foreground_shift);
    Collision_Clear();
    const BULLET_INPUT input = { .frame = m_Frame };
    Bullets_Update(&m_Random, &input);
    Score_Commit(&m_Session, 0);
    CHECK_EQ_INT(m_Session.scores[0][0], 1);
    CHECK_EQ_INT(m_Random.cursor, 1);
    MATH16_VECTOR hit;
    CHECK(!Collision_Query(0, center, 1, 100, &hit));
}

TEST(explosion_collision_runs_only_on_four_tick_boundaries)
{
    const MATH16_VECTOR center = M_Begin();
    CHECK(Combat_CheckPellet(0, center, &m_Random, &m_Frame));
    const MATH16_VECTOR centers[2] = { Player_GetCenter(0),
                                       Player_GetCenter(1) };
    for (size_t i = 0; i < 3; i++) {
        Enemies_UpdateScripts(centers);
        CHECK(!Combat_CheckPellet(0, center, &m_Random, &m_Frame));
    }
    Enemies_UpdateScripts(centers);
    CHECK(Combat_CheckPellet(0, center, &m_Random, &m_Frame));
    Score_Commit(&m_Session, 0);
    CHECK_EQ_INT(m_Session.scores[0][0], 2);
}

TEST(enemy_explosions_expire_after_thirty_six_updates_without_running_scripts)
{
    const MATH16_VECTOR center = M_Begin();
    const MATH16_VECTOR centers[2] = { Player_GetCenter(0),
                                       Player_GetCenter(1) };
    for (size_t i = 0; i < 35; i++) {
        Enemies_UpdateScripts(centers);
    }
    CHECK_EQ_INT(Enemies_GetSlot(0).state, 9);
    Enemies_UpdateScripts(centers);
    CHECK_EQ_INT(Enemies_GetSlot(0).state, 0);
    CHECK(!Combat_CheckPellet(0, center, &m_Random, &m_Frame));
}

TEST(charged_fireballs_cross_a_bombed_origin_before_stamping_the_destination)
{
    const MATH16_VECTOR center = M_Begin();
    for (size_t i = 0; i < 4; i++) {
        CHECK(Combat_CheckPellet(0, center, &m_Random, &m_Frame));
    }
    CHECK_EQ_INT(m_Random.cursor, 255);
    RANDOM expected = m_Random;
    const uint8_t fall_speed = 20 + (Random_RingU16(&expected) & 31);
    const int16_t target = Random_RingU16(&expected) % 4608;
    CHECK(Combat_CheckPellet(0, center, &m_Random, &m_Frame));
    CHECK_EQ_INT(m_Random.cursor, expected.cursor);
    const bool bombs[2] = { true, false };
    MATH16_VECTOR hit;
    bool arrived = false;
    for (size_t i = 0; i < 200 && !arrived; i++) {
        Collision_Clear();
        Combat_UpdateFireballs(bombs);
        arrived = Collision_Query(
            1, (MATH16_VECTOR) { target, fall_speed + 128 }, 4, 100, &hit);
    }
    CHECK(arrived);
    const bool clear[2] = { false, true };
    Collision_Clear();
    Combat_UpdateFireballs(clear);
    CHECK(!Collision_Query(
        1, (MATH16_VECTOR) { target, fall_speed + 128 }, 4, 100, &hit));
}

TEST(query_scans_every_matching_explosion_before_returning)
{
    const MATH16_VECTOR center = M_BeginWithCount(2);
    const ENEMY_SLOT other = Enemies_GetSlot(1);
    CHECK_EQ_INT(other.state, 9);
    CHECK_EQ_INT(other.chain, 0);
    CHECK_EQ_INT(Enemies_GetSlot(0).chain, 1);
    CHECK_EQ_INT(other.center.x, center.x);
    CHECK_EQ_INT(other.center.y, center.y);
    CHECK(Combat_CheckPellet(0, center, &m_Random, &m_Frame));
    Score_Commit(&m_Session, 0);
    CHECK_EQ_INT(m_Session.scores[0][0], 2);
}
