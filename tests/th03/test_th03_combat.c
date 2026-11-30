#include "tests/test.h"
#include "th03/bullets.h"
#include "th03/collision.h"
#include "th03/combat.h"
#include "th03/enemies.h"
#include "th03/gauge.h"
#include "th03/player.h"
#include "th03/score.h"

static FORMATIONS m_Formations;
static RANDOM m_Random;
static SESSION m_Session;
static COMBAT_FRAME m_Frame;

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
    Random_Init(&m_Random, 1);
    Player_BeginRound(&m_Random);
    Gauge_Init();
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
    Enemies_DamageAll(0);
    for (size_t i = 0; i < 256; i++) {
        m_Random.bytes[i] = (uint8_t)(i * 13 + 7);
    }
    m_Random.cursor = 255;
    memset(&m_Frame, 0, sizeof(m_Frame));
    const ENEMY_EXPLOSION effect = Enemies_GetExplosion(0);
    CHECK_EQ_INT(effect.state, 9);
    CHECK_EQ_INT(effect.age, 0);
    CHECK_EQ_INT(effect.player, 0);
    return effect.center;
}

static MATH16_VECTOR M_Begin(void)
{
    return M_BeginWithCount(1);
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
    const BULLET_INPUT input = { .combat = m_Frame };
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
    CHECK_EQ_INT(Enemies_GetExplosion(0).state, 9);
    Enemies_UpdateScripts(centers);
    CHECK_EQ_INT(Enemies_GetExplosion(0).state, 0);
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
    const uint8_t fall_speed = 20 + (Random_Ring(&expected) & 31);
    const int16_t target = Random_Ring(&expected) % 4608;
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
    const ENEMY_EXPLOSION other = Enemies_GetExplosion(1);
    CHECK_EQ_INT(other.state, 9);
    CHECK_EQ_INT(other.chain, 0);
    CHECK_EQ_INT(Enemies_GetExplosion(0).chain, 1);
    CHECK_EQ_INT(other.center.x, center.x);
    CHECK_EQ_INT(other.center.y, center.y);
    CHECK(Combat_CheckPellet(0, center, &m_Random, &m_Frame));
    Score_Commit(&m_Session, 0);
    CHECK_EQ_INT(m_Session.scores[0][0], 2);
}
