#include "tests/test.h"
#include "tests/th08/fakes/fake.h"
#include "tests/th08/th08_data.h"
#include "th08/anm.h"
#include "th08/buttons.h"
#include "th08/effect_pool.h"
#include "th08/game_time.h"
#include "th08/player.h"
#include "th08/playfield.h"
#include "th08/session.h"
#include "th08/sound.h"

#include "core/base/memory.h"
#include "core/io/reader.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/random.h"
#include "stg/timer.h"

#include <string.h>

#define I(x) { .i = (x) }
#define INSTR(op_, time_, ...)                                                 \
    {                                                                          \
        .opcode = (op_),                                                       \
        .time = (time_),                                                       \
        .args = { __VA_ARGS__ },                                               \
    }
#define M_SPRITE 0
#define M_SPRITE_OP 3
#define M_END_OP -1
#define M_SCRIPT_COUNT 0x40
#define M_SHOT_SCRIPT 4 // fires script 0x30e, hits with 0x30f
#define M_FIRE_PLAIN_NO_BOMB 2
#define M_FIRE_LASER 4
#define M_FIRE_HOMING 5
#define M_FIRE_AIMED 6
#define M_FIRE_RANDOM 7
#define M_FIRE_OPTION_AIMED 8
#define M_MOVE_HOMING 1
#define M_MOVE_TRAIL_LASER 5
#define M_DRAW_TRAIL 1
#define M_HIT_LINGER 1
#define M_KIND_PIERCING 3
#define M_KIND_TRAIL_LASER 5
#define M_KIND_PASSING 6
#define M_HIGH1 9000
#define M_EFFECT_SHOT_HIT ((EFFECT_TYPE)(EFFECT_PARTICLE + 1))
#define M_EFFECT_OPTION_TRAIL ((EFFECT_TYPE)47)

static ANM_INSTR m_LongInstrs[] = {
    INSTR(M_SPRITE_OP, 0, I(M_SPRITE)),
    INSTR(M_END_OP, 1000),
};

static ANM_SCRIPT m_Long = { m_LongInstrs, 2, 0 };

// The player whose shots the tests run, and the shot types they read.
static PLAYER m_Player;
static TH08_SHT_SHOT m_Shots[3][4];
static TH08_SHT_TABLE m_Tables[3];

static TH08_SHT_SHOT M_Plain(void)
{
    return (TH08_SHT_SHOT) {
        .interval = 1,
        .size_x = 12.0f,
        .size_y = 12.0f,
        .angle = -MATH_HALF_PI,
        .speed = 10.0f,
        .damage = 30,
        .script = M_SHOT_SCRIPT,
        .sound = -1,
    };
}

// Builds a shot type file of the tables and reads it into *out.
static void M_ReadTables(
    const TH08_SHT_TABLE *const tables, const int32_t count,
    SHOT_TYPE *const out)
{
    const TH08_SHT sht = {
        .bombs = 3.0f,
        .bomb_window = 8,
        .floats = { 4.0f, 40.0f, 8.0f, 32.0f, 128.0f, 0.0f, 4.0f, 2.0f, 3.0f,
                    1.0f, 1.0f, },
        .table_count = count,
        .tables = tables,
    };
    size_t size = 0;
    uint8_t *const bytes = Th08Data_BuildSht(&sht, &size);
    READER reader;
    Reader_OpenBuffer(&reader, bytes, size, nullptr);
    CHECK(Result_Log(Player_ReadShotType(&reader, out), LOG_LEVEL_ERROR));
    Reader_Close(&reader);
    Mem_Free(bytes);
}

// Gives the player one table of the first count shots of m_Shots[0], and
// a focused table of m_Shots[1][0].
static void M_SetShots(const int32_t count)
{
    Player_FreeShotType(&m_Player.shot_type);
    Player_FreeShotType(&m_Player.shot_type_focused);
    const TH08_SHT_TABLE table = { 999, count, m_Shots[0] };
    M_ReadTables(&table, 1, &m_Player.shot_type);
    const TH08_SHT_TABLE focused = { 999, 1, m_Shots[1] };
    M_ReadTables(&focused, 1, &m_Player.shot_type_focused);
}

static void M_SetUp(const uint8_t character)
{
    static const ANM_SPRITE sprite = {
        .slot = 0,
        .width = 16.0f,
        .height = 16.0f,
        .scale_x = 1.0f,
        .scale_y = 1.0f,
    };
    Random_Seed(1234);
    Anm_Init(&g_HeapAllocator);
    Anm_SetSpriteEntry(M_SPRITE, &sprite);
    for (int32_t i = 0; i < M_SCRIPT_COUNT; i++) {
        Anm_SetScriptEntry(PLAYER_FIRST_SCRIPT + i, &m_Long);
    }
    Playfield_Reset();
    Playfield_ResetArea();
    Playfield_Update();
    Session_Reset();
    Session_SetCharacter(character);
    Session_SetStageFrames(100);
    Session_SetUpGauge();
    GameTime_Resume();
    Buttons_ClearPlay();
    Player_Reset();
    memset(&m_Player, 0, sizeof(m_Player));
    m_Player.pos = (VEC3) { 192.0f, 384.0f, 0.0f };
    m_Player.homing_target = (VEC3) { -999.0f, -999.0f, 0.0f };
    m_Player.aim_target = (VEC3) { -999.0f, -999.0f, 0.0f };
    m_Player.damage_per_time_orb = 40;
    for (int32_t i = 0; i < PLAYER_HISTORY_COUNT; i++) {
        m_Player.history[i] = m_Player.pos;
    }
    Timer_Set(&m_Player.state.timer, 0);
    Player_ResetShots(&m_Player);
    for (int32_t i = 0; i < 4; i++) {
        m_Shots[0][i] = M_Plain();
    }
    m_Shots[1][0] = M_Plain();
    m_Shots[1][0].damage = 99;
    M_SetShots(1);
    Sound_Reset();
    memset(&fake_Effect, 0, sizeof(fake_Effect));
    memset(&fake_SpellCard, 0, sizeof(fake_SpellCard));
    memset(&fake_Gui, 0, sizeof(fake_Gui));
    memset(&fake_Item, 0, sizeof(fake_Item));
}

static void M_TearDown(void)
{
    Player_FreeShotType(&m_Player.shot_type);
    Player_FreeShotType(&m_Player.shot_type_focused);
    Anm_Shutdown();
}

static PLAYER_BULLET *M_Bullet(const int32_t index)
{
    return &m_Player.shots.bullets[index];
}

static int32_t M_Flying(void)
{
    int32_t count = 0;
    for (int32_t i = 0; i < PLAYER_BULLET_COUNT; i++) {
        count += M_Bullet(i)->state == PLAYER_BULLET_FLYING;
    }
    return count;
}

// Fires the shots for frame of the burst.
static void M_Fire(const int32_t frame)
{
    Timer_Set(&m_Player.shots.fire_timer, frame);
    Player_UpdateFiring(&m_Player);
}

// Fires one shot into bullet 0 and returns it.
static PLAYER_BULLET *M_FireOne(const TH08_SHT_SHOT shot)
{
    m_Shots[0][0] = shot;
    M_SetShots(1);
    M_Fire(0);
    CHECK(M_Bullet(0)->state == PLAYER_BULLET_FLYING);
    return M_Bullet(0);
}

static int32_t M_Damage(const VEC3 pos, int32_t *const damage_taken)
{
    bool hit_by_bomb = false;
    return Player_CalcShotDamage(
        &m_Player, pos, (VEC3) { 8.0f, 8.0f, 0.0f }, damage_taken,
        &hit_by_bomb);
}

static bool M_Queued(const int32_t sound)
{
    for (int32_t i = 0; i < SOUND_QUEUE_SIZE; i++) {
        if (g_SoundEvents->queue[i] == sound) {
            return true;
        }
    }
    return false;
}

static int32_t M_CountEffects(const EFFECT_TYPE type)
{
    int32_t count = 0;
    for (int32_t i = 0; i < fake_Effect.spawn_count && i < FAKE_MAX_CALLS;
         i++) {
        count += fake_Effect.spawns[i].type == type;
    }
    return count;
}

// Firing

TEST(each_power_fires_the_pattern_of_its_table)
{
    M_SetUp(SHOT_TYPE_REIMU);
    // Three tables: one shot below 8, two below 48, three from there.
    for (int32_t t = 0; t < 3; t++) {
        for (int32_t i = 0; i <= t; i++) {
            m_Shots[t][i] = M_Plain();
            m_Shots[t][i].offset_x = (float)(i * 16 - t * 8);
        }
    }
    m_Tables[0] = (TH08_SHT_TABLE) { 8, 1, m_Shots[0] };
    m_Tables[1] = (TH08_SHT_TABLE) { 48, 2, m_Shots[1] };
    m_Tables[2] = (TH08_SHT_TABLE) { 999, 3, m_Shots[2] };
    Player_FreeShotType(&m_Player.shot_type);
    M_ReadTables(m_Tables, 3, &m_Player.shot_type);
    static const float powers[] = { 0.0f, 7.0f, 8.0f, 47.0f, 48.0f, 128.0f };
    static const int32_t counts[] = { 1, 1, 2, 2, 3, 3 };
    for (int32_t p = 0; p < 6; p++) {
        Player_ResetShots(&m_Player);
        Session_SetPower(powers[p]);
        M_Fire(0);
        CHECK_EQ_INT(M_Flying(), counts[p]);
        const int32_t t = counts[p] - 1;
        for (int32_t i = 0; i < counts[p]; i++) {
            CHECK(M_Bullet(i)->pos.x == 192.0f + m_Shots[t][i].offset_x);
        }
    }
    M_TearDown();
}

TEST(remilias_bombs_fire_their_table_from_frame_60)
{
    M_SetUp(SHOT_TYPE_SCARLET_TEAM);
    const TH08_SHT_SHOT shots[3] = { M_Plain(), M_Plain(), M_Plain() };
    TH08_SHT_TABLE tables[8];
    for (int32_t t = 0; t < 8; t++) {
        tables[t] = (TH08_SHT_TABLE) { 999, 1, shots };
    }
    tables[6].count = 2;
    tables[7].count = 3;
    Player_FreeShotType(&m_Player.shot_type);
    M_ReadTables(tables, 8, &m_Player.shot_type);
    memset(&fake_Bomb, 0, sizeof(fake_Bomb));
    fake_Bomb.state.running = true;
    fake_Bomb.state.youkai = true;
    Timer_Set(&fake_Bomb.state.timer, 59);
    M_Fire(0);
    CHECK_EQ_INT(M_Flying(), 1);
    Timer_Set(&fake_Bomb.state.timer, 60);
    Player_ResetShots(&m_Player);
    M_Fire(0);
    CHECK_EQ_INT(M_Flying(), 2);
    fake_Bomb.state.last_word = true;
    Player_ResetShots(&m_Player);
    M_Fire(0);
    CHECK_EQ_INT(M_Flying(), 3);
    // Sakuya's bombs fire the table of the power.
    fake_Bomb.state.youkai = false;
    Player_ResetShots(&m_Player);
    M_Fire(0);
    CHECK_EQ_INT(M_Flying(), 1);
    memset(&fake_Bomb, 0, sizeof(fake_Bomb));
    M_TearDown();
}

TEST(focus_fires_the_focused_shot_type)
{
    M_SetUp(SHOT_TYPE_REIMU);
    m_Player.move.focused = 1;
    M_Fire(0);
    CHECK_EQ_INT(M_Bullet(0)->damage, 99);
    M_TearDown();
}

TEST(a_shot_starts_from_its_option_with_its_script_sound_and_velocity)
{
    M_SetUp(SHOT_TYPE_REIMU);
    m_Player.options[1].pos = (VEC3) { 100.0f, 200.0f, 0.0f };
    TH08_SHT_SHOT shot = M_Plain();
    shot.option = 2;
    shot.offset_x = 3.0f;
    shot.offset_y = -5.0f;
    shot.sound = 7;
    const PLAYER_BULLET *const bullet = M_FireOne(shot);
    CHECK(bullet->pos.x == 103.0f && bullet->pos.y == 195.0f);
    CHECK(bullet->pos.z == 0.495f);
    CHECK_EQ_INT(bullet->vm.script_index, PLAYER_FIRST_SCRIPT + 14);
    CHECK(bullet->vm.z_write_off);
    CHECK(M_Queued(7));
    float vx = 0.0f;
    float vy = 0.0f;
    X87_SinCosScale(-MATH_HALF_PI, 10.0f, &vx, &vy);
    CHECK(bullet->velocity.x == vx && bullet->velocity.y == vy);
    CHECK(!bullet->red);
    M_TearDown();
}

TEST(a_side_shot_turns_red_at_the_high_gauge)
{
    M_SetUp(SHOT_TYPE_REIMU);
    Session_SetGauge(M_HIGH1);
    TH08_SHT_SHOT shot = M_Plain();
    shot.side = 1;
    CHECK(M_FireOne(shot)->red);
    Player_ResetShots(&m_Player);
    shot.side = -1;
    CHECK(!M_FireOne(shot)->red);
    M_TearDown();
}

TEST(a_shot_that_does_not_fire_leaves_its_bullet_for_the_next)
{
    M_SetUp(SHOT_TYPE_REIMU);
    m_Shots[0][0].interval = 2;
    m_Shots[0][0].phase = 1;
    m_Shots[0][1].damage = 5;
    M_SetShots(2);
    M_Fire(0);
    CHECK_EQ_INT(M_Flying(), 1);
    CHECK_EQ_INT(M_Bullet(0)->damage, 5);
    M_TearDown();
}

TEST(bomb_shy_fires_skip_bombs_and_option_aimed_follows_the_third_option)
{
    M_SetUp(SHOT_TYPE_GHOST_TEAM);
    m_Player.options[2].angle = 0.5f;
    m_Shots[0][0].fire = M_FIRE_PLAIN_NO_BOMB;
    m_Shots[0][1].fire = M_FIRE_OPTION_AIMED;
    m_Shots[0][1].angle = 0.25f;
    M_SetShots(2);
    Session_SetBomb(true);
    M_Fire(0);
    CHECK_EQ_INT(M_Flying(), 0);
    Session_SetBomb(false);
    M_Fire(0);
    CHECK_EQ_INT(M_Flying(), 2);
    CHECK(M_Bullet(1)->angle == Angle_AddNormalize(0.5f, 0.25f));
    M_TearDown();
}

TEST(aimed_fires_use_the_aim_angle_and_homing_ones_the_aim_target)
{
    M_SetUp(SHOT_TYPE_REIMU);
    TH08_SHT_SHOT shot = M_Plain();
    shot.fire = M_FIRE_AIMED;
    shot.angle = -1.0f;
    CHECK(
        M_FireOne(shot)->angle
        == Angle_AddNormalize(-MATH_HALF_PI, -1.0f + MATH_HALF_PI));
    Player_ResetShots(&m_Player);
    shot.fire = M_FIRE_HOMING;
    shot.angle = -MATH_HALF_PI;
    m_Player.aim_target = (VEC3) { 292.0f, 384.0f, 0.0f };
    const PLAYER_BULLET *const bullet = M_FireOne(shot);
    CHECK(bullet->angle == 0.0f);
    CHECK(bullet->velocity.x == 15.0f);
    M_TearDown();
}

TEST(a_random_fire_flies_up_at_most_pi_over_48_off)
{
    M_SetUp(SHOT_TYPE_SAKUYA);
    m_Shots[0][0].fire = M_FIRE_RANDOM;
    M_SetShots(1);
    for (int32_t i = 0; i < 32; i++) {
        Player_ResetShots(&m_Player);
        M_Fire(0);
        const float off = M_Bullet(0)->angle + MATH_HALF_PI;
        CHECK(off >= -MATH_PI / 48.0f - 1e-6f);
        CHECK(off <= MATH_PI / 48.0f + 1e-6f);
    }
    M_TearDown();
}

TEST(the_magic_team_marisa_and_alice_hold_fire_during_a_bomb)
{
    static const uint8_t characters[] = {
        SHOT_TYPE_MAGIC_TEAM,
        SHOT_TYPE_MARISA,
        SHOT_TYPE_ALICE,
        SHOT_TYPE_REIMU,
    };
    for (int32_t i = 0; i < 4; i++) {
        M_SetUp(characters[i]);
        Session_SetBomb(true);
        M_Fire(0);
        CHECK_EQ_INT(M_Flying(), i == 3 ? 1 : 0);
        M_TearDown();
    }
}

TEST(firing_waits_for_the_20th_stage_frame_and_runs_20_frames)
{
    M_SetUp(SHOT_TYPE_REIMU);
    Session_SetStageFrames(19);
    M_Fire(0);
    CHECK_EQ_INT(M_Flying(), 0);
    CHECK_EQ_INT(m_Player.shots.fire_timer.current, 0);
    Session_SetStageFrames(20);
    M_Fire(19);
    CHECK_EQ_INT(M_Flying(), 1);
    CHECK_EQ_INT(m_Player.shots.fire_timer.current, -1);
    M_TearDown();
}

TEST(the_dissolve_bomb_holds_the_fire_timer)
{
    M_SetUp(SHOT_TYPE_SAKUYA);
    memset(&fake_Bomb, 0, sizeof(fake_Bomb));
    fake_Bomb.state.running = true;
    fake_Bomb.state.dissolve = true;
    M_Fire(0);
    CHECK_EQ_INT(M_Flying(), 0);
    CHECK_EQ_INT(m_Player.shots.fire_timer.current, 0);
    memset(&fake_Bomb, 0, sizeof(fake_Bomb));
    M_TearDown();
}

// Lasers

static PLAYER_BULLET *M_FireTrailLaser(void)
{
    TH08_SHT_SHOT shot = M_Plain();
    shot.interval = 4;
    shot.phase = 2;
    shot.option = 1;
    shot.kind = M_KIND_TRAIL_LASER;
    shot.fire = M_FIRE_LASER;
    shot.move = M_MOVE_TRAIL_LASER;
    shot.draw = M_DRAW_TRAIL;
    shot.speed = 0.0f;
    m_Player.options[0].kind = PLAYER_OPTION_FRONT;
    m_Player.options[0].state = PLAYER_OPTION_RUNNING;
    m_Player.options[0].pos = (VEC3) { 192.0f, 352.0f, 0.0f };
    return M_FireOne(shot);
}

TEST(a_trail_laser_fires_once_with_an_empty_trail)
{
    M_SetUp(SHOT_TYPE_MAGIC_TEAM);
    const PLAYER_BULLET *const bullet = M_FireTrailLaser();
    CHECK(m_Player.shots.lasers[2].bullet == bullet);
    CHECK_EQ_INT(m_Player.shots.lasers[2].timer.current, 999);
    CHECK_EQ_INT(bullet->trail_length, 4);
    CHECK(bullet->pos.x == -999.0f);
    CHECK(bullet->trail[PLAYER_TRAIL_COUNT - 1].x == -999.0f);
    M_Fire(1);
    CHECK_EQ_INT(M_Flying(), 1);
    M_TearDown();
}

TEST(a_trail_laser_follows_the_first_option_with_bomb_hitboxes)
{
    M_SetUp(SHOT_TYPE_MAGIC_TEAM);
    PLAYER_BULLET *const bullet = M_FireTrailLaser();
    Timer_Set(&m_Player.shots.fire_timer, 1);
    for (int32_t i = 0; i < 3; i++) {
        Player_UpdateShots(&m_Player);
    }
    CHECK(bullet->pos.x == 192.0f && bullet->pos.y == 144.0f);
    CHECK(bullet->size.y == 448.0f);
    CHECK(bullet->trail[0].x == 192.0f && bullet->trail[0].y == 144.0f);
    CHECK(bullet->trail[1].y == 143.0f);
    // The third frame sets a box where the laser was after the first.
    CHECK(g_Player->bomb_hitboxes[0].active);
    CHECK(g_Player->bomb_hitboxes[0].laser);
    CHECK(g_Player->bomb_hitboxes[0].y == 144.0f);
    CHECK(!g_Player->bomb_hitboxes[1].active);
    M_TearDown();
}

TEST(a_trail_laser_lets_go_when_firing_stops_and_goes_with_its_option)
{
    M_SetUp(SHOT_TYPE_MAGIC_TEAM);
    PLAYER_BULLET *const bullet = M_FireTrailLaser();
    Timer_Set(&m_Player.shots.fire_timer, -1);
    Player_UpdateShots(&m_Player);
    CHECK(m_Player.shots.lasers[2].bullet == nullptr);
    CHECK_EQ_INT(bullet->move, SHOT_MOVE_NONE);
    CHECK_EQ_INT(bullet->state, PLAYER_BULLET_FLYING);
    m_Player.options[0].state = PLAYER_OPTION_OFF;
    bullet->move = SHOT_MOVE_TRAIL_LASER;
    Player_UpdateShots(&m_Player);
    CHECK_EQ_INT(bullet->state, PLAYER_BULLET_FREE);
    M_TearDown();
}

TEST(no_laser_fires_while_the_boss_is_hit_anywhere)
{
    M_SetUp(SHOT_TYPE_MAGIC_TEAM);
    m_Shots[0][0] = M_Plain();
    m_Shots[0][0].kind = M_KIND_TRAIL_LASER;
    m_Shots[0][0].fire = M_FIRE_LASER;
    M_SetShots(1);
    Session_SetBossHitAnywhere(true);
    M_Fire(0);
    CHECK_EQ_INT(M_Flying(), 0);
    Session_SetBossHitAnywhere(false);
    M_Fire(0);
    CHECK_EQ_INT(M_Flying(), 1);
    M_TearDown();
}

TEST(a_laser_of_another_shot_in_the_entry_is_interrupted)
{
    M_SetUp(SHOT_TYPE_MAGIC_TEAM);
    PLAYER_BULLET *const bullet = M_FireTrailLaser();
    // Read anew while the old one is kept, so that the allocator cannot
    // hand its memory back: the shot type then holds another shot.
    SHOT_TYPE kept = m_Player.shot_type;
    m_Player.shot_type = (SHOT_TYPE) {};
    M_SetShots(1);
    M_Fire(1);
    CHECK(m_Player.shots.lasers[2].bullet == nullptr);
    CHECK_EQ_INT(bullet->vm.pending_interrupt, 1);
    CHECK_EQ_INT(M_Flying(), 1);
    Player_FreeShotType(&kept);
    M_TearDown();
}

// Moving

TEST(the_deathbomb_freeze_holds_the_shots)
{
    M_SetUp(SHOT_TYPE_REIMU);
    const PLAYER_BULLET *const bullet = M_FireOne(M_Plain());
    Session_SetDeathbombFreeze(true);
    Player_UpdateShots(&m_Player);
    CHECK(bullet->pos.y == 384.0f);
    Session_SetDeathbombFreeze(false);
    Player_UpdateShots(&m_Player);
    CHECK(bullet->pos.y < 384.0f);
    CHECK_EQ_INT(bullet->timer.current, 1);
    M_TearDown();
}

TEST(a_homing_shot_steers_to_the_homing_target_and_turns_with_it)
{
    M_SetUp(SHOT_TYPE_YUKARI);
    TH08_SHT_SHOT shot = M_Plain();
    shot.move = M_MOVE_HOMING;
    shot.speed = 4.0f;
    PLAYER_BULLET *const bullet = M_FireOne(shot);
    m_Player.homing_target = (VEC3) { 292.0f, 384.0f, 0.0f };
    Timer_Set(&bullet->timer, 1);
    bullet->timer.previous = 0;
    Player_UpdateShots(&m_Player);
    CHECK(bullet->velocity.x > 0.0f);
    CHECK(bullet->angle == X87_Atan2(bullet->velocity.y, bullet->velocity.x));
    M_TearDown();
}

// Hitting

TEST(a_plain_shot_hits_once_and_stops_slowed_to_an_eighth)
{
    M_SetUp(SHOT_TYPE_REIMU);
    PLAYER_BULLET *const bullet = M_FireOne(M_Plain());
    const VEC3 at = bullet->pos;
    const VEC3 v = bullet->velocity;
    int32_t taken = 0;
    CHECK_EQ_INT(M_Damage(at, &taken), 30);
    CHECK_EQ_INT(bullet->state, PLAYER_BULLET_HIT);
    CHECK_EQ_INT(bullet->vm.script_index, PLAYER_FIRST_SCRIPT + 15);
    CHECK(bullet->pos.z == 0.1f);
    CHECK(bullet->velocity.x == v.x / 8.0f && bullet->velocity.y == v.y / 8.0f);
    CHECK_EQ_INT(M_CountEffects(M_EFFECT_SHOT_HIT), 1);
    CHECK_EQ_INT(M_Damage(at, &taken), 0);
    M_TearDown();
}

TEST(a_bomb_cuts_damage_to_a_fifth_and_the_high_gauge_adds_6_percent)
{
    M_SetUp(SHOT_TYPE_REIMU);
    int32_t taken = 0;
    TH08_SHT_SHOT shot = M_Plain();
    shot.damage = 4;
    VEC3 at = M_FireOne(shot)->pos;
    Session_SetBomb(true);
    CHECK_EQ_INT(M_Damage(at, &taken), 1);
    Session_SetBomb(false);
    Player_ResetShots(&m_Player);
    shot.damage = 50;
    at = M_FireOne(shot)->pos;
    Session_SetGauge(M_HIGH1);
    CHECK_EQ_INT(M_Damage(at, &taken), 53);
    M_TearDown();
}

TEST(hits_drain_the_time_orb_count_then_add_at_most_50)
{
    M_SetUp(SHOT_TYPE_REIMU);
    TH08_SHT_SHOT shot = M_Plain();
    shot.damage = 70;
    const VEC3 at = M_FireOne(shot)->pos;
    int32_t taken = 85;
    CHECK_EQ_INT(M_Damage(at, &taken), 70);
    CHECK_EQ_INT(taken, 5 + 50);
    M_TearDown();
}

TEST(piercing_shots_keep_hitting_and_passing_ones_fly_on)
{
    M_SetUp(SHOT_TYPE_REIMU);
    int32_t taken = 0;
    TH08_SHT_SHOT shot = M_Plain();
    shot.kind = M_KIND_PIERCING;
    PLAYER_BULLET *bullet = M_FireOne(shot);
    const VEC3 v = bullet->velocity;
    CHECK_EQ_INT(M_Damage(bullet->pos, &taken), 30);
    CHECK_EQ_INT(M_Damage(bullet->pos, &taken), 30);
    CHECK(bullet->velocity.y == v.y);
    Player_ResetShots(&m_Player);
    shot.kind = M_KIND_PASSING;
    bullet = M_FireOne(shot);
    CHECK_EQ_INT(M_Damage(bullet->pos, &taken), 30);
    CHECK_EQ_INT(bullet->state, PLAYER_BULLET_FLYING);
    M_TearDown();
}

TEST(a_lingering_shot_grows_then_hits_every_fourth_frame_in_a_spell_card)
{
    M_SetUp(SHOT_TYPE_REIMU);
    int32_t taken = 0;
    TH08_SHT_SHOT shot = M_Plain();
    shot.script = 2;
    shot.kind = M_KIND_PIERCING;
    shot.hit = M_HIT_LINGER;
    shot.damage = 9;
    PLAYER_BULLET *const bullet = M_FireOne(shot);
    CHECK_EQ_INT(M_Damage(bullet->pos, &taken), 9);
    // Fired as script 0x30c, which grows it to 48.
    CHECK(bullet->size.x == 48.0f);
    fake_SpellCard.state.active = true;
    Timer_Set(&bullet->timer, 2);
    CHECK_EQ_INT(M_Damage(bullet->pos, &taken), 0);
    Timer_Set(&bullet->timer, 4);
    CHECK_EQ_INT(M_Damage(bullet->pos, &taken), 3);
    M_TearDown();
}

TEST(bomb_hitboxes_deal_up_to_their_cap_and_spark_but_for_lasers)
{
    M_SetUp(SHOT_TYPE_REIMU);
    PLAYER_AREA *const box = &m_Player.bomb_hitboxes[0];
    *box = (PLAYER_AREA) {
        .x = 100.0f,
        .y = 100.0f,
        .width = 20.0f,
        .height = 20.0f,
        .frames_left = 10,
        .damage = 6,
        .max_damage = 20,
        .damage_interval = 1,
        .active = true,
    };
    int32_t taken = 0;
    const VEC3 at = { 100.0f, 100.0f, 0.0f };
    for (int32_t i = 0; i < 3; i++) {
        CHECK_EQ_INT(M_Damage(at, &taken), 6);
    }
    CHECK_EQ_INT(M_Damage(at, &taken), 2);
    CHECK_EQ_INT(box->damage, 0);
    CHECK_EQ_INT(M_CountEffects(EFFECT_BOMB_SPARK), 1);
    CHECK_EQ_INT(taken, 0);
    box->laser = true;
    box->damage = 1;
    box->max_damage = 0;
    for (int32_t i = 0; i < 4; i++) {
        M_Damage(at, &taken);
    }
    CHECK_EQ_INT(M_CountEffects(EFFECT_BOMB_SPARK), 1);
    box->frames_left = 9;
    box->damage_interval = 2;
    CHECK_EQ_INT(M_Damage(at, &taken), 0);
    M_TearDown();
}

TEST(a_turned_bomb_hitbox_lies_along_its_angle)
{
    M_SetUp(SHOT_TYPE_REIMU);
    PLAYER_AREA *const box = &m_Player.bomb_hitboxes[0];
    *box = (PLAYER_AREA) {
        .x = 100.0f,
        .y = 100.0f,
        .width = 100.0f,
        .height = 4.0f,
        .angle = 0.5f,
        .frames_left = 10,
        .damage = 6,
        .max_damage = 100,
        .damage_interval = 1,
        .active = true,
    };
    int32_t taken = 0;
    const float along_x = 40.0f * X87_Cos(0.5f);
    const float along_y = 40.0f * X87_Sin(0.5f);
    const VEC3 on = { 100.0f + along_x, 100.0f + along_y, 0.0f };
    const VEC3 mirrored = { 100.0f + along_x, 100.0f - along_y, 0.0f };
    CHECK_EQ_INT(M_Damage(on, &taken), 6);
    CHECK_EQ_INT(M_Damage(mirrored, &taken), 0);
    M_TearDown();
}

// Options

static int32_t M_OptionsOn(void)
{
    int32_t count = 0;
    for (int32_t i = 0; i < PLAYER_OPTION_COUNT; i++) {
        count += m_Player.options[i].kind != PLAYER_OPTION_NONE;
    }
    return count;
}

static void M_RunOptions(const int32_t frames)
{
    for (int32_t i = 0; i < frames; i++) {
        Player_UpdateOptions(&m_Player);
    }
}

TEST(characters_alone_start_their_options_at_the_reset)
{
    static const struct {
        uint8_t character;
        int32_t count;
        int32_t index;
        PLAYER_OPTION_KIND kind;
    } cases[] = {
        { SHOT_TYPE_REIMU, 0, 0, PLAYER_OPTION_NONE },
        { SHOT_TYPE_YUKARI, 1, 0, PLAYER_OPTION_HOMING },
        { SHOT_TYPE_ALICE, 1, 0, PLAYER_OPTION_FRONT },
        { SHOT_TYPE_REMILIA, 4, 3, PLAYER_OPTION_FOLLOWING_CIRCLING },
        { SHOT_TYPE_YOUMU, 1, 2, PLAYER_OPTION_TINTED_TRAILING },
        { SHOT_TYPE_YUYUKO, 2, 1, PLAYER_OPTION_SWIRL },
        { SHOT_TYPE_BARRIER_TEAM, 0, 0, PLAYER_OPTION_NONE },
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        M_SetUp(cases[i].character);
        CHECK_EQ_INT(M_OptionsOn(), cases[i].count);
        const PLAYER_OPTION *const option = &m_Player.options[cases[i].index];
        CHECK_EQ_INT(option->kind, cases[i].kind);
        CHECK_EQ_INT(option->index, cases[i].index);
        CHECK_EQ_INT(
            option->state,
            cases[i].count == 0 ? PLAYER_OPTION_OFF : PLAYER_OPTION_STARTING);
        M_TearDown();
    }
}

TEST(focus_starts_a_teams_options_and_unfocus_lets_them_leave)
{
    M_SetUp(SHOT_TYPE_SCARLET_TEAM);
    Player_SwitchOptions(&m_Player, true);
    CHECK_EQ_INT(M_OptionsOn(), 4);
    M_RunOptions(1);
    CHECK_EQ_INT(m_Player.options[3].state, PLAYER_OPTION_RUNNING);
    Player_SwitchOptions(&m_Player, false);
    CHECK_EQ_INT(m_Player.options[3].state, PLAYER_OPTION_LEAVING);
    M_RunOptions(17);
    CHECK_EQ_INT(M_OptionsOn(), 4);
    M_RunOptions(1);
    CHECK_EQ_INT(M_OptionsOn(), 0);
    CHECK_EQ_INT(m_Player.options[3].state, PLAYER_OPTION_OFF);
    M_TearDown();
}

TEST(the_ghost_team_unfocused_starts_its_trailing_option)
{
    M_SetUp(SHOT_TYPE_GHOST_TEAM);
    Player_SwitchOptions(&m_Player, true);
    CHECK_EQ_INT(m_Player.options[0].kind, PLAYER_OPTION_SWIRL);
    CHECK_EQ_INT(m_Player.options[1].kind, PLAYER_OPTION_SWIRL);
    M_RunOptions(1);
    m_Player.pos.x = 50.0f;
    m_Player.history[5].x = 0.0f;
    Player_SwitchOptions(&m_Player, false);
    CHECK_EQ_INT(m_Player.options[0].state, PLAYER_OPTION_LEAVING);
    CHECK_EQ_INT(m_Player.options[2].kind, PLAYER_OPTION_TRAILING);
    CHECK_EQ_INT(m_Player.options[2].state, PLAYER_OPTION_STARTING);
    CHECK(m_Player.history[5].x == 50.0f);
    CHECK(m_Player.history[PLAYER_HISTORY_COUNT - 1].x == 50.0f);
    M_TearDown();
}

TEST(other_teams_options_ignore_the_ghost_option)
{
    M_SetUp(SHOT_TYPE_BARRIER_TEAM);
    Player_SwitchOptions(&m_Player, false);
    CHECK_EQ_INT(M_OptionsOn(), 0);
    Player_SwitchOptions(&m_Player, true);
    CHECK_EQ_INT(m_Player.options[0].kind, PLAYER_OPTION_HOMING);
    M_TearDown();
}

TEST(a_homing_option_hovers_96_above_and_faces_its_drift)
{
    M_SetUp(SHOT_TYPE_YUKARI);
    M_RunOptions(1);
    const PLAYER_OPTION *const option = &m_Player.options[0];
    CHECK(option->pos.x == 192.0f && option->pos.y == 288.0f);
    CHECK_EQ_INT(option->vm.script_index, PLAYER_FIRST_SCRIPT + 0x12);
    m_Player.pos.x = 160.0f;
    M_RunOptions(1);
    CHECK(option->velocity.x == -0.4f);
    CHECK_EQ_INT(option->facing, 1);
    // Near the top it stays at y 32.
    m_Player.pos.y = 40.0f;
    M_RunOptions(200);
    CHECK(option->pos.y > 31.0f && option->pos.y < 33.0f);
    CHECK_EQ_INT(option->facing, 0);
    M_TearDown();
}

TEST(a_front_option_sits_32_above_but_holds_during_a_bomb)
{
    M_SetUp(SHOT_TYPE_ALICE);
    M_RunOptions(1);
    const PLAYER_OPTION *const option = &m_Player.options[0];
    CHECK(option->pos.x == 192.0f && option->pos.y == 352.0f);
    Session_SetBomb(true);
    m_Player.pos.x = 100.0f;
    M_RunOptions(1);
    CHECK(option->pos.x == 192.0f);
    Session_SetBomb(false);
    M_RunOptions(1);
    CHECK(option->pos.x == 100.0f);
    M_TearDown();
}

TEST(circling_options_circle_points_beside_the_player_turning_after_12)
{
    M_SetUp(SHOT_TYPE_SCARLET_TEAM);
    Player_SwitchOptions(&m_Player, true);
    M_RunOptions(1);
    const PLAYER_OPTION *const option = &m_Player.options[1];
    CHECK(option->center.x == 182.0f && option->center.y == 352.0f);
    CHECK(option->orbit_angle == MATH_PI);
    CHECK(option->pos.x == 174.0f);
    M_RunOptions(12);
    CHECK(option->orbit_angle == MATH_PI);
    M_RunOptions(1);
    CHECK(option->orbit_angle == Angle_AddNormalize(MATH_PI, -0.034906585f));
    // The center stays where it started.
    m_Player.pos.x = 0.0f;
    M_RunOptions(1);
    CHECK(option->center.x == 182.0f);
    M_TearDown();
}

TEST(remilias_options_follow_the_player_unfocused_and_trail_effects)
{
    M_SetUp(SHOT_TYPE_REMILIA);
    M_RunOptions(1);
    const PLAYER_OPTION *const option = &m_Player.options[0];
    CHECK(option->center.x == 162.0f);
    CHECK_EQ_INT(option->vm.color, 0xff80ffff);
    CHECK_EQ_INT(M_CountEffects(M_EFFECT_OPTION_TRAIL), 4);
    m_Player.pos.x = 172.0f;
    M_RunOptions(1);
    CHECK(option->center.x == 158.0f);
    m_Player.move.focused = 1;
    m_Player.pos.x = 0.0f;
    M_RunOptions(1);
    CHECK(option->center.x == 158.0f);
    CHECK_EQ_INT(option->vm.color, 0xffff8080);
    M_TearDown();
}

TEST(swirl_options_ease_to_32_beside_the_player)
{
    M_SetUp(SHOT_TYPE_YUYUKO);
    M_RunOptions(200);
    const PLAYER_OPTION *const left = &m_Player.options[0];
    const PLAYER_OPTION *const right = &m_Player.options[1];
    CHECK(left->center.x > 159.9f && left->center.x < 160.1f);
    CHECK(right->center.x > 223.9f && right->center.x < 224.1f);
    M_TearDown();
}

TEST(a_trailing_option_trails_the_oldest_position_and_turns_to_the_move)
{
    M_SetUp(SHOT_TYPE_YOUMU);
    PLAYER_OPTION *const option = &m_Player.options[2];
    m_Player.history[PLAYER_HISTORY_COUNT - 1].x = 92.0f;
    M_RunOptions(1);
    CHECK(option->center.x == 92.0f);
    CHECK(option->angle == -MATH_HALF_PI);
    m_Player.history[PLAYER_HISTORY_COUNT - 1].x = 192.0f;
    // Up is a half turn away: the angle jumps to it.
    m_Player.move.direction = 1;
    M_RunOptions(1);
    CHECK(option->center.x == 97.0f);
    CHECK(option->angle == MATH_HALF_PI);
    // Up left is an eighth turn away: the angle eases 7% of the way.
    m_Player.move.direction = 5;
    M_RunOptions(1);
    const float eased = (MATH_QUARTER_PI - MATH_HALF_PI) * 0.07f;
    CHECK(option->angle == Angle_AddNormalize(eased, MATH_HALF_PI));
    // Focused, Youmu's keeps its angle.
    m_Player.move.focused = 1;
    const float angle = option->angle;
    m_Player.move.direction = 2;
    M_RunOptions(1);
    CHECK(option->angle == angle);
    CHECK_EQ_INT(option->vm.color, 0xffff8080);
    M_TearDown();
}
