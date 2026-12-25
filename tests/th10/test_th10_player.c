#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th10/th10_anm_builder.h"
#include "tests/th10/th10_data.h"
#include "tests/th10/th10_ecl_builder.h"
#include "th10/anm.h"
#include "th10/bomb.h"
#include "th10/bullet_pool.h"
#include "th10/buttons.h"
#include "th10/data.h"
#include "th10/effect_pool.h"
#include "th10/enemy/ecl/file.h"
#include "th10/enemy/pool.h"
#include "th10/game_time.h"
#include "th10/hint.h"
#include "th10/player.h"
#include "th10/playfield.h"
#include "th10/session.h"

#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/host/null.h"
#include "core/io/reader.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/chain.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define M_LISTS_OFFSET 0x110
#define M_FIRST_SHOT 0x160
#define M_SHOT_SIZE 0x34
#define M_SCRIPT_COUNT 0x17
#define M_BOMB_SCRIPT 0x190
#define M_MARKER_SCRIPT 0x160
#define M_MARKER_RING_SCRIPT 0x161
#define M_HIT_SCRIPT 0x162
#define M_SPAWN_CHILD 88

// Describes one shot of a test shot type, with its callback numbers.
typedef struct {
    int8_t period;
    int8_t phase;
    int16_t damage;
    int8_t option;
    uint8_t kind;
    uint32_t on_fire;
    uint32_t on_update;
} M_SHOT;

typedef struct {
    uint8_t bytes[0x1000];
    size_t size;
} M_SHT;

static char *m_Directory;

static void M_Put(M_SHT *const sht, const size_t at, const void *data, size_t n)
{
    memcpy(&sht->bytes[at], data, n);
    if (at + n > sht->size) {
        sht->size = at + n;
    }
}

static void M_PutF32(M_SHT *const sht, const size_t at, const float value)
{
    M_Put(sht, at, &value, sizeof(value));
}

static size_t M_PutShot(M_SHT *const sht, size_t at, const M_SHOT *const shot)
{
    M_Put(sht, at, &shot->period, 1);
    M_Put(sht, at + 1, &shot->phase, 1);
    M_Put(sht, at + 2, &shot->damage, 2);
    M_PutF32(sht, at + 0x10, 16.0f);
    M_PutF32(sht, at + 0x14, -MATH_HALF_PI);
    M_PutF32(sht, at + 0x18, 12.0f);
    M_Put(sht, at + 0x1c, &shot->option, 1);
    M_Put(sht, at + 0x1d, &shot->kind, 1);
    const int16_t scripts[3] = { 0, 1, -1 };
    M_Put(sht, at + 0x1e, scripts, sizeof(scripts));
    M_Put(sht, at + 0x24, &shot->on_fire, 4);
    M_Put(sht, at + 0x28, &shot->on_update, 4);
    const uint32_t none[2] = { 0, 0 };
    M_Put(sht, at + 0x2c, none, sizeof(none));
    return at + M_SHOT_SIZE;
}

// Builds a shot type of 10 lists. Level n fires a shot of damage 10 + n
// from the player, every third frame, and a homing shot from each of its n
// options every fifth frame; the focused lists deal 20 + n. Each list
// ends with extra, unless its period is 0.
static void M_BuildSht(M_SHT *const sht, const M_SHOT *const extra)
{
    memset(sht, 0, sizeof(*sht));
    const uint16_t header[2] = { 3, 10 };
    M_Put(sht, 0, header, sizeof(header));
    M_PutF32(sht, 0x10, 4.5f);
    M_PutF32(sht, 0x14, 2.0f);
    for (int32_t row = 0; row < 20; row++) {
        M_PutF32(sht, 0x20 + (size_t)row * 12, (float)(row * 2));
        M_PutF32(sht, 0x24 + (size_t)row * 12, (float)-row);
    }
    size_t at = M_FIRST_SHOT;
    for (int32_t list = 0; list < 10; list++) {
        const uint32_t offset = (uint32_t)at;
        M_Put(sht, M_LISTS_OFFSET + (size_t)list * 8, &offset, 4);
        const int32_t level = list % SHOT_LEVEL_COUNT;
        const int16_t base = list < SHOT_LEVEL_COUNT ? 10 : 20;
        const M_SHOT main = { 3, 0, (int16_t)(base + level), 0, 0, 0, 0 };
        at = M_PutShot(sht, at, &main);
        for (int8_t option = 1; option <= level; option++) {
            const M_SHOT homing = { 5, 0, 6, option, 0, 1, 1 };
            at = M_PutShot(sht, at, &homing);
        }
        if (extra != nullptr && extra->period != 0) {
            at = M_PutShot(sht, at, extra);
        }
        const int8_t end = -1;
        M_Put(sht, at, &end, 1);
        at += M_SHOT_SIZE;
    }
}

static RESULT M_Read(const M_SHT *const sht, SHOT_TYPE *const out)
{
    READER reader;
    Reader_OpenBuffer(&reader, sht->bytes, sht->size, nullptr);
    const RESULT result = Player_ReadShotType(&reader, out);
    Reader_Close(&reader);
    return result;
}

static bool M_Fails(const M_SHOT *const extra)
{
    M_SHT sht;
    M_BuildSht(&sht, extra);
    SHOT_TYPE shot_type;
    return !Result_Ignore(M_Read(&sht, &shot_type));
}

TEST(a_shot_type_reads_its_speeds_and_option_places)
{
    M_SHT sht;
    M_BuildSht(&sht, nullptr);
    SHOT_TYPE shot_type;
    CHECK(Result_Log(M_Read(&sht, &shot_type), LOG_LEVEL_ERROR));
    CHECK(shot_type.speed == 4.5f);
    CHECK(shot_type.speed_focused == 2.0f);
    CHECK((int32_t)(shot_type.speed_diagonal * 100.0f) == 318);
    CHECK((int32_t)(shot_type.speed_diagonal_focused * 100.0f) == 141);
    CHECK(shot_type.options[3].x == 6.0f);
    CHECK(shot_type.options_focused[1].y == -11.0f);
    Player_FreeShotType(&shot_type);
}

TEST(each_power_level_picks_its_list)
{
    M_SHT sht;
    M_BuildSht(&sht, nullptr);
    SHOT_TYPE shot_type;
    CHECK(Result_Log(M_Read(&sht, &shot_type), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(Player_GetShotList(&shot_type, 19, false)->count, 1);
    CHECK_EQ_INT(Player_GetShotList(&shot_type, 20, false)->count, 2);
    CHECK_EQ_INT(Player_GetShotList(&shot_type, 99, false)->count, 5);
    const SHOT_LIST *const full = Player_GetShotList(&shot_type, 100, true);
    CHECK_EQ_INT(full->count, 5);
    CHECK_EQ_INT(full->shots[0].damage, 24);
    Player_FreeShotType(&shot_type);
}

TEST(callback_numbers_resolve_through_the_table)
{
    M_SHT sht;
    M_BuildSht(&sht, nullptr);
    SHOT_TYPE shot_type;
    CHECK(Result_Log(M_Read(&sht, &shot_type), LOG_LEVEL_ERROR));
    const SHOT *const main = &shot_type.lists[1].shots[0];
    const SHOT *const homing = &shot_type.lists[1].shots[1];
    CHECK(main->on_fire == nullptr && main->on_update == nullptr);
    CHECK(homing->on_fire == Player_TargetBullet);
    CHECK(homing->on_update == Player_SteerHomingBullet);
    CHECK(homing->on_hit == nullptr);
    Player_FreeShotType(&shot_type);
}

TEST(a_bad_shot_fails_the_shot_type)
{
    const M_SHOT unknown_fire = { 3, 0, 1, 0, 0, 2, 0 };
    const M_SHOT unknown_update = { 3, 0, 1, 0, 0, 0, 3 };
    const M_SHOT fifth_option = { 3, 0, 1, 5, 0, 0, 0 };
    const M_SHOT unknown_kind = { 3, 0, 1, 0, 1, 0, 0 };
    CHECK(M_Fails(&unknown_fire));
    CHECK(M_Fails(&unknown_update));
    CHECK(M_Fails(&fifth_option));
    CHECK(M_Fails(&unknown_kind));
    CHECK(!M_Fails(nullptr));
}

TEST(a_shot_type_needs_ten_lists)
{
    M_SHT sht;
    M_BuildSht(&sht, nullptr);
    const uint16_t count = 9;
    M_Put(&sht, 2, &count, sizeof(count));
    SHOT_TYPE shot_type;
    CHECK(!Result_Ignore(M_Read(&sht, &shot_type)));
}

TEST(a_homing_bullet_without_target_speeds_up_to_16)
{
    PLAYER_BULLET bullet;
    memset(&bullet, 0, sizeof(bullet));
    bullet.state = PLAYER_BULLET_FLYING;
    bullet.speed = 15.95f;
    Player_SteerHomingBullet(nullptr, &bullet);
    CHECK(bullet.speed == 16.0f);
    PLAYER_TARGET target = { { 100.0f, 0.0f, 0.0f }, true };
    bullet.target = &target;
    bullet.speed = 12.0f;
    Player_SteerHomingBullet(nullptr, &bullet);
    CHECK(bullet.target == nullptr);
}

TEST(a_homing_bullet_turns_a_fifth_of_the_way_to_its_target)
{
    PLAYER_BULLET bullet;
    memset(&bullet, 0, sizeof(bullet));
    bullet.state = PLAYER_BULLET_FLYING;
    bullet.speed = 12.0f;
    bullet.angle = 0.0f;
    PLAYER_TARGET target = { { 0.0f, 100.0f, 0.0f }, false };
    bullet.target = &target;
    Player_SteerHomingBullet(nullptr, &bullet);
    CHECK(bullet.angle > MATH_HALF_PI * 0.19f);
    CHECK(bullet.angle < MATH_HALF_PI * 0.21f);
    CHECK(bullet.speed == 11.7f);
}

TEST(a_laser_of_an_option_stays_on_it)
{
    static PLAYER player;
    memset(&player, 0, sizeof(player));
    player.options[1].pos = (PLAYER_POINT) { 1050, 30000 };
    const SHOT shot = { .offset_x = 2.0f, .offset_y = -8.0f, .option = 2 };
    PLAYER_BULLET bullet;
    memset(&bullet, 0, sizeof(bullet));
    bullet.shot = &shot;
    bullet.pos = (VEC3) { 99.0f, 99.0f, 1.0f };
    bullet.velocity = (VEC3) { 0.0f, -12.0f, 0.0f };
    Player_PinLaserToOption(&player, &bullet);
    CHECK(bullet.pos.x == 12.5f);
    CHECK(bullet.pos.y == 304.0f);
    CHECK(bullet.pos.z == 0.0f);
}

TEST(only_shots_of_options_follow_them)
{
    const M_SHOT of_player = { 3, 0, 1, 0, 3, 0, 2 };
    const M_SHOT of_option = { 3, 0, 1, 1, 3, 0, 2 };
    CHECK(M_Fails(&of_player));
    CHECK(!M_Fails(&of_option));
}

TEST(a_trailing_option_sits_on_the_history_until_focused)
{
    static PLAYER player;
    memset(&player, 0, sizeof(player));
    PLAYER_OPTION *const option = &player.options[1];
    option->index = 1;
    player.history[16] = (PLAYER_POINT) { 500, 1000 };
    Player_TrailOption(&player, option);
    CHECK_EQ_INT(option->target.x, 500);
    CHECK_EQ_INT(option->offset.y, 1000);
    CHECK(!option->was_focused);
    // Focused, it holds the offset and draws the history up to it.
    player.focused = true;
    player.fixed_pos = (PLAYER_POINT) { 100, 100 };
    player.history[8] = (PLAYER_POINT) { 0, 900 };
    Player_TrailOption(&player, option);
    CHECK_EQ_INT(option->target.x, 600);
    CHECK_EQ_INT(option->target.y, 1100);
    CHECK_EQ_INT(player.history[16].x, 600);
    CHECK_EQ_INT(player.history[12].x, 300);
    CHECK_EQ_INT(player.history[12].y, 1000);
    CHECK_EQ_INT(player.history[9].x, 75);
    CHECK(option->was_focused);
}

// Numbers the player's script while it does not move, which waits
// M_IDLE_WAIT frames on its sprite so that its time runs.
#define M_IDLE_SCRIPT 0
#define M_IDLE_WAIT 1000

static void M_WriteAnm(const char *const name)
{
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 256, 256, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 16.0f, 16.0f);
    const uint32_t args[1] = { 0 };
    for (int32_t i = 0; i < M_SCRIPT_COUNT; i++) {
        const int32_t script = AnmBuilder_BeginScript(anm, i);
        AnmBuilder_Instr(anm, script, 3, 0, 0, args, 1);
        if (i == M_IDLE_SCRIPT) {
            AnmBuilder_Instr(anm, script, 3, M_IDLE_WAIT, 0, args, 1);
        }
        AnmBuilder_Instr(anm, script, 63, 0, 0, args, 0);
        AnmBuilder_End(anm, script);
    }
    AnmBuilder_WriteFile(&builder, m_Directory, name);
}

// Writes bullet.anm, its scripts spread over the builder's entries, with
// Reimu's bomb as its last script, which never ends. The focus marker
// and the hit's ring each spawn a child. Script 0, the bullets', stops on
// an 8 by 8 sprite.
static void M_WriteBulletAnm(void)
{
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *anm = nullptr;
    const uint32_t none[1] = { 0 };
    const uint32_t ring[1] = { M_MARKER_RING_SCRIPT };
    for (int32_t i = 0; i <= M_BOMB_SCRIPT; i++) {
        if (i % ANM_BUILDER_MAX_SCRIPTS == 0) {
            anm = AnmBuilder_Add(&builder, 256, 256, "@");
        }
        const int32_t script = AnmBuilder_BeginScript(anm, i);
        if (i == M_MARKER_SCRIPT || i == M_HIT_SCRIPT) {
            AnmBuilder_Instr(anm, script, M_SPAWN_CHILD, 0, 0, ring, 1);
        }
        if (i == 0) {
            AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 8.0f, 8.0f);
            AnmBuilder_Instr(anm, script, 3, 0, 0, none, 1);
            AnmBuilder_Instr(anm, script, 63, 0, 0, none, 0);
        } else {
            AnmBuilder_Instr(anm, script, 2, 0, 0, none, 0);
        }
        AnmBuilder_End(anm, script);
    }
    AnmBuilder_WriteFile(&builder, m_Directory, "bullet.anm");
}

// Starts the player as the test shot type of character and shot_type.
// Starts a run of character and shot_type at power, its shot type built by
// M_BuildSht with extra.
// Writes stage 1's script: one enemy that waits, which lets the player
// focus, fire and raise the rank. The shots that hit it never kill it.
static void M_WriteEcl(void)
{
    static const TH10_ECL_INSTR main[] = {
        {
            .opcode = ECL_OP_WAIT,
            .arg_count = 1,
            .word_count = 1,
            .words = { { 100000 } },
        },
        { .opcode = ECL_OP_DELETE },
    };
    static const TH10_ECL_SUB subs[] = { { "main", main, 2 } };
    static uint8_t bytes[4096];
    const size_t size =
        Th10Ecl_Build(bytes, sizeof(bytes), nullptr, 0, subs, 1);
    Th10Data_WriteFile(m_Directory, "stage01.ecl", bytes, size);
}

static void M_SetupShotType(
    const char *const case_name, const CHARACTER character,
    const int32_t shot_type, const int32_t power, const M_SHOT *const extra)
{
    static const TH10_DATA_FILE version = { "th10_0100a.ver", "0100a" };
    m_Directory = TestDir_Prepare(case_name);
    Th10Data_WriteArchive(m_Directory, &version, 1);
    M_SHT sht;
    M_BuildSht(&sht, extra);
    char name[16];
    snprintf(name, sizeof(name), "pl%02d%c.sht", character, 'a' + shot_type);
    Th10Data_WriteFile(m_Directory, name, sht.bytes, sht.size);
    snprintf(name, sizeof(name), "pl%02d.anm", character);
    M_WriteAnm(name);
    M_WriteBulletAnm();
    M_WriteEcl();
    CHECK(Result_Log(Th10Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    Session_Reset();
    Session_SetCharacter(character);
    Session_SetShotType(shot_type);
    Session_StartGame(0, 0);
    Session_SetPower(power);
    CHECK(Result_Log(EffectPool_Register(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Bomb_Register(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Player_Register(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(EnemyPool_Register(1), LOG_LEVEL_ERROR));
    const ENEMY_SPAWN spawn = { .pos = { 0.0f, 32.0f, 0.0f }, .life = 1000000 };
    EnemyPool_Spawn(&spawn, EnemyEcl_FindSub("main"));
}

static void M_Setup(const char *const case_name, const int32_t power)
{
    M_SetupShotType(case_name, CHARACTER_REIMU, 0, power, nullptr);
}

static void M_Teardown(void)
{
    EnemyPool_Remove();
    Player_Remove();
    Bomb_Remove();
    Chain_Shutdown();
    Anm_Shutdown();
    Th10Data_Unmount();
    Mem_Free(m_Directory);
}

static void M_Run(const BUTTONS_SAMPLE input, const int32_t frames)
{
    for (int32_t i = 0; i < frames; i++) {
        Buttons_Latch(&input);
        Buttons_Update();
        Buttons_TakeLive();
        Chain_RunCalc();
    }
}

static int32_t M_CountBullets(void)
{
    int32_t count = 0;
    for (int32_t i = 0; i < PLAYER_BULLET_COUNT; i++) {
        count += g_Player->bullets[i].state == PLAYER_BULLET_FLYING;
    }
    return count;
}

TEST(the_player_flies_in_then_stops_at_the_right_edge)
{
    M_Setup("flies_in", 0);
    CHECK_EQ_INT(g_Player->state, PLAYER_RESPAWNING);
    M_Run((BUTTONS_SAMPLE) {}, 30);
    CHECK_EQ_INT(g_Player->fixed_pos.y, 48000 - 29 * 8000 / 60);
    M_Run((BUTTONS_SAMPLE) {}, 31);
    CHECK_EQ_INT(g_Player->state, PLAYER_ALIVE);
    CHECK_EQ_INT(g_Player->fixed_pos.y, 40000);
    M_Run((BUTTONS_SAMPLE) { .right = true }, 1);
    CHECK_EQ_INT(g_Player->fixed_pos.x, 450);
    M_Run((BUTTONS_SAMPLE) { .right = true }, 60);
    CHECK_EQ_INT(g_Player->fixed_pos.x, 18400);
    CHECK(g_Player->pos.x == 184.0f);
    M_Teardown();
}

// Fires a bullet distance away from where the player died, towards the
// middle of the play area, whose countdown runs with countdown, and
// returns its index.
static int32_t M_FireFromDeath(const float distance, const bool countdown)
{
    static bool was_free[BULLET_COUNT];
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        was_free[i] = g_BulletPool->bullets[i].state == BULLET_FREE;
    }
    const VEC3 death = g_Player->death_pos;
    const float y = death.y < 224.0f ? distance : -distance;
    BULLET_SHOOTER shooter;
    BulletPool_ResetShooter(&shooter);
    shooter.flags = 0;
    shooter.aim = BULLET_AIM_FAN;
    shooter.columns = 1;
    shooter.pos = (VEC3) { death.x, death.y + y, 0.0f };
    if (countdown) {
        shooter.commands[0] = (BULLET_COMMAND) {
            .flag = BULLET_FLAG_COUNTDOWN,
            .frames = 1000,
        };
    }
    BulletPool_FirePattern(&shooter);
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        if (was_free[i] && g_BulletPool->bullets[i].state != BULLET_FREE) {
            return i;
        }
    }
    TEST_FAIL("no bullet fired");
    return 0;
}

static BULLET_STATE M_BulletState(const int32_t i)
{
    return g_BulletPool->bullets[i].state;
}

// The circle grows from 64 by 17.07 a frame: 234.67 at frame 10, 303 at
// 14; within a quarter of it even countdown bullets go.
TEST(a_respawn_clears_a_growing_circle_for_30_frames_then_all)
{
    M_Setup("respawn_clear", 0);
    CHECK(Result_Log(BulletPool_Register(), LOG_LEVEL_ERROR));
    M_Run((BUTTONS_SAMPLE) {}, 10);
    const int32_t inside = M_FireFromDeath(150.0f, false);
    const int32_t outside = M_FireFromDeath(300.0f, false);
    const int32_t countdown = M_FireFromDeath(200.0f, true);
    const int32_t quarter = M_FireFromDeath(20.0f, true);
    M_Run((BUTTONS_SAMPLE) {}, 1);
    CHECK_EQ_INT(M_BulletState(inside), BULLET_CANCELLED);
    CHECK_EQ_INT(M_BulletState(outside), BULLET_FLYING);
    CHECK_EQ_INT(M_BulletState(countdown), BULLET_FLYING);
    CHECK_EQ_INT(M_BulletState(quarter), BULLET_CANCELLED);
    M_Run((BUTTONS_SAMPLE) {}, 19);
    CHECK_EQ_INT(g_Player->state, PLAYER_RESPAWNING);
    CHECK_EQ_INT(M_BulletState(outside), BULLET_CANCELLED);
    CHECK_EQ_INT(M_BulletState(countdown), BULLET_FLYING);
    // From frame 30 every bullet goes but those whose countdown runs.
    const int32_t near = M_FireFromDeath(20.0f, true);
    const int32_t far = M_FireFromDeath(400.0f, false);
    M_Run((BUTTONS_SAMPLE) {}, 1);
    CHECK_EQ_INT(M_BulletState(near), BULLET_FLYING);
    CHECK_EQ_INT(M_BulletState(far), BULLET_CANCELLED);
    CHECK_EQ_INT(M_BulletState(countdown), BULLET_FLYING);
    BulletPool_Remove();
    M_Teardown();
}

TEST(the_first_30_frames_alive_clear_all_bullets)
{
    M_Setup("alive_clear", 0);
    CHECK(Result_Log(BulletPool_Register(), LOG_LEVEL_ERROR));
    while (g_Player->state != PLAYER_ALIVE) {
        M_Run((BUTTONS_SAMPLE) {}, 1);
    }
    M_Run((BUTTONS_SAMPLE) {}, 20);
    const int32_t early = M_FireFromDeath(100.0f, false);
    const int32_t countdown = M_FireFromDeath(120.0f, true);
    M_Run((BUTTONS_SAMPLE) {}, 1);
    CHECK_EQ_INT(M_BulletState(early), BULLET_CANCELLED);
    CHECK_EQ_INT(M_BulletState(countdown), BULLET_FLYING);
    M_Run((BUTTONS_SAMPLE) {}, 10);
    const int32_t late = M_FireFromDeath(140.0f, false);
    M_Run((BUTTONS_SAMPLE) {}, 1);
    CHECK_EQ_INT(M_BulletState(late), BULLET_FLYING);
    BulletPool_Remove();
    M_Teardown();
}

TEST(a_next_stage_keeps_the_place_of_the_player)
{
    M_Setup("next_stage", 0);
    M_Run((BUTTONS_SAMPLE) { .right = true }, 90);
    const PLAYER_POINT place = g_Player->fixed_pos;
    Player_StartStage();
    CHECK_EQ_INT(g_Player->state, PLAYER_ALIVE);
    CHECK_EQ_INT(g_Player->fixed_pos.x, place.x);
    CHECK_EQ_INT(g_Player->fixed_pos.y, place.y);
    CHECK_EQ_INT(g_Player->fire_timer.current, -1);
    CHECK_EQ_INT(g_Player->state_timer.current, 0);
    CHECK_EQ_INT(g_Player->focus_timer.current, 0);
    M_Teardown();
}

TEST(the_angle_from_a_point_turns_to_the_player)
{
    M_Setup("angle_from", 0);
    M_Run((BUTTONS_SAMPLE) {}, 61);
    CHECK_EQ_INT(g_Player->state, PLAYER_ALIVE);
    const VEC3 pos = g_Player->pos;
    CHECK(Player_GetAngleFrom(pos) == MATH_HALF_PI);
    const VEC3 left = { pos.x - 40.0f, pos.y, 0.0f };
    CHECK(Player_GetAngleFrom(left) == 0.0f);
    const VEC3 right = { pos.x + 40.0f, pos.y, 0.0f };
    CHECK(Player_GetAngleFrom(right) == X87_Atan2(0.0f, -40.0f));
    const VEC3 below = { pos.x, pos.y + 40.0f, 0.0f };
    CHECK(Player_GetAngleFrom(below) == X87_Atan2(-40.0f, 0.0f));
    M_Teardown();
}

TEST(the_focus_marker_and_its_ring_follow_the_player)
{
    M_Setup("focus_marker", 0);
    M_Run((BUTTONS_SAMPLE) {}, 61);
    M_Run((BUTTONS_SAMPLE) { .focus = true, .left = true }, 10);
    const ANM_VM *const marker = Anm_Find(g_Player->focus_vm);
    CHECK(marker != nullptr);
    CHECK(marker->next_child != nullptr);
    const VEC3 screen = Playfield_ToScreen(g_Player->pos);
    CHECK(marker->pos_offset.x == screen.x);
    CHECK(marker->pos_offset.y == screen.y);
    CHECK(marker->next_child->pos_offset.x == screen.x);
    CHECK(marker->next_child->pos_offset.y == screen.y);
    M_Teardown();
}

TEST(focus_and_diagonals_take_their_own_speeds)
{
    M_Setup("focus_speeds", 0);
    M_Run((BUTTONS_SAMPLE) {}, 61);
    M_Run((BUTTONS_SAMPLE) { .focus = true, .left = true }, 1);
    CHECK(g_Player->focused);
    CHECK_EQ_INT(g_Player->fixed_pos.x, -200);
    M_Run((BUTTONS_SAMPLE) { .up = true, .right = true }, 1);
    CHECK(!g_Player->focused);
    CHECK_EQ_INT(g_Player->fixed_pos.x, -200 + 318);
    CHECK_EQ_INT(g_Player->fixed_pos.y, 40000 - 318);
    M_Run((BUTTONS_SAMPLE) { .focus = true, .down = true, .left = true }, 1);
    CHECK_EQ_INT(g_Player->fixed_pos.y, 40000 - 318 + 141);
    M_Run((BUTTONS_SAMPLE) { .down = true }, 30);
    CHECK_EQ_INT(g_Player->fixed_pos.y, 43200);
    M_Teardown();
}

TEST(a_hit_leaves_8_frames_before_the_death)
{
    M_Setup("death_window", 40);
    M_Run((BUTTONS_SAMPLE) {}, 61);
    const VEC3 size = { 4.0f, 4.0f, 0.0f };
    CHECK_EQ_INT(Player_CheckHit(g_Player->pos, size), PLAYER_CONTACT_HIT);
    CHECK_EQ_INT(g_Player->state, PLAYER_ALIVE);
    M_Run((BUTTONS_SAMPLE) {}, 60);
    const VEC3 beside = { g_Player->pos.x + 10.0f, g_Player->pos.y, 0.0f };
    CHECK_EQ_INT(Player_CheckHit(beside, size), PLAYER_CONTACT_GRAZE);
    const VEC3 far = { g_Player->pos.x + 40.0f, g_Player->pos.y, 0.0f };
    CHECK_EQ_INT(Player_CheckHit(far, size), PLAYER_CONTACT_NONE);
    CHECK_EQ_INT(Player_CheckHit(g_Player->pos, size), PLAYER_CONTACT_HIT);
    CHECK_EQ_INT(g_Player->state, PLAYER_HIT);
    M_Run((BUTTONS_SAMPLE) {}, 8);
    CHECK_EQ_INT(g_Player->state, PLAYER_HIT);
    CHECK_EQ_INT(g_Session->player.lives, 2);
    M_Run((BUTTONS_SAMPLE) {}, 1);
    CHECK_EQ_INT(g_Player->state, PLAYER_DYING);
    CHECK_EQ_INT(g_Session->player.lives, 1);
    CHECK_EQ_INT(g_Player->option_count, 0);
    M_Run((BUTTONS_SAMPLE) {}, 4);
    CHECK_EQ_INT(g_Session->player.power, 0);
    M_Run((BUTTONS_SAMPLE) {}, 26);
    CHECK_EQ_INT(g_Player->state, PLAYER_RESPAWNING);
    CHECK_EQ_INT(g_Player->fixed_pos.y, 48000);
    CHECK_EQ_INT(g_Player->invulnerable_timer.current, 279);
    M_Teardown();
}

// Kills the player of a new run of stage 1, in a replay or not, and
// returns the stage's record in *count.
static const HINT_TIP *M_DieInStage(const bool in_replay, int32_t *count)
{
    M_Setup("death_caution", 40);
    Session_SetStage(1);
    Session_SetReplay(in_replay);
    Hint_Reset();
    M_Run((BUTTONS_SAMPLE) {}, 121);
    const VEC3 size = { 4.0f, 4.0f, 0.0f };
    Player_CheckHit(g_Player->pos, size);
    M_Run((BUTTONS_SAMPLE) {}, 9);
    CHECK_EQ_INT(g_Player->state, PLAYER_DYING);
    return Hint_GetRecords(1, count);
}

TEST(a_death_adds_a_caution_tip_where_the_player_died)
{
    int32_t count;
    const HINT_TIP *const tips = M_DieInStage(false, &count);
    CHECK_EQ_INT(count, 1);
    CHECK(strcmp(tips[0].text, "Caution!") == 0);
    CHECK(tips[0].pos.x == g_Player->pos.x && tips[0].pos.y == g_Player->pos.y);
    CHECK_EQ_INT(tips[0].remain, 30);
    Hint_Reset();
    M_Teardown();
}

TEST(a_death_in_a_replay_adds_no_tip)
{
    int32_t count;
    M_DieInStage(true, &count);
    CHECK_EQ_INT(count, 0);
    M_Teardown();
}

TEST(a_bomb_costs_a_power_and_faith_and_shields_270_frames)
{
    M_Setup("bomb", 40);
    Session_SetFaith(80000);
    M_Run((BUTTONS_SAMPLE) {}, 61);
    const int32_t rank = g_Session->rank;
    M_Run((BUTTONS_SAMPLE) { .bomb = true }, 1);
    CHECK(g_Bomb->running);
    CHECK_EQ_INT(g_Session->player.power, 20);
    CHECK_EQ_INT(g_Player->option_count, 1);
    CHECK_EQ_INT(g_Session->faith.value, 7700);
    CHECK_EQ_INT(g_Session->rank, rank - 128);
    CHECK_EQ_INT(g_Player->invulnerable_timer.current, 269);
    // The sprite of the bomb never ends here, so it runs on.
    M_Run((BUTTONS_SAMPLE) { .bomb = true }, 10);
    CHECK_EQ_INT(g_Session->player.power, 20);
    CHECK_EQ_INT(g_Player->invulnerable_timer.current, 259);
    M_Teardown();
}

TEST(no_bomb_starts_under_a_whole_power)
{
    M_Setup("no_bomb", 19);
    M_Run((BUTTONS_SAMPLE) {}, 61);
    M_Run((BUTTONS_SAMPLE) { .bomb = true }, 1);
    CHECK(!g_Bomb->running);
    CHECK_EQ_INT(g_Session->player.power, 19);
    M_Teardown();
}

TEST(a_hit_places_its_ring_its_child_and_its_sparks_at_the_player)
{
    M_Setup("hit_effects", 0);
    M_Run((BUTTONS_SAMPLE) {}, 121);
    const VEC3 size = { 4.0f, 4.0f, 0.0f };
    CHECK_EQ_INT(Player_CheckHit(g_Player->pos, size), PLAYER_CONTACT_HIT);
    const VEC3 screen = Playfield_ToScreen(g_Player->pos);
    int32_t placed = 0;
    for (ANM_ID id = 1; id < 0x400; id++) {
        const ANM_VM *const vm = Anm_Find(id);
        if (vm == nullptr || vm->file != EFFECT_POOL_SLOT
            || vm->script_index < M_MARKER_RING_SCRIPT
            || vm->script_index > M_HIT_SCRIPT + 1) {
            continue;
        }
        CHECK(vm->pos_offset.x == screen.x);
        CHECK(vm->pos_offset.y == screen.y);
        placed++;
    }
    // The ring, its child and the 32 sparks.
    CHECK_EQ_INT(placed, 34);
    M_Teardown();
}

TEST(a_bomb_in_the_window_after_a_hit_saves_the_player)
{
    M_Setup("death_bomb", 40);
    Session_SetFaith(80000);
    M_Run((BUTTONS_SAMPLE) {}, 61);
    M_Run((BUTTONS_SAMPLE) {}, 120);
    const VEC3 size = { 4.0f, 4.0f, 0.0f };
    CHECK_EQ_INT(Player_CheckHit(g_Player->pos, size), PLAYER_CONTACT_HIT);
    CHECK_EQ_INT(g_Player->state, PLAYER_HIT);
    M_Run((BUTTONS_SAMPLE) {}, 7);
    M_Run((BUTTONS_SAMPLE) { .bomb = true }, 1);
    CHECK_EQ_INT(g_Player->state, PLAYER_ALIVE);
    CHECK(g_Bomb->running);
    CHECK_EQ_INT(g_Session->player.lives, 2);
    CHECK_EQ_INT(g_Session->player.power, 20);
    CHECK_EQ_INT(g_Session->faith.value, 8000);
    CHECK_EQ_INT(g_Player->state_timer.current, 61);
    CHECK_EQ_INT(g_Player->invulnerable_timer.current, 199);
    M_Teardown();
}

TEST(a_laser_hits_along_its_band_and_grazes_beside_it)
{
    M_Setup("laser_hit", 0);
    M_Run((BUTTONS_SAMPLE) {}, 61);
    const VEC3 pos = g_Player->pos;
    const VEC3 origin = { pos.x - 50.0f, pos.y, 0.0f };
    CHECK_EQ_INT(
        Player_CheckLaserHit(origin, 0.0f, 10.0f, 40.0f), PLAYER_CONTACT_NONE);
    const VEC3 below = { pos.x - 50.0f, pos.y + 12.0f, 0.0f };
    CHECK_EQ_INT(
        Player_CheckLaserHit(below, 0.0f, 10.0f, 100.0f), PLAYER_CONTACT_GRAZE);
    const VEC3 far = { pos.x - 50.0f, pos.y + 20.0f, 0.0f };
    CHECK_EQ_INT(
        Player_CheckLaserHit(far, 0.0f, 10.0f, 100.0f), PLAYER_CONTACT_NONE);
    // Invulnerable from the respawn, the player is not hit.
    CHECK_EQ_INT(
        Player_CheckLaserHit(origin, 0.0f, 10.0f, 100.0f), PLAYER_CONTACT_NONE);
    M_Run((BUTTONS_SAMPLE) {}, 60);
    const VEC3 above = { pos.x, pos.y - 50.0f, 0.0f };
    CHECK_EQ_INT(
        Player_CheckLaserHit(above, MATH_HALF_PI, 10.0f, 100.0f),
        PLAYER_CONTACT_HIT);
    CHECK_EQ_INT(g_Player->state, PLAYER_HIT);
    M_Teardown();
}

TEST(options_follow_the_power_and_fire_homing_shots)
{
    M_Setup("options", 40);
    CHECK_EQ_INT(g_Player->option_count, 2);
    CHECK(g_Player->options[1].active && !g_Player->options[2].active);
    // Two options take rows 1 and 2: x 2 * row, y -row, in hundredths.
    CHECK_EQ_INT(g_Player->options[1].offset.x, 400);
    CHECK_EQ_INT(g_Player->options[1].offset_focused.y, -1200);
    M_Run((BUTTONS_SAMPLE) {}, 61);
    PLAYER_TARGET target = { { 0.0f, 100.0f, 0.0f }, false };
    Player_SetHomingTarget(&target);
    M_Run((BUTTONS_SAMPLE) { .shoot = true }, 1);
    CHECK_EQ_INT(M_CountBullets(), 3);
    int32_t targeted = 0;
    for (int32_t i = 0; i < PLAYER_BULLET_COUNT; i++) {
        targeted += g_Player->bullets[i].target == &target;
    }
    CHECK_EQ_INT(targeted, 2);
    M_Run((BUTTONS_SAMPLE) { .shoot = true }, 3);
    CHECK_EQ_INT(M_CountBullets(), 4);
    M_Teardown();
}

TEST(no_power_fires_one_shot_every_third_frame)
{
    M_Setup("no_power", 0);
    M_Run((BUTTONS_SAMPLE) {}, 61);
    M_Run((BUTTONS_SAMPLE) { .shoot = true }, 7);
    CHECK_EQ_INT(M_CountBullets(), 3);
    CHECK_EQ_INT(g_Player->bullets[0].shot->damage, 10);
    M_Teardown();
}

// A shot leaves the play area by its sprite's width across and its
// height down, as 0x00428280 measures it.
TEST(a_shot_leaves_by_its_width_across_and_height_down)
{
    M_Setup("shot_margins", 0);
    M_Run((BUTTONS_SAMPLE) {}, 61);
    M_Run((BUTTONS_SAMPLE) { .shoot = true }, 1);
    static PLAYER player;
    player = *g_Player;
    PLAYER_BULLET *const bullet = &player.bullets[0];
    CHECK_EQ_INT(bullet->state, PLAYER_BULLET_FLYING);
    ANM_VM *const vm = Anm_Find(bullet->vm);
    CHECK(vm != nullptr);
    vm->sprite_width = 64.0f;
    vm->sprite_height = 16.0f;
    bullet->speed = 0.0f;
    FrameTimer_Set(&bullet->timer, 10);
    bullet->pos = (VEC3) { 232.0f, 200.0f, 0.0f };
    Player_UpdateShots(&player);
    CHECK_EQ_INT(bullet->state, PLAYER_BULLET_FLYING);
    bullet->pos = (VEC3) { 0.0f, -20.0f, 0.0f };
    Player_UpdateShots(&player);
    CHECK_EQ_INT(bullet->state, PLAYER_BULLET_FREE);
    M_Teardown();
}

// A replay plays the recorded buttons over the live ones, which the
// player does not read.
TEST(the_player_fires_on_the_play_buttons_and_not_the_live_ones)
{
    M_Setup("play_buttons", 0);
    M_Run((BUTTONS_SAMPLE) {}, 61);
    const BUTTONS_SAMPLE shoot = { .shoot = true };
    for (int32_t i = 0; i < 7; i++) {
        Buttons_Latch(&shoot);
        Buttons_Update();
        Buttons_Play(0, 0, 0);
        Chain_RunCalc();
    }
    CHECK_EQ_INT(M_CountBullets(), 0);
    const BUTTONS_SAMPLE none = {};
    for (int32_t i = 0; i < 7; i++) {
        Buttons_Latch(&none);
        Buttons_Update();
        Buttons_Play(BUTTONS_MASK_shoot, 0, 0);
        Chain_RunCalc();
    }
    CHECK_EQ_INT(M_CountBullets(), 3);
    M_Teardown();
}

// With no enemy left the player neither focuses, fires nor raises the
// rank; a bomb still starts.
TEST(without_enemies_the_player_neither_focuses_nor_fires)
{
    M_Setup("no_enemies", 40);
    EnemyPool_Reset();
    CHECK_EQ_INT(g_EnemyPool->count, 0);
    M_Run((BUTTONS_SAMPLE) {}, 61);
    CHECK_EQ_INT(g_Session->rank, 0);
    M_Run((BUTTONS_SAMPLE) { .focus = true, .shoot = true }, 15);
    CHECK(!g_Player->focused);
    CHECK_EQ_INT(M_CountBullets(), 0);
    CHECK_EQ_INT(g_Player->fire_timer.current, -1);
    M_Run((BUTTONS_SAMPLE) { .bomb = true }, 1);
    CHECK(g_Bomb->running);
    M_Teardown();
}

TEST(marisa_a_options_trail_the_player)
{
    M_SetupShotType("marisa_a", CHARACTER_MARISA, 0, 40, nullptr);
    CHECK(g_Player->options[1].update == Player_TrailOption);
    M_Run((BUTTONS_SAMPLE) {}, 61);
    // The second option sits 16 moves back in the history, which only
    // moves with the player, and eases 30% of the way there.
    M_Run((BUTTONS_SAMPLE) { .right = true }, 16);
    CHECK_EQ_INT(g_Player->options[1].pos.x, 0);
    M_Run((BUTTONS_SAMPLE) {}, 5);
    CHECK_EQ_INT(g_Player->options[1].pos.x, 0);
    M_Run((BUTTONS_SAMPLE) { .right = true }, 1);
    CHECK_EQ_INT(g_Player->options[1].pos.x, 450 * 30 / 100);
    M_Teardown();
}

static int32_t M_CountLasers(void)
{
    int32_t count = 0;
    for (int32_t i = 0; i < PLAYER_BULLET_COUNT; i++) {
        const PLAYER_BULLET *const bullet = &g_Player->bullets[i];
        count += bullet->state == PLAYER_BULLET_FLYING
            && bullet->shot->kind == SHOT_KIND_LASER;
    }
    return count;
}

TEST(marisa_b_lasers_stay_out_while_firing)
{
    const M_SHOT laser = { 15, 0, 4, 1, SHOT_KIND_LASER, 0, 2 };
    M_SetupShotType("marisa_b", CHARACTER_MARISA, 1, 20, &laser);
    M_Run((BUTTONS_SAMPLE) {}, 61);
    M_Run((BUTTONS_SAMPLE) { .shoot = true }, 1);
    CHECK_EQ_INT(M_CountLasers(), 1);
    CHECK(g_Player->laser_active[1]);
    // The next fire cycles find the laser out and fire no other.
    M_Run((BUTTONS_SAMPLE) { .shoot = true }, 40);
    CHECK_EQ_INT(M_CountLasers(), 1);
    M_Run((BUTTONS_SAMPLE) {}, 20);
    CHECK_EQ_INT(M_CountLasers(), 0);
    CHECK(!g_Player->laser_active[1]);
    M_Teardown();
}

TEST(marisa_b_options_start_on_the_player)
{
    M_SetupShotType("marisa_b_start", CHARACTER_MARISA, 1, 20, nullptr);
    M_Run((BUTTONS_SAMPLE) {}, 61);
    Session_SetPower(40);
    Player_RefreshPower();
    const PLAYER_POINT player = g_Player->fixed_pos;
    const PLAYER_OPTION *const option = &g_Player->options[1];
    CHECK_EQ_INT(option->pos.x, player.x);
    CHECK_EQ_INT(option->pos.y, player.y);
    CHECK_EQ_INT(option->target.x, player.x + option->offset.x);
    CHECK_EQ_INT(option->target.y, player.y + option->offset.y);
    // The next move puts it on its target at once.
    M_Run((BUTTONS_SAMPLE) {}, 1);
    CHECK_EQ_INT(option->pos.x, player.x + option->offset.x);
    CHECK_EQ_INT(option->pos.y, player.y + option->offset.y);
    M_Teardown();
}

TEST(marisa_c_options_stay_while_focused)
{
    M_SetupShotType("marisa_c", CHARACTER_MARISA, 2, 20, nullptr);
    CHECK(g_Player->options[0].update == Player_HoldOptionOnFocus);
    M_Run((BUTTONS_SAMPLE) {}, 61);
    const PLAYER_POINT held = g_Player->options[0].pos;
    M_Run((BUTTONS_SAMPLE) { .focus = true, .left = true }, 20);
    CHECK_EQ_INT(g_Player->options[0].pos.x, held.x);
    CHECK_EQ_INT(g_Player->options[0].pos.y, held.y);
    // They stay 29 more frames, until the ease is back at 30.
    M_Run((BUTTONS_SAMPLE) { .left = true }, 29);
    CHECK_EQ_INT(g_Player->option_ease, 29);
    CHECK_EQ_INT(g_Player->options[0].pos.x, held.x);
    M_Run((BUTTONS_SAMPLE) { .left = true }, 1);
    CHECK(g_Player->options[0].pos.x < held.x);
    M_Teardown();
}

TEST(the_retail_shot_types_load)
{
    const char *const dir = getenv("TH10_DATA");
    if (dir == nullptr || dir[0] == '\0') {
        TEST_SKIP("TH10_DATA names no folder of th10 1.00a");
    }
    CHECK(Result_Log(NullHost_OpenFiles(dir, nullptr), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Data_Mount(), LOG_LEVEL_ERROR));
    for (int32_t character = 0; character < CHARACTER_COUNT; character++) {
        for (int32_t type = 0; type < SHOT_TYPE_COUNT; type++) {
            char path[16];
            snprintf(path, sizeof(path), "pl%02d%c.sht", character, 'a' + type);
            SHOT_TYPE shot_type;
            CHECK(Result_Log(
                Player_LoadShotType(path, &shot_type), LOG_LEVEL_ERROR));
            printf(
                "%s: speed %.2f / %.2f, full power %d shots\n", path,
                shot_type.speed, shot_type.speed_focused,
                Player_GetShotList(&shot_type, 100, false)->count);
            Player_FreeShotType(&shot_type);
        }
    }
    NullHost_CloseFiles();
}

// Returns whether every shot of shot_type is plain and names no callback.
static bool M_IsPlain(const SHOT_TYPE *const shot_type)
{
    for (int32_t i = 0; i < SHOT_LEVEL_COUNT * 2; i++) {
        const SHOT_LIST *const list = i < SHOT_LEVEL_COUNT
            ? &shot_type->lists[i]
            : &shot_type->lists_focused[i - SHOT_LEVEL_COUNT];
        for (int32_t j = 0; j < list->count; j++) {
            const SHOT *const shot = &list->shots[j];
            if (shot->kind != SHOT_KIND_PLAIN || shot->on_fire != nullptr
                || shot->on_update != nullptr || shot->on_hit != nullptr) {
                return false;
            }
        }
    }
    return true;
}

TEST(reimu_b_and_c_fire_plain_shots_only)
{
    const char *const dir = getenv("TH10_DATA");
    if (dir == nullptr || dir[0] == '\0') {
        TEST_SKIP("TH10_DATA names no folder of th10 1.00a");
    }
    CHECK(Result_Log(NullHost_OpenFiles(dir, nullptr), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Data_Mount(), LOG_LEVEL_ERROR));
    static const char *const paths[] = { "pl00b.sht", "pl00c.sht" };
    for (size_t i = 0; i < ARRAY_SIZE(paths); i++) {
        SHOT_TYPE shot_type;
        CHECK(Result_Log(
            Player_LoadShotType(paths[i], &shot_type), LOG_LEVEL_ERROR));
        CHECK(M_IsPlain(&shot_type));
        Player_FreeShotType(&shot_type);
    }
    NullHost_CloseFiles();
}
