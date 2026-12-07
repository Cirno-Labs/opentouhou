#include "tests/gfx_recorder.h"
#include "tests/random_reference.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th07/fakes/fake.h"
#include "tests/th07/th07_anm_builder.h"
#include "tests/th07/th07_data.h"
#include "th07/anm.h"
#include "th07/ascii.h"
#include "th07/bullet_pool.h"
#include "th07/data.h"
#include "th07/game_time.h"
#include "th07/player.h"
#include "th07/playfield.h"
#include "th07/scene.h"
#include "th07/session.h"
#include "th07/sound.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/chain.h"
#include "stg/random.h"
#include "stg/timer.h"

#include <SDL3/SDL.h>
#include <math.h>
#include <string.h>

#define M_SPRITE 0x200
#define M_SPRITE_8 (M_SPRITE + 0)
#define M_SPRITE_16 (M_SPRITE + 16)
#define M_SPRITE_32 (M_SPRITE + 32)
#define M_SPRITE_64 (M_SPRITE + 48)
#define M_SPRITE_ORIGIN 0x292
#define M_LASER_SCRIPT 0x20a
#define M_SLOT 0xb
#define M_SPRITE_OP 3
#define M_DELETE_OP 1
#define M_ALPHA_OP 8
#define M_COLOR_OP 9
#define M_AUTO_ROTATE_OP 25
#define M_SOUND 7

static const TH07_DATA_FILE m_Version = { "th07_0100b.ver", "0100b" };
static char *m_Directory;

// Runs the bullets and spawns their drops, as the game manager does.
static CHAIN_STATUS M_Calc(void *const arg)
{
    const BULLET_DROPS drops = BulletPool_Update();
    ItemPool_SpawnDrops(drops.drops, drops.count);
    return CHAIN_CONTINUE;
}

// Draws an untextured quad between the lasers and the bullets, which
// marks where the game manager draws the items.
static CHAIN_STATUS M_Draw(void *const arg)
{
    BulletPool_DrawLasers();
    Anm_DrawRect((GFX_RECT) { 0, 0, 1, 1 }, COLOR_ARGB(0xff, 0x00, 0xff, 0x00));
    BulletPool_DrawBullets();
    return CHAIN_CONTINUE;
}

static void M_AddScript(
    ANM_BUILDER_ANM *const anm, const int32_t script, const int32_t sprite,
    const int16_t end)
{
    const int32_t index = AnmBuilder_BeginScript(anm, script - M_SPRITE);
    if (sprite >= 0) {
        const uint32_t arg = (uint32_t)(sprite - M_SPRITE);
        AnmBuilder_Instr(anm, index, M_SPRITE_OP, 0, 0, &arg, 1);
    }
    AnmBuilder_Instr(anm, index, M_DELETE_OP, end, 0, nullptr, 0);
    AnmBuilder_End(anm, index);
}

// Writes etama.anm: 16 sprites each 8, 16, 32 and 64 high from M_SPRITE_8,
// M_SPRITE_16, M_SPRITE_32 and M_SPRITE_64. The flying scripts of types 0,
// 1 to 6, 7 to 9 and 10 show the first sprite of each height, type 10 the
// sprite large_sprite. Spawn scripts end at frames 2 to 4, fade scripts at
// 4, flying scripts at 1000. Laser type 0 shows M_SPRITE_16.
static void M_WriteEtama(const int32_t large_sprite, const int16_t type1_end)
{
    static ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 256, 256, "@");
    for (int32_t i = 0; i < 16; i++) {
        AnmBuilder_AddSprite(anm, i, 0.0f, 0.0f, 8.0f, 8.0f);
        AnmBuilder_AddSprite(anm, 16 + i, 0.0f, 0.0f, 16.0f, 16.0f);
        AnmBuilder_AddSprite(anm, 32 + i, 0.0f, 0.0f, 32.0f, 32.0f);
        AnmBuilder_AddSprite(anm, 48 + i, 0.0f, 0.0f, 64.0f, 64.0f);
    }
    M_AddScript(anm, 512, M_SPRITE_8, 1000);
    M_AddScript(anm, 513, M_SPRITE_16, type1_end);
    for (int32_t i = 514; i <= 518; i++) {
        M_AddScript(anm, i, M_SPRITE_16, 1000);
    }
    for (int32_t i = 519; i <= 521; i++) {
        M_AddScript(anm, i, M_SPRITE_32, 1000);
    }
    M_AddScript(anm, 680, large_sprite, 1000);
    M_AddScript(anm, 527, M_SPRITE_8, 4);
    M_AddScript(anm, 528, M_SPRITE_16, 4);
    M_AddScript(anm, 529, M_SPRITE_32, 4);
    M_AddScript(anm, 681, M_SPRITE_64, 4);
    for (int32_t i = 0; i < 3; i++) {
        M_AddScript(anm, 530 + i, M_SPRITE_8, (int16_t)(2 + i));
        if (i != 1) {
            M_AddScript(anm, 533 + i, M_SPRITE_16, (int16_t)(2 + i));
        }
    }
    const int32_t spawn_2 = AnmBuilder_BeginScript(anm, 534 - M_SPRITE);
    const uint32_t spawn_2_args[] = {
        M_SPRITE_16 - M_SPRITE,
        0x80,
        0x123456,
        1,
    };
    AnmBuilder_Instr(anm, spawn_2, M_SPRITE_OP, 0, 0, &spawn_2_args[0], 1);
    AnmBuilder_Instr(anm, spawn_2, M_ALPHA_OP, 0, 0, &spawn_2_args[1], 1);
    AnmBuilder_Instr(anm, spawn_2, M_COLOR_OP, 0, 0, &spawn_2_args[2], 1);
    AnmBuilder_Instr(anm, spawn_2, M_AUTO_ROTATE_OP, 0, 0, &spawn_2_args[3], 1);
    AnmBuilder_Instr(anm, spawn_2, M_DELETE_OP, 3, 0, nullptr, 0);
    AnmBuilder_End(anm, spawn_2);
    M_AddScript(anm, 536, M_SPRITE_32, 3);
    M_AddScript(anm, M_LASER_SCRIPT, M_SPRITE_16, 1000);
    M_AddScript(anm, 682, M_SPRITE_64, 3);
    AnmBuilder_WriteFile(&builder, m_Directory, "data/etama.anm");
}

static void M_Prepare(
    const char *const case_name, const int32_t large_sprite,
    const int16_t type1_end)
{
    m_Directory = TestDir_Prepare(case_name);
    Th07Data_WriteArchive(m_Directory, &m_Version, 1);
    Th07Data_WriteMusic(m_Directory, nullptr, 0);
    char *const data = Str_Format("%s/data", m_Directory);
    CHECK(SDL_CreateDirectory(data));
    Mem_Free(data);
    M_WriteEtama(large_sprite, type1_end);
    CHECK(Result_Log(Th07Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Random_Seed(99);
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    memset(&fake_Scene, 0, sizeof(fake_Scene));
    Session_SetStageCleared(false);
    memset(&fake_PlayerState, 0, sizeof(fake_PlayerState));
    fake_PlayerState.clear_item = ITEM_STAR;
    memset(&fake_Ascii, 0, sizeof(fake_Ascii));
    memset(&fake_Item, 0, sizeof(fake_Item));
    memset(&fake_Player, 0, sizeof(fake_Player));
    memset(&fake_Sound, 0, sizeof(fake_Sound));
    fake_Player.graze = PLAYER_CONTACT_NONE;
    fake_Player.hit = PLAYER_CONTACT_NONE;
}

// Is M_Setup, with the flying script of type 1 ending at type1_end.
static void M_SetupType1End(
    const char *const case_name, const int16_t type1_end)
{
    M_Prepare(case_name, M_SPRITE_64, type1_end);
    CHECK(Result_Log(BulletPool_Register(M_Calc, M_Draw), LOG_LEVEL_ERROR));
    // Stands in for the laser origins, which lie past the test sprites.
    for (int32_t i = 0; i < 5; i++) {
        Anm_SetSpriteEntry(
            M_SPRITE_ORIGIN + i, Anm_GetSpriteEntry(M_SPRITE_16 + i));
    }
}

static void M_Setup(const char *const case_name)
{
    M_SetupType1End(case_name, 1000);
}

static void M_Teardown(void)
{
    Chain_Shutdown();
    Anm_Shutdown();
    Th07Data_Unmount();
    Mem_Free(m_Directory);
}

static void M_Frame(void)
{
    Chain_RunCalc();
}

static void M_Frames(const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        M_Frame();
    }
}

// Returns a shooter of one bullet of type at 100, 100, flying at angle
// with speed.
static BULLET_SHOOTER M_Shooter(
    const int16_t type, const float angle, const float speed)
{
    BULLET_SHOOTER shooter;
    BulletPool_ResetShooter(&shooter);
    shooter.type = type;
    shooter.pos = (VEC3) { 100.0f, 100.0f, 0.0f };
    shooter.angle1 = angle;
    shooter.speed1 = speed;
    shooter.speed2 = speed;
    shooter.columns = 1;
    shooter.rows = 1;
    shooter.aim = BULLET_AIM_FAN;
    return shooter;
}

static const BULLET *M_Fire(const BULLET_SHOOTER *const shooter)
{
    const BULLET *const bullet =
        &g_BulletPool->bullets[g_BulletPool->next_bullet];
    BulletPool_FirePattern(shooter);
    return bullet;
}

// Fires a bullet of type 1 at 100, 100 that stays there.
static const BULLET *M_FireStill(void)
{
    const BULLET_SHOOTER shooter = M_Shooter(1, 0.0f, 0.0f);
    return M_Fire(&shooter);
}

// Moves next_bullet to slot by firing bullets into the free slots before
// it, then frees them again.
static void M_SkipTo(const int32_t slot)
{
    const BULLET_SHOOTER shooter = M_Shooter(0, 0.0f, 0.0f);
    const BULLET *filled[BULLET_COUNT];
    int32_t count = 0;
    while (g_BulletPool->next_bullet != slot) {
        filled[count++] = M_Fire(&shooter);
    }
    for (int32_t i = 0; i < count; i++) {
        Bullet_Free(filled[i]);
    }
}

// Fires a still bullet and fades it through a clear area, before any
// other bullet could graze. Forgets the item and the player tests.
static const BULLET *M_FireFading(void)
{
    const BULLET *const bullet = M_FireStill();
    M_Frames(16);
    fake_Player.graze = PLAYER_CONTACT_CLEARED;
    M_Frame();
    fake_Player.graze = PLAYER_CONTACT_NONE;
    CHECK(bullet->state == BULLET_FADING);
    fake_Item.spawn_count = 0;
    fake_Player.graze_count = 0;
    fake_Player.hit_count = 0;
    return bullet;
}

static VEC3 M_Velocity(const float angle, const float speed)
{
    VEC3 v = {};
    X87_SinCosScale(angle, speed, &v.x, &v.y);
    return v;
}

static int32_t M_CountBullets(void)
{
    int32_t count = 0;
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        if (g_BulletPool->bullets[i].state != BULLET_FREE) {
            count++;
        }
    }
    return count;
}

static bool M_SameVec(const VEC3 a, const VEC3 b)
{
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

static int32_t M_CountSounds(const int32_t sound)
{
    int32_t count = 0;
    for (int32_t i = 0; i < fake_Sound.sound_count && i < FAKE_MAX_CALLS; i++) {
        if (fake_Sound.sounds[i] == sound) {
            count++;
        }
    }
    return count;
}

TEST(registering_loads_the_bullet_sprites_and_removing_releases_them)
{
    M_Setup("register");
    CHECK(Anm_GetScript(512) != nullptr);
    CHECK(Anm_GetScript(680) != nullptr);
    CHECK(g_BulletPool->types[0].flying.z_write_off);
    CHECK(g_BulletPool->types[0].spawning[2].z_write_off);
    CHECK(g_BulletPool->types[10].fading.z_write_off);
    CHECK_EQ_INT(g_BulletPool->types[10].flying.base_sprite, M_SPRITE_64);
    M_FireStill();
    BulletPool_Remove();
    CHECK(Anm_GetScript(512) == nullptr);
    CHECK(Anm_GetScript(680) == nullptr);
    CHECK_EQ_INT(M_CountBullets(), 0);
    CHECK(g_BulletPool->types[0].flying.script == nullptr);
    M_Teardown();
}

TEST(the_next_stage_keeps_the_bullet_sprites)
{
    M_Setup("kept_sprites");
    char *const path = TestDir_Join(m_Directory, "data/etama.anm");
    SDL_RemovePath(path);
    Mem_Free(path);
    Session_SetStageCleared(true);
    BulletPool_Remove();
    CHECK(Anm_GetScript(512) != nullptr);
    CHECK(Result_Log(BulletPool_Register(M_Calc, M_Draw), LOG_LEVEL_ERROR));
    CHECK(g_BulletPool->types[7].hitbox_size.x == 10.0f);
    Session_SetStageCleared(false);
    BulletPool_Remove();
    CHECK(Anm_GetScript(512) == nullptr);
    CHECK(!Result_Log(BulletPool_Register(M_Calc, M_Draw), LOG_LEVEL_DEBUG));
    M_Teardown();
}

TEST(a_bullet_script_without_a_sprite_fails_the_register)
{
    M_Prepare("no_sprite", -1, 1000);
    CHECK(!Result_Log(BulletPool_Register(M_Calc, M_Draw), LOG_LEVEL_DEBUG));
    M_Teardown();
}

TEST(registering_resets_the_bullets)
{
    M_Setup("register_reset");
    CHECK_EQ_INT(g_BulletPool->clear_item, ITEM_STAR);
    M_FireStill();
    BulletPool_ClearToBossStars();
    BulletPool_ClearAll();
    CHECK_EQ_INT(g_BulletPool->clear_item, ITEM_BOSS_STAR);
    CHECK(g_BulletPool->clear_frames != 0);
    BulletPool_Remove();
    CHECK(Result_Log(BulletPool_Register(M_Calc, M_Draw), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(M_CountBullets(), 0);
    CHECK_EQ_INT(g_BulletPool->next_bullet, 0);
    CHECK_EQ_INT(g_BulletPool->clear_frames, 0);
    CHECK_EQ_INT(g_BulletPool->clear_item, ITEM_STAR);
    M_Teardown();
}

TEST(the_hitbox_and_size_class_follow_the_sprite_height_and_the_script)
{
    M_Setup("hitbox");
    static const float sizes[BULLET_TYPE_COUNT] = {
        4.0f, 6.0f, 4.0f, 6.0f, 4.0f, 4.0f, 4.0f, 10.0f, 5.0f, 8.0f, 24.0f,
    };
    static const uint8_t classes[BULLET_TYPE_COUNT] = {
        5, 3, 4, 3, 4, 4, 4, 2, 1, 2, 0,
    };
    for (int16_t type = 0; type < BULLET_TYPE_COUNT; type++) {
        const BULLET_SHOOTER shooter = M_Shooter(type, 0.0f, 1.0f);
        const BULLET *const bullet = M_Fire(&shooter);
        CHECK(bullet->sprites.hitbox_size.x == sizes[type]);
        CHECK(bullet->sprites.hitbox_size.y == sizes[type]);
        CHECK(bullet->sprites.hitbox_size.z == 0.0f);
        CHECK_EQ_INT(bullet->sprites.size_class, classes[type]);
    }
    M_Teardown();
}

// Fires fans of 3 and 8 columns in both fan modes from angle1. Adding
// nothing keeps the last bits of the spread itself in the angles.
static void M_CheckFans(const float angle1)
{
    static const int16_t column_counts[] = { 3, 8 };
    for (int32_t i = 0; i < 2; i++) {
        const int16_t columns = column_counts[i];
        BULLET_SHOOTER shooter = M_Shooter(1, angle1, 4.0f);
        shooter.angle2 = 0.025f;
        shooter.speed2 = 0.41f;
        shooter.columns = columns;
        shooter.rows = 3;
        for (int32_t aim = BULLET_AIM_FAN_AT_PLAYER; aim <= BULLET_AIM_FAN;
             aim++) {
            shooter.aim = (BULLET_AIM)aim;
            const int32_t first = g_BulletPool->next_bullet;
            fake_Player.angle_from_count = 0;
            BulletPool_FirePattern(&shooter);
            CHECK_EQ_INT(fake_Player.angle_from_count, 1);
            CHECK(M_SameVec(fake_Player.angle_from_pos, shooter.pos));
            for (int32_t row = 0; row < 3; row++) {
                const float speed = 4.0f - (4.0f - 0.41f) * (float)row / 3.0f;
                for (int32_t col = 0; col < columns; col++) {
                    float angle = 0.0f;
                    if ((columns & 1) != 0) {
                        angle += (float)((col + 1) / 2) * 0.025f;
                    } else {
                        angle += (float)(col / 2) * 0.025f + 0.025f * 0.5f;
                    }
                    if ((col & 1) != 0) {
                        angle *= -1.0f;
                    }
                    if (aim == BULLET_AIM_FAN_AT_PLAYER) {
                        angle += fake_Player.angle_from;
                    }
                    angle += angle1;
                    const BULLET *const bullet =
                        &g_BulletPool->bullets[first + row * columns + col];
                    CHECK(bullet->angle == angle);
                    CHECK(bullet->speed == speed);
                    CHECK(
                        M_SameVec(bullet->velocity, M_Velocity(angle, speed)));
                    CHECK(bullet->pos.x == 100.0f && bullet->pos.z == 0.1f);
                }
            }
        }
    }
}

TEST(a_fan_spreads_its_columns_around_angle1)
{
    M_Setup("fan");
    M_CheckFans(0.25f);
    fake_Player.angle_from = 0.3f;
    M_CheckFans(0.0f);
    M_Teardown();
}

TEST(a_ring_spaces_its_columns_and_turns_each_row)
{
    M_Setup("ring");
    fake_Player.angle_from = 0.3f;
    for (int32_t aim = BULLET_AIM_RING_AT_PLAYER; aim <= BULLET_AIM_RING_OFFSET;
         aim++) {
        BULLET_SHOOTER shooter = M_Shooter(1, 0.25f, 2.0f);
        shooter.angle2 = 0.1f;
        shooter.columns = 5;
        shooter.rows = 2;
        shooter.aim = (BULLET_AIM)aim;
        const int32_t first = g_BulletPool->next_bullet;
        BulletPool_FirePattern(&shooter);
        for (int32_t row = 0; row < 2; row++) {
            for (int32_t col = 0; col < 5; col++) {
                float angle = 0.0f;
                if (aim == BULLET_AIM_RING_AT_PLAYER
                    || aim == BULLET_AIM_RING_OFFSET_AT_PLAYER) {
                    angle += 0.3f;
                }
                if (aim <= BULLET_AIM_RING) {
                    angle += (float)col * MATH_TWO_PI / 5.0f;
                    angle += (float)row * 0.1f + 0.25f;
                } else {
                    angle += MATH_PI / 5.0f;
                    angle += (float)col * MATH_TWO_PI / 5.0f;
                    angle += 0.25f;
                }
                const BULLET *const bullet =
                    &g_BulletPool->bullets[first + row * 5 + col];
                CHECK(bullet->angle == Angle_AddNormalize(angle, 0.0f));
                CHECK(M_SameVec(bullet->velocity, M_Velocity(angle, 2.0f)));
            }
        }
    }
    M_Teardown();
}

TEST(the_random_modes_draw_the_angle_before_the_speed)
{
    M_Setup("random");
    for (int32_t aim = BULLET_AIM_RANDOM_ANGLE; aim <= BULLET_AIM_RANDOM;
         aim++) {
        BULLET_SHOOTER shooter = M_Shooter(1, 1.5f, 3.0f);
        shooter.angle2 = -0.5f;
        shooter.speed2 = 1.0f;
        shooter.columns = 3;
        shooter.rows = 2;
        shooter.aim = (BULLET_AIM)aim;
        RANDOM_STATE expected = *g_Random;
        const int32_t first = g_BulletPool->next_bullet;
        BulletPool_FirePattern(&shooter);
        for (int32_t row = 0; row < 2; row++) {
            for (int32_t col = 0; col < 3; col++) {
                float angle = 0.0f;
                float speed = 3.0f - (3.0f - 1.0f) * (float)row / 2.0f;
                if (aim != BULLET_AIM_RING_RANDOM_SPEED) {
                    angle =
                        RandomReference_F32(&expected) * (1.5f - -0.5f) + -0.5f;
                }
                if (aim != BULLET_AIM_RANDOM_ANGLE) {
                    speed =
                        RandomReference_F32(&expected) * (3.0f - 1.0f) + 1.0f;
                }
                if (aim == BULLET_AIM_RING_RANDOM_SPEED) {
                    angle += (float)col * MATH_TWO_PI / 3.0f;
                    angle += (float)row * -0.5f + 1.5f;
                }
                const BULLET *const bullet =
                    &g_BulletPool->bullets[first + row * 3 + col];
                CHECK(bullet->angle == Angle_AddNormalize(angle, 0.0f));
                CHECK(bullet->speed == speed);
            }
        }
        CHECK(g_Random->seed == expected.seed);
        CHECK_EQ_INT(g_Random->generated, expected.generated);
    }
    M_Teardown();
}

TEST(a_single_row_takes_speed1)
{
    M_Setup("single_row");
    BULLET_SHOOTER shooter = M_Shooter(1, 0.0f, 3.0f);
    shooter.speed2 = 1.0f;
    CHECK(M_Fire(&shooter)->speed == 3.0f);
    M_Teardown();
}

TEST(the_velocity_takes_the_unnormalized_angle_at_the_game_speed)
{
    M_Setup("velocity");
    GameTime_SlowDown(0.5f);
    const BULLET_SHOOTER shooter = M_Shooter(1, 4.0f, 3.0f);
    const BULLET *const bullet = M_Fire(&shooter);
    CHECK(bullet->angle == Angle_AddNormalize(4.0f, 0.0f));
    CHECK(bullet->speed == 3.0f);
    CHECK(M_SameVec(bullet->velocity, M_Velocity(4.0f, 3.0f * 0.5f)));
    M_Teardown();
}

TEST(a_full_pool_stops_the_pattern)
{
    M_Setup("full");
    BULLET_SHOOTER shooter = M_Shooter(0, 0.0f, 0.0f);
    shooter.columns = BULLET_COUNT + 1;
    shooter.aim = BULLET_AIM_RANDOM_ANGLE;
    RANDOM_STATE expected = *g_Random;
    BulletPool_FirePattern(&shooter);
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        RandomReference_F32(&expected);
    }
    CHECK_EQ_INT(g_Random->generated, expected.generated);
    CHECK_EQ_INT(M_CountBullets(), BULLET_COUNT);
    CHECK_EQ_INT(g_BulletPool->next_bullet, 0);
    BulletPool_FirePattern(&shooter);
    CHECK_EQ_INT(g_Random->generated, expected.generated);
    CHECK_EQ_INT(g_BulletPool->next_bullet, 0);
    M_Teardown();
}

TEST(the_sound_flag_queues_the_sound_also_from_a_full_pool)
{
    M_Setup("sound");
    BULLET_SHOOTER shooter = M_Shooter(0, 0.0f, 0.0f);
    shooter.columns = BULLET_COUNT + 1;
    shooter.flags = BULLET_FLAG_SOUND;
    shooter.sound = M_SOUND;
    BulletPool_FirePattern(&shooter);
    BulletPool_FirePattern(&shooter);
    CHECK_EQ_INT(M_CountSounds(M_SOUND), 2);
    shooter.flags = 0;
    BulletPool_FirePattern(&shooter);
    CHECK_EQ_INT(fake_Sound.sound_count, 2);
    M_Teardown();
}

// Has count bullets in play at an update, then frees them all.
static void M_CountAtUpdate(const int32_t count)
{
    BULLET_SHOOTER shooter = M_Shooter(0, 0.0f, 0.0f);
    shooter.columns = (int16_t)count;
    BulletPool_FirePattern(&shooter);
    M_Frame();
    CHECK_EQ_INT(BulletPool_Count(), count);
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        if (g_BulletPool->bullets[i].state != BULLET_FREE) {
            Bullet_Free(&g_BulletPool->bullets[i]);
        }
    }
    fake_Player.angle_from_count = 0;
}

TEST(a_full_count_at_the_last_update_fires_nothing_and_no_sound)
{
    M_Setup("full_count");
    BULLET_SHOOTER shooter = M_Shooter(0, 0.0f, 0.0f);
    shooter.flags = BULLET_FLAG_SOUND;
    shooter.sound = M_SOUND;
    M_CountAtUpdate(BULLET_COUNT);
    BulletPool_FirePattern(&shooter);
    CHECK_EQ_INT(M_CountBullets(), 0);
    CHECK_EQ_INT(fake_Sound.sound_count, 0);
    CHECK_EQ_INT(fake_Player.angle_from_count, 0);
    M_Frame();
    M_CountAtUpdate(BULLET_COUNT - 1);
    BulletPool_FirePattern(&shooter);
    CHECK_EQ_INT(M_CountBullets(), 1);
    M_Teardown();
}

TEST(a_spawn_takes_the_first_free_bullet_from_next_bullet)
{
    M_Setup("next_free");
    BULLET_SHOOTER shooter = M_Shooter(0, 0.0f, 0.0f);
    shooter.columns = BULLET_COUNT;
    BulletPool_FirePattern(&shooter);
    const BULLET *const bullets = g_BulletPool->bullets;
    Bullet_Free(&bullets[2]);
    Bullet_Free(&bullets[4]);
    Bullet_Free(&bullets[5]);
    shooter.columns = 1;
    // Moves next_bullet past bullet 2 and frees bullet 2 again.
    BulletPool_FirePattern(&shooter);
    Bullet_Free(&bullets[2]);
    CHECK_EQ_INT(g_BulletPool->next_bullet, 3);
    BulletPool_FirePattern(&shooter);
    CHECK(g_BulletPool->bullets[4].state == BULLET_FLYING);
    CHECK(g_BulletPool->bullets[5].state == BULLET_FREE);
    CHECK_EQ_INT(g_BulletPool->next_bullet, 5);
    BulletPool_FirePattern(&shooter);
    Bullet_Free(&bullets[BULLET_COUNT - 1]);
    CHECK_EQ_INT(g_BulletPool->next_bullet, 6);
    BulletPool_FirePattern(&shooter);
    CHECK(g_BulletPool->bullets[BULLET_COUNT - 1].state == BULLET_FLYING);
    CHECK_EQ_INT(g_BulletPool->next_bullet, 0);
    BulletPool_FirePattern(&shooter);
    Bullet_Free(&bullets[2]);
    CHECK_EQ_INT(g_BulletPool->next_bullet, 3);
    BulletPool_FirePattern(&shooter);
    CHECK(g_BulletPool->bullets[2].state == BULLET_FLYING);
    CHECK_EQ_INT(g_BulletPool->next_bullet, 3);
    M_Teardown();
}

TEST(a_bullet_takes_the_sprites_of_its_color)
{
    M_Setup("colors");
    static const struct {
        int16_t type;
        int32_t fading;
    } cases[] = {
        { 0, M_SPRITE_8 + 2 },
        { 1, M_SPRITE_16 + 2 },
        { 7, M_SPRITE_32 + 3 },
        { 10, M_SPRITE_64 + 5 },
    };
    for (int32_t i = 0; i < (int32_t)ARRAY_SIZE(cases); i++) {
        BULLET_SHOOTER shooter = M_Shooter(cases[i].type, 0.0f, 0.0f);
        shooter.color = 5;
        shooter.flags = BULLET_FLAG_SPAWN_2;
        const BULLET *const bullet = M_Fire(&shooter);
        const BULLET_SPRITES *const type = &g_BulletPool->types[cases[i].type];
        CHECK_EQ_INT(bullet->sprites.flying.sprite, type->flying.sprite + 5);
        CHECK_EQ_INT(bullet->sprites.fading.sprite, cases[i].fading);
        CHECK_EQ_INT(bullet->sprites.spawning[1].sprite, cases[i].fading);
        CHECK_EQ_INT(bullet->color, 5);
    }
    M_Teardown();
}

// Fires a bullet of type 1, slows it down, which makes its base sprite
// the colored one, frees it and fires another into its slot. Returns the
// base sprite of the second.
static int32_t M_ReuseSlowedSlot(void)
{
    BULLET_SHOOTER shooter = M_Shooter(1, 0.0f, 0.0f);
    shooter.color = 3;
    const BULLET *const bullet = M_Fire(&shooter);
    BulletPool_SlowDown();
    CHECK_EQ_INT(
        bullet->sprites.flying.base_sprite,
        g_BulletPool->types[1].flying.sprite + 3);
    Bullet_Free(bullet);
    M_SkipTo((int32_t)(bullet - g_BulletPool->bullets));
    CHECK(M_FireStill() == bullet);
    return bullet->sprites.flying.base_sprite;
}

TEST(a_type_whose_script_ended_leaves_the_slot_its_last_sprite)
{
    M_SetupType1End("ended_type", 0);
    CHECK_EQ_INT(g_BulletPool->types[1].flying.pc, -1);
    CHECK_EQ_INT(M_ReuseSlowedSlot(), g_BulletPool->types[1].flying.sprite + 3);
    M_Teardown();
    M_Setup("running_type");
    CHECK_EQ_INT(
        M_ReuseSlowedSlot(), g_BulletPool->types[1].flying.base_sprite);
    M_Teardown();
}

TEST(a_spawning_bullet_starts_four_steps_back_and_moves_slower)
{
    M_Setup("spawning");
    static const BULLET_FLAG flags[] = {
        BULLET_FLAG_SPAWN_1,
        BULLET_FLAG_SPAWN_2,
        BULLET_FLAG_SPAWN_3,
    };
    static const float divisors[] = { 2.0f, 2.5f, 3.0f };
    for (int32_t i = 0; i < 3; i++) {
        BULLET_SHOOTER shooter = M_Shooter(1, 0.5f, 2.0f);
        shooter.flags = (int32_t)(flags[i] | BULLET_FLAG_SPAWN_3);
        const BULLET *const bullet = M_Fire(&shooter);
        CHECK(bullet->state == (BULLET_STATE)(BULLET_SPAWNING_1 + i));
        const VEC3 velocity = M_Velocity(0.5f, 2.0f);
        VEC3 pos = Vec3_Sub(
            (VEC3) { 100.0f, 100.0f, 0.1f }, Vec3_Scale(velocity, 4.0f));
        CHECK(M_SameVec(bullet->pos, pos));
        const VEC3 step = Vec3_Scale(velocity, 1.0f / divisors[i]);
        int32_t frames = 0;
        while (bullet->state != BULLET_FLYING && frames < 10) {
            M_Frame();
            pos = Vec3_Add(pos, step);
            frames++;
            CHECK_EQ_INT(bullet->graze_timer.current, 0);
        }
        CHECK_EQ_INT(frames, 2 + i);
        pos = Vec3_Add(pos, velocity);
        CHECK(M_SameVec(bullet->pos, pos));
        CHECK_EQ_INT(bullet->timer.current, 1);
    }
    M_Teardown();
}

TEST(a_bullet_grazes_after_sixteen_frames_at_the_game_speed)
{
    M_Setup("graze_timer");
    GameTime_SlowDown(0.5f);
    M_FireStill();
    fake_Player.graze = PLAYER_CONTACT_NONE;
    M_Frames(32);
    CHECK_EQ_INT(fake_Player.graze_count, 0);
    M_Frame();
    CHECK_EQ_INT(fake_Player.graze_count, 1);
    M_Teardown();
}

TEST(a_fading_bullet_moves_at_half_speed_and_is_freed_with_its_script)
{
    M_Setup("fading");
    const BULLET_SHOOTER shooter = M_Shooter(1, 0.0f, 2.0f);
    const BULLET *const bullet = M_Fire(&shooter);
    BulletPool_ClearAll();
    CHECK(bullet->state == BULLET_FADING);
    VEC3 pos = bullet->pos;
    for (int32_t i = 0; i < 3; i++) {
        M_Frame();
        pos = Vec3_Add(pos, Vec3_Scale(bullet->velocity, 1.0f / 2.0f));
        CHECK(M_SameVec(bullet->pos, pos));
    }
    M_Frame();
    CHECK(bullet->state == BULLET_FREE);
    M_Teardown();
}

TEST(a_freed_bullet_keeps_its_sprites_and_position)
{
    M_Setup("freed");
    BULLET_SHOOTER shooter = M_Shooter(1, 0.0f, 0.0f);
    shooter.pos.x = -100.0f;
    const BULLET *const bullet = M_Fire(&shooter);
    M_Frame();
    CHECK(bullet->state == BULLET_FREE);
    CHECK(bullet->pos.x == -100.0f);
    CHECK_EQ_INT(bullet->sprites.flying.script_index, 513);
    CHECK_EQ_INT(g_BulletPool->count, 1);
    M_Frame();
    CHECK_EQ_INT(g_BulletPool->count, 0);
    M_Teardown();
}

TEST(the_update_walks_bullet_0_then_the_rest_from_the_last_down)
{
    M_Setup("walk");
    static const int32_t slots[] = { 0, 1, 2, BULLET_COUNT - 1 };
    for (int32_t i = 0; i < 4; i++) {
        M_SkipTo(slots[i]);
        BULLET_SHOOTER shooter = M_Shooter(1, 0.0f, 0.0f);
        shooter.pos.x = (float)(10 + i);
        M_Fire(&shooter);
    }
    // Runs up to the frame of the first player tests.
    for (int32_t i = 0; i < 64 && fake_Player.graze_count == 0; i++) {
        M_Frame();
    }
    CHECK_EQ_INT(fake_Player.graze_count, 4);
    CHECK(fake_Player.grazes[0].pos.x == 10.0f);
    CHECK(fake_Player.grazes[1].pos.x == 13.0f);
    CHECK(fake_Player.grazes[2].pos.x == 12.0f);
    CHECK(fake_Player.grazes[3].pos.x == 11.0f);
    static const int32_t drawn[] = { 1, 2, BULLET_COUNT - 1, 0 };
    const BULLET *bullet = g_BulletPool->draw_lists[3];
    for (int32_t i = 0; i < 4; i++) {
        CHECK(bullet == &g_BulletPool->bullets[drawn[i]]);
        if (bullet == nullptr) {
            return;
        }
        bullet = bullet->next_drawn;
    }
    CHECK(bullet == nullptr);
    CHECK(g_BulletPool->draw_lists[5] == nullptr);
    M_Teardown();
}

TEST(zeroing_a_bullet_after_the_update_cuts_its_draw_list)
{
    M_Setup("cut_list");
    M_SkipTo(5);
    M_FireStill();
    const BULLET *const kept = M_FireStill();
    M_Frame();
    CHECK(g_BulletPool->bullets[5].next_drawn == kept);
    // A freed bullet stays in the list, and BulletPool_ClearAllToItems skips
    // it.
    Bullet_Free(kept);
    CHECK_EQ_INT(BulletPool_ClearAllToItems().count, 1);
    CHECK(g_BulletPool->draw_lists[3] == &g_BulletPool->bullets[5]);
    CHECK(g_BulletPool->bullets[5].state == BULLET_FREE);
    CHECK(g_BulletPool->bullets[5].next_drawn == nullptr);
    M_Teardown();
}

TEST(a_flying_bullet_moves_by_its_velocity_unscaled)
{
    M_Setup("flying");
    GameTime_SlowDown(0.5f);
    const BULLET_SHOOTER shooter = M_Shooter(1, 1.0f, 2.0f);
    const BULLET *const bullet = M_Fire(&shooter);
    const VEC3 velocity = bullet->velocity;
    VEC3 pos = bullet->pos;
    for (int32_t i = 0; i < 3; i++) {
        M_Frame();
        pos = Vec3_Add(pos, velocity);
    }
    CHECK(M_SameVec(bullet->pos, pos));
    CHECK(bullet->timer.current == 1 && bullet->timer.sub_frame == 0.5f);
    M_Teardown();
}

// Fires a still bullet of type 1 with the commands, and their flags.
static const BULLET *M_FireCommands(
    const BULLET_COMMAND *const commands, const int32_t count)
{
    BULLET_SHOOTER shooter = M_Shooter(1, 0.0f, 2.0f);
    shooter.bullet_sound = M_SOUND;
    for (int32_t i = 0; i < count; i++) {
        BulletPool_SetShooterCommand(&shooter, i, commands[i]);
    }
    return M_Fire(&shooter);
}

TEST(a_command_that_is_not_concurrent_waits_for_the_running_ones)
{
    M_Setup("waits");
    for (int32_t concurrent = 0; concurrent < 2; concurrent++) {
        const BULLET_COMMAND commands[] = {
            { .flag = BULLET_FLAG_START_FAST },
            {
                .flag = BULLET_FLAG_CURVE,
                .frames = 100,
                .concurrent = concurrent != 0,
            },
        };
        const BULLET *const bullet = M_FireCommands(commands, 2);
        CHECK_EQ_INT(bullet->running, BULLET_FLAG_START_FAST);
        CHECK_EQ_INT(bullet->next_command, 1);
        M_Frame();
        if (concurrent != 0) {
            CHECK_EQ_INT(
                bullet->running, BULLET_FLAG_START_FAST | BULLET_FLAG_CURVE);
            continue;
        }
        CHECK_EQ_INT(bullet->running, BULLET_FLAG_START_FAST);
        M_Frames(17);
        CHECK_EQ_INT(bullet->running, 0);
        CHECK_EQ_INT(bullet->next_command, 1);
        M_Frame();
        CHECK_EQ_INT(bullet->running, BULLET_FLAG_CURVE);
        CHECK_EQ_INT(bullet->next_command, 2);
    }
    M_Teardown();
}

TEST(a_command_without_its_flag_is_skipped_and_a_zero_flag_ends_them)
{
    M_Setup("skipped");
    BULLET_SHOOTER shooter = M_Shooter(1, 0.0f, 2.0f);
    shooter.commands[0] = (BULLET_COMMAND) { .flag = BULLET_FLAG_CURVE };
    BulletPool_SetShooterCommand(
        &shooter, 1, (BULLET_COMMAND) { .flag = BULLET_FLAG_START_FAST });
    const BULLET *bullet = M_Fire(&shooter);
    CHECK_EQ_INT(bullet->running, BULLET_FLAG_START_FAST);
    CHECK_EQ_INT(bullet->next_command, 2);
    shooter.commands[0] = (BULLET_COMMAND) {};
    bullet = M_Fire(&shooter);
    CHECK_EQ_INT(bullet->running, 0);
    CHECK_EQ_INT(bullet->next_command, 0);
    M_Teardown();
}

TEST(stay_outside_skips_the_play_area_test_and_starts_the_next_command)
{
    M_Setup("stay_outside");
    for (int32_t stay = 0; stay < 2; stay++) {
        BULLET_SHOOTER shooter = M_Shooter(1, MATH_PI, 1.0f);
        shooter.pos.x = -100.0f;
        if (stay != 0) {
            BulletPool_SetShooterCommand(
                &shooter, 0,
                (BULLET_COMMAND) {
                    .flag = BULLET_FLAG_STAY_OUTSIDE,
                    .frames = 3,
                });
            BulletPool_SetShooterCommand(
                &shooter, 1,
                (BULLET_COMMAND) { .flag = BULLET_FLAG_START_FAST });
        }
        const BULLET *const bullet = M_Fire(&shooter);
        if (stay == 0) {
            M_Frame();
            CHECK(bullet->state == BULLET_FREE);
            continue;
        }
        CHECK_EQ_INT(bullet->running, BULLET_FLAG_START_FAST);
        CHECK_EQ_INT(bullet->keep_outside_frames, 3);
        M_Frames(2);
        CHECK(bullet->state == BULLET_FLYING);
        M_Frame();
        CHECK(bullet->state == BULLET_FREE);
    }
    M_Teardown();
}

TEST(a_later_acceleration_or_curve_plays_the_sound_as_it_starts)
{
    M_Setup("start_sound");
    const BULLET_COMMAND commands[] = {
        { .flag = BULLET_FLAG_ACCELERATE, .frames = 50 },
        { .flag = BULLET_FLAG_CURVE, .frames = 50, .concurrent = true },
        { .flag = BULLET_FLAG_ACCELERATE, .frames = 50, .concurrent = true },
    };
    M_FireCommands(commands, 3);
    CHECK_EQ_INT(fake_Sound.sound_count, 0);
    M_Frame();
    CHECK_EQ_INT(M_CountSounds(M_SOUND), 1);
    M_Frame();
    CHECK_EQ_INT(M_CountSounds(M_SOUND), 2);
    M_Teardown();
}

TEST(a_fast_start_slows_to_the_speed_over_sixteen_frames)
{
    M_Setup("start_fast");
    GameTime_SlowDown(0.5f);
    const BULLET_COMMAND command = { .flag = BULLET_FLAG_START_FAST };
    const BULLET *const bullet = M_FireCommands(&command, 1);
    for (int32_t i = 0; i < 33; i++) {
        const float t = Timer_GetFloat(&bullet->start_fast.timer);
        M_Frame();
        const float extra = 5.0f - t * 5.0f / 16.0f;
        CHECK(M_SameVec(
            bullet->velocity, M_Velocity(0.0f, (extra + 2.0f) * 0.5f)));
    }
    CHECK_EQ_INT(bullet->running, BULLET_FLAG_START_FAST);
    M_Frames(2);
    CHECK_EQ_INT(bullet->running, 0);
    M_Teardown();
}

TEST(an_acceleration_adds_along_its_angle_and_turns_with_the_velocity)
{
    M_Setup("accelerate");
    static const float angles[] = { -990.0f, -989.5f, 1.0f };
    for (int32_t i = 0; i < 3; i++) {
        const BULLET_COMMAND command = {
            .args = { 0.25f, angles[i] },
            .frames = 3,
            .flag = BULLET_FLAG_ACCELERATE,
        };
        const BULLET *const bullet = M_FireCommands(&command, 1);
        const float angle = i == 0 ? 0.0f : angles[i];
        const VEC3 accel = M_Velocity(angle, 1.0f * 0.25f);
        CHECK(M_SameVec(bullet->accelerate.accel, accel));
        VEC3 velocity = bullet->velocity;
        for (int32_t frame = 0; frame < 3; frame++) {
            M_Frame();
            velocity = Vec3_Add(velocity, Vec3_Scale(accel, 1.0f));
            CHECK(M_SameVec(bullet->velocity, velocity));
            CHECK(bullet->angle == X87_Atan2(velocity.y, velocity.x));
        }
        CHECK(bullet->running != 0);
        M_Frame();
        CHECK_EQ_INT(bullet->running, 0);
        CHECK(M_SameVec(bullet->velocity, velocity));
    }
    M_Teardown();
}

TEST(a_curve_changes_speed_and_angle_at_the_game_speed)
{
    M_Setup("curve");
    GameTime_SlowDown(0.5f);
    const BULLET_COMMAND command = {
        .args = { 0.25f, 0.125f },
        .frames = 2,
        .flag = BULLET_FLAG_CURVE,
    };
    const BULLET *const bullet = M_FireCommands(&command, 1);
    float angle = 0.0f;
    float speed = 2.0f;
    for (int32_t i = 0; i < 4; i++) {
        M_Frame();
        angle = Angle_AddNormalize(angle, 0.5f * 0.125f);
        speed = 0.5f * 0.25f + speed;
        CHECK(bullet->angle == angle);
        CHECK(bullet->speed == speed);
        CHECK(M_SameVec(bullet->velocity, M_Velocity(angle, 0.5f * speed)));
    }
    M_Frame();
    CHECK_EQ_INT(bullet->running, 0);
    CHECK(bullet->speed == speed);
    M_Teardown();
}

TEST(a_turn_slows_between_turns_and_plays_the_sound_at_each)
{
    M_Setup("turn");
    const BULLET_COMMAND command = {
        .args = { 0.5f, 3.0f },
        .frames = 4,
        .count = 2,
        .flag = BULLET_FLAG_TURN,
    };
    const BULLET *const bullet = M_FireCommands(&command, 1);
    for (int32_t i = 0; i < 4; i++) {
        M_Frame();
        const float t = (float)i;
        CHECK(M_SameVec(
            bullet->velocity, M_Velocity(0.0f, 2.0f - t * 2.0f / 4.0f)));
    }
    CHECK_EQ_INT(fake_Sound.sound_count, 0);
    M_Frame();
    CHECK(bullet->angle == 0.5f);
    CHECK(bullet->speed == 3.0f);
    CHECK(M_SameVec(bullet->velocity, M_Velocity(0.5f, 3.0f)));
    CHECK_EQ_INT(M_CountSounds(M_SOUND), 1);
    CHECK_EQ_INT(bullet->running, BULLET_FLAG_TURN);
    M_Frame();
    CHECK(M_SameVec(
        bullet->velocity, M_Velocity(0.5f, 3.0f - 1.0f * 3.0f / 4.0f)));
    M_Frames(3);
    CHECK(bullet->angle == 0.5f + 0.5f);
    CHECK_EQ_INT(M_CountSounds(M_SOUND), 2);
    CHECK_EQ_INT(bullet->running, 0);
    M_Teardown();
}

TEST(a_turn_aims_at_the_player_or_to_its_angle)
{
    M_Setup("turn_to");
    fake_Player.angle_from = 3.0f;
    const BULLET_COMMAND commands[] = {
        {
            .args = { 0.5f, -999.0f },
            .frames = 1,
            .count = 1,
            .flag = BULLET_FLAG_TURN_AT_PLAYER,
        },
        {
            .args = { 0.75f, -998.0f },
            .frames = 1,
            .count = 1,
            .flag = BULLET_FLAG_TURN_TO,
        },
    };
    const BULLET *bullet = M_FireCommands(&commands[0], 1);
    M_Frames(2);
    CHECK(bullet->angle == Angle_AddNormalize(3.0f, 0.5f));
    CHECK(bullet->speed == 2.0f);
    CHECK(M_SameVec(fake_Player.angle_from_pos, bullet->pos) == false);
    bullet = M_FireCommands(&commands[1], 1);
    M_Frames(2);
    CHECK(bullet->angle == 0.75f);
    CHECK(bullet->speed == -998.0f);
    M_Teardown();
}

TEST(the_behaviors_run_together_in_one_frame)
{
    M_Setup("together");
    const BULLET_COMMAND commands[] = {
        { .flag = BULLET_FLAG_START_FAST },
        {
            .args = { 0.0f, 0.25f },
            .frames = 10,
            .flag = BULLET_FLAG_CURVE,
            .concurrent = true,
        },
    };
    const BULLET *const bullet = M_FireCommands(commands, 2);
    M_Frame();
    const float angle = Angle_AddNormalize(0.0f, 1.0f * 0.25f);
    CHECK(bullet->angle == angle);
    CHECK(M_SameVec(bullet->velocity, M_Velocity(angle, 1.0f * 2.0f)));
    CHECK_EQ_INT(bullet->start_fast.timer.current, 1);
    CHECK_EQ_INT(bullet->curve.timer.current, 1);
    M_Teardown();
}

// Fires a bullet of type 1 at pos with angle and the bounce flag, for max
// bounces at speed 3.
static const BULLET *M_FireBounce(
    const VEC3 pos, const float angle, const BULLET_FLAG flag,
    const int32_t max)
{
    BULLET_SHOOTER shooter = M_Shooter(1, angle, 5.0f);
    shooter.pos = pos;
    shooter.bullet_sound = M_SOUND;
    BulletPool_SetShooterCommand(
        &shooter, 0,
        (BULLET_COMMAND) { .args = { 3.0f }, .frames = max, .flag = flag });
    return M_Fire(&shooter);
}

TEST(a_bounce_turns_back_off_a_side_and_off_the_bottom)
{
    M_Setup("bounce");
    const BULLET *bullet = M_FireBounce(
        (VEC3) { 395.0f, 100.0f, 0.0f }, 0.0f, BULLET_FLAG_BOUNCE, 2);
    M_Frame();
    CHECK(bullet->angle == Angle_AddNormalize(-0.0f - MATH_PI, 0.0f));
    CHECK(bullet->speed == 3.0f);
    CHECK_EQ_INT(bullet->bounce.count, 1);
    CHECK_EQ_INT(M_CountSounds(M_SOUND), 1);
    bullet = M_FireBounce(
        (VEC3) { 100.0f, 460.0f, 0.0f }, MATH_HALF_PI, BULLET_FLAG_BOUNCE, 1);
    M_Frame();
    CHECK(bullet->angle == -MATH_HALF_PI);
    CHECK_EQ_INT(bullet->running, 0);
    M_Teardown();
}

TEST(a_bounce_without_the_bottom_counts_each_frame_below_it)
{
    M_Setup("bounce_no_bottom");
    const BULLET *const bullet = M_FireBounce(
        (VEC3) { 100.0f, 460.0f, 0.0f }, MATH_HALF_PI,
        BULLET_FLAG_BOUNCE_NO_BOTTOM, 3);
    M_Frames(2);
    CHECK(bullet->angle == MATH_HALF_PI);
    CHECK_EQ_INT(bullet->bounce.count, 2);
    CHECK_EQ_INT(M_CountSounds(M_SOUND), 2);
    CHECK_EQ_INT(bullet->out_of_bounds_frames, 2);
    M_Frame();
    CHECK_EQ_INT(bullet->running, 0);
    CHECK_EQ_INT(bullet->out_of_bounds_frames, 1);
    M_Frame();
    CHECK_EQ_INT(bullet->out_of_bounds_frames, 0);
    CHECK(bullet->state == BULLET_FLYING);
    M_Frame();
    CHECK(bullet->state == BULLET_FREE);
    M_Teardown();
}

TEST(a_turning_bullet_is_freed_after_0x80_frames_outside)
{
    M_Setup("outside");
    BULLET_SHOOTER shooter = M_Shooter(1, 0.0f, 0.0f);
    shooter.pos.x = -100.0f;
    BulletPool_SetShooterCommand(
        &shooter, 0,
        (BULLET_COMMAND) {
            .args = { 0.0f, 0.0f },
            .frames = 1000,
            .count = 1,
            .flag = BULLET_FLAG_TURN,
        });
    const BULLET *const bullet = M_Fire(&shooter);
    M_Frames(0x7f);
    CHECK(bullet->state == BULLET_FLYING);
    CHECK_EQ_INT(bullet->out_of_bounds_frames, 0x7f);
    M_Frame();
    CHECK(bullet->state == BULLET_FREE);
    M_Teardown();
}

TEST(a_bullet_back_inside_resets_its_frames_outside)
{
    M_Setup("back_inside");
    BULLET_SHOOTER shooter = M_Shooter(1, 0.0f, 1.0f);
    shooter.pos.x = -13.0f;
    BulletPool_SetShooterCommand(
        &shooter, 0,
        (BULLET_COMMAND) {
            .args = { 0.0f, 1.0f },
            .frames = 1000,
            .count = 1,
            .flag = BULLET_FLAG_TURN,
        });
    const BULLET *const bullet = M_Fire(&shooter);
    int32_t outside = 0;
    for (int32_t i = 0; i < 16 && bullet->out_of_bounds_frames >= outside;
         i++) {
        outside = bullet->out_of_bounds_frames;
        M_Frame();
    }
    CHECK(outside > 1);
    CHECK(bullet->state == BULLET_FLYING);
    CHECK_EQ_INT(bullet->out_of_bounds_frames, 0);
    M_Teardown();
}

TEST(a_graze_tests_the_hit_in_the_same_frame)
{
    M_Setup("graze");
    const BULLET *const bullet = M_FireStill();
    M_Frames(16);
    CHECK_EQ_INT(fake_Player.graze_count, 0);
    CHECK_EQ_INT(fake_Player.hit_count, 16);
    fake_Player.graze = PLAYER_CONTACT_BOX;
    M_Frame();
    CHECK(bullet->grazed);
    CHECK_EQ_INT(fake_Player.graze_count, 1);
    CHECK_EQ_INT(fake_Player.hit_count, 17);
    M_Frame();
    CHECK_EQ_INT(fake_Player.graze_count, 1);
    CHECK_EQ_INT(fake_Player.hit_count, 18);
    M_Teardown();
}

TEST(a_graze_without_contact_skips_the_hit)
{
    M_Setup("no_graze");
    const BULLET *const bullet = M_FireStill();
    M_Frames(16);
    fake_Player.hit_count = 0;
    fake_Player.hit = PLAYER_CONTACT_BOX;
    M_Frame();
    CHECK_EQ_INT(fake_Player.graze_count, 1);
    CHECK_EQ_INT(fake_Player.hit_count, 0);
    CHECK(bullet->state == BULLET_FLYING);
    M_Teardown();
}

TEST(a_clear_area_turns_a_bullet_into_the_item_of_the_area)
{
    M_Setup("clear_area");
    fake_PlayerState.clear_item = ITEM_BOSS_STAR;
    for (int32_t graze = 0; graze < 2; graze++) {
        const BULLET *const bullet = M_FireStill();
        M_Frames(graze != 0 ? 16 : 0);
        fake_Player.graze = PLAYER_CONTACT_CLEARED;
        fake_Player.hit = PLAYER_CONTACT_CLEARED;
        fake_Item.spawn_count = 0;
        fake_Player.hit_count = 0;
        M_Frame();
        CHECK(bullet->state == BULLET_FADING);
        CHECK_EQ_INT(fake_Item.spawn_count, 1);
        CHECK_EQ_INT(fake_Player.hit_count, graze != 0 ? 0 : 1);
        CHECK(M_SameVec(fake_Item.spawns[0].pos, bullet->pos));
        CHECK_EQ_INT(fake_Item.spawns[0].type, ITEM_BOSS_STAR);
        CHECK_EQ_INT(fake_Item.spawns[0].state, ITEM_HOMING);
        Bullet_Free(bullet);
        fake_Player.graze = PLAYER_CONTACT_NONE;
        fake_Player.hit = PLAYER_CONTACT_NONE;
    }
    M_Teardown();
}

TEST(a_resisting_bullet_ignores_clear_areas_but_not_the_hitbox)
{
    M_Setup("resists");
    BULLET_SHOOTER shooter = M_Shooter(1, 0.0f, 0.0f);
    shooter.flags = BULLET_FLAG_RESIST_CLEAR;
    const BULLET *const bullet = M_Fire(&shooter);
    M_Frames(16);
    fake_Player.hit_count = 0;
    fake_Player.graze = PLAYER_CONTACT_CLEARED;
    fake_Player.hit = PLAYER_CONTACT_BOX;
    M_Frame();
    CHECK(bullet->state == BULLET_FLYING);
    CHECK_EQ_INT(fake_Player.hit_count, 0);
    fake_Player.graze = PLAYER_CONTACT_BOX;
    fake_Player.hit = PLAYER_CONTACT_CLEARED;
    M_Frame();
    CHECK(bullet->state == BULLET_FLYING);
    CHECK_EQ_INT(fake_Player.hit_count, 1);
    fake_Player.hit = PLAYER_CONTACT_BOX;
    M_Frame();
    CHECK(bullet->state == BULLET_FADING);
    CHECK_EQ_INT(fake_Item.spawn_count, 0);
    M_Teardown();
}

// Returns a laser shooter at 100, 100 along 0.5 turned to the player, of
// type 0 and color 5, from 2 to 10, at most 100 long, 8 wide, moving 5,
// that starts 3 frames, hits from frame 1, fires 2 and ends 2, hitting 1
// frame of its end.
static BULLET_SHOOTER M_LaserShooter(void)
{
    BULLET_SHOOTER shooter = M_Shooter(0, 0.5f, 5.0f);
    shooter.color = 5;
    shooter.aim = BULLET_AIM_FAN_AT_PLAYER;
    shooter.flags = 0x10000 | BULLET_FLAG_SPAWN_1;
    shooter.laser.start_offset = 2.0f;
    shooter.laser.end_offset = 10.0f;
    shooter.laser.max_length = 100.0f;
    shooter.laser.width = 8.0f;
    shooter.laser.start_frames = 3;
    shooter.laser.firing_frames = 2;
    shooter.laser.end_frames = 2;
    shooter.laser.hit_start_frame = 1;
    shooter.laser.end_hit_frames = 1;
    return shooter;
}

// Runs a laser 3 wide in slot 0 until it ends, which leaves the slot
// showing that width. With hidden, the laser hides its origin while it
// starts, as ECL sets it.
static void M_LeaveLaser(const bool hidden)
{
    BULLET_SHOOTER shooter = M_LaserShooter();
    shooter.laser.width = 3.0f;
    LASER *const laser = BulletPool_SpawnLaser(&shooter);
    CHECK(laser == &g_BulletPool->lasers[0]);
    laser->hide_origin_while_starting = hidden;
    for (int32_t i = 0; i < 64 && laser->active; i++) {
        M_Frame();
    }
    CHECK(!laser->active);
    CHECK(laser->shown_width == 3.0f);
    CHECK(laser->hide_origin_while_starting == hidden);
    memset(&fake_Player, 0, sizeof(fake_Player));
    fake_Player.graze = PLAYER_CONTACT_NONE;
    fake_Player.hit = PLAYER_CONTACT_NONE;
}

TEST(a_laser_takes_its_values_from_the_shooter)
{
    M_Setup("laser");
    M_LeaveLaser(true);
    fake_Player.angle_from = 1.0f;
    const BULLET_SHOOTER shooter = M_LaserShooter();
    const LASER *const laser = BulletPool_SpawnLaser(&shooter);
    CHECK(laser == &g_BulletPool->lasers[0]);
    CHECK(laser->active);
    CHECK(laser->angle == 0.5f + 1.0f);
    CHECK(M_SameVec(fake_Player.angle_from_pos, shooter.pos));
    CHECK(M_SameVec(laser->pos, shooter.pos));
    CHECK_EQ_INT(laser->flags, BULLET_FLAG_SPAWN_1);
    CHECK(laser->start_offset == 2.0f && laser->end_offset == 10.0f);
    CHECK(laser->max_length == 100.0f && laser->width == 8.0f);
    CHECK(laser->speed == 5.0f);
    CHECK_EQ_INT(laser->start_frames, 3);
    CHECK_EQ_INT(laser->duration_frames, 2);
    CHECK_EQ_INT(laser->end_frames, 2);
    CHECK_EQ_INT(laser->hit_start_frame, 1);
    CHECK_EQ_INT(laser->end_hit_frames, 1);
    CHECK(laser->state == LASER_STARTING);
    CHECK(!laser->hide_origin_while_starting);
    CHECK(laser->shown_width == 3.0f);
    CHECK(laser->beam.script == Anm_GetScript(M_LASER_SCRIPT));
    CHECK_EQ_INT(laser->beam.sprite, M_SPRITE_16 + 5);
    CHECK_EQ_INT(laser->origin.sprite, M_SPRITE_ORIGIN + 2);
    CHECK(laser->origin.blend_add);
    M_Teardown();
}

TEST(a_laser_without_start_frames_starts_firing_unaimed)
{
    M_Setup("laser_firing");
    fake_Player.angle_from = 1.0f;
    BULLET_SHOOTER shooter = M_LaserShooter();
    shooter.aim = BULLET_AIM_FAN;
    shooter.laser.start_frames = 0;
    fake_Player.angle_from_count = 0;
    const LASER *const laser = BulletPool_SpawnLaser(&shooter);
    CHECK(laser->state == LASER_FIRING);
    CHECK(laser->angle == 0.5f);
    CHECK_EQ_INT(fake_Player.angle_from_count, 0);
    M_Teardown();
}

TEST(a_full_laser_pool_returns_a_spare_that_never_runs)
{
    M_Setup("laser_full");
    const BULLET_SHOOTER shooter = M_LaserShooter();
    for (int32_t i = 0; i < LASER_COUNT; i++) {
        CHECK(BulletPool_SpawnLaser(&shooter) == &g_BulletPool->lasers[i]);
    }
    LASER *const spare = BulletPool_SpawnLaser(&shooter);
    CHECK(spare != nullptr);
    CHECK(!spare->active);
    spare->speed = 5.0f;
    spare->end_offset = 1.0f;
    M_Frame();
    CHECK(spare->end_offset == 1.0f);
    CHECK(BulletPool_SpawnLaser(&shooter) == spare);
    M_Teardown();
}

TEST(a_laser_in_the_clear_frames_returns_laser_0_unless_it_resists)
{
    M_Setup("laser_clear_frames");
    BULLET_SHOOTER shooter = M_LaserShooter();
    LASER *const first = BulletPool_SpawnLaser(&shooter);
    BulletPool_ClearAll();
    shooter.laser.width = 20.0f;
    CHECK(BulletPool_SpawnLaser(&shooter) == first);
    CHECK(first->state == LASER_ENDING);
    CHECK(first->width == 0.0f);
    CHECK(!g_BulletPool->lasers[1].active);
    shooter.flags |= LASER_FLAG_RESIST_CLEAR;
    CHECK(BulletPool_SpawnLaser(&shooter) == &g_BulletPool->lasers[1]);
    CHECK(g_BulletPool->lasers[1].active);
    M_Frames(10);
    shooter.flags = 0;
    CHECK(BulletPool_SpawnLaser(&shooter) == &g_BulletPool->lasers[0]);
    CHECK(g_BulletPool->lasers[0].state == LASER_STARTING);
    M_Teardown();
}

TEST(a_laser_hits_through_its_states)
{
    M_Setup("laser_states");
    const BULLET_SHOOTER shooter = M_LaserShooter();
    LASER *const laser = BulletPool_SpawnLaser(&shooter);
    static const int32_t hits[] = { 0, 1, 1, 2, 1, 2, 0, 0 };
    static const LASER_STATE states[] = {
        LASER_STARTING, LASER_STARTING, LASER_STARTING, LASER_FIRING,
        LASER_FIRING,   LASER_ENDING,   LASER_ENDING,   LASER_ENDING,
    };
    for (int32_t frame = 0; frame < 8; frame++) {
        fake_Player.laser_hit_count = 0;
        M_Frame();
        CHECK_EQ_INT(fake_Player.laser_hit_count, hits[frame]);
        CHECK_EQ_INT(laser->state, states[frame]);
        CHECK(laser->active == (frame < 7));
    }
    M_Teardown();
}

TEST(a_laser_grazes_every_twelve_frames)
{
    M_Setup("laser_graze");
    BULLET_SHOOTER shooter = M_LaserShooter();
    shooter.laser.start_frames = 0;
    shooter.laser.firing_frames = 100;
    BulletPool_SpawnLaser(&shooter);
    for (int32_t frame = 0; frame < 25; frame++) {
        fake_Player.laser_hit_count = 0;
        M_Frame();
        CHECK_EQ_INT(fake_Player.laser_hit_count, 1);
        CHECK(fake_Player.laser_hits[0].can_graze == (frame % 12 == 0));
    }
    M_Teardown();
}

TEST(a_laser_without_end_frames_ends_after_firing)
{
    M_Setup("laser_no_end");
    BULLET_SHOOTER shooter = M_LaserShooter();
    shooter.laser.start_frames = 0;
    shooter.laser.firing_frames = 1;
    shooter.laser.end_frames = 0;
    LASER *const laser = BulletPool_SpawnLaser(&shooter);
    M_Frame();
    CHECK(laser->active);
    fake_Player.laser_hit_count = 0;
    M_Frame();
    CHECK(!laser->active);
    CHECK_EQ_INT(laser->state, LASER_ENDING);
    CHECK_EQ_INT(laser->timer.current, 0);
    CHECK_EQ_INT(fake_Player.laser_hit_count, 1);
    M_Teardown();
}

TEST(a_starting_laser_grows_in_its_last_30_frames_and_hits_with_it)
{
    M_Setup("laser_box");
    BULLET_SHOOTER shooter = M_LaserShooter();
    shooter.laser.start_offset = 0.0f;
    shooter.laser.start_frames = 40;
    shooter.laser.hit_start_frame = 0;
    LASER *const laser = BulletPool_SpawnLaser(&shooter);
    for (int32_t frame = 0; frame < 12; frame++) {
        fake_Player.laser_hit_count = 0;
        M_Frame();
        const float end = 10.0f + 5.0f * (float)(frame + 1);
        const float width =
            40 - 30 < frame ? (float)frame * 8.0f / 40.0f : 1.2f;
        const FAKE_LASER_HIT *const hit = &fake_Player.laser_hits[0];
        CHECK(hit->size.x == width / 2.0f);
        CHECK(hit->size.y == 8.0f / 2.0f);
        CHECK(hit->pos.x == end / 2.0f + 0.0f + 100.0f);
        CHECK(hit->pos.y == 100.0f);
        CHECK(M_SameVec(hit->origin, shooter.pos));
        CHECK(hit->angle == laser->angle);
        CHECK(laser->shown_width == width);
        CHECK(laser->beam.scale_x == width / 16.0f);
        CHECK(laser->beam.scale_y == end / 16.0f);
        CHECK(laser->beam.rotation.z == laser->angle + MATH_HALF_PI);
    }
    M_Teardown();
}

TEST(a_laser_runs_at_the_game_speed)
{
    M_Setup("laser_slow");
    BULLET_SHOOTER shooter = M_LaserShooter();
    shooter.laser.start_frames = 4;
    LASER *const laser = BulletPool_SpawnLaser(&shooter);
    shooter.flags = LASER_FLAG_FADE;
    shooter.laser.start_frames = 10;
    const LASER *const fading = BulletPool_SpawnLaser(&shooter);
    GameTime_SlowDown(0.5f);
    M_Frame();
    CHECK(laser->end_offset == 12.5f);
    CHECK(laser->shown_width == 1.2f);
    M_Frame();
    const int32_t alpha = X87_Ftol(0.5f * 255.0f / 10.0f);
    CHECK(fading->beam.color == (uint32_t)alpha << 24);
    M_Frames(2);
    CHECK(laser->end_offset == 20.0f);
    CHECK_EQ_INT(laser->timer.current, 2);
    CHECK(laser->shown_width == 1.5f * 8.0f / 4.0f);
    M_Teardown();
}

TEST(a_firing_laser_hits_with_its_length_and_follows_with_its_start)
{
    M_Setup("laser_length");
    BULLET_SHOOTER shooter = M_LaserShooter();
    shooter.laser.start_offset = -20.0f;
    shooter.laser.end_offset = 0.0f;
    shooter.laser.max_length = 12.0f;
    shooter.laser.start_frames = 0;
    shooter.laser.firing_frames = 100;
    LASER *const laser = BulletPool_SpawnLaser(&shooter);
    M_Frame();
    CHECK(laser->start_offset == 0.0f);
    CHECK(laser->end_offset == 5.0f);
    CHECK(fake_Player.laser_hits[0].size.x == 5.0f);
    M_Frame();
    M_Frame();
    CHECK(laser->end_offset == 15.0f);
    CHECK(laser->start_offset == 3.0f);
    fake_Player.laser_hit_count = 0;
    M_Frame();
    CHECK(fake_Player.laser_hits[0].size.x == 12.0f);
    CHECK(fake_Player.laser_hits[0].pos.x == 12.0f / 2.0f + 8.0f + 100.0f);
    M_Teardown();
}

TEST(an_ending_laser_narrows_and_hits_for_its_hit_frames)
{
    M_Setup("laser_ending");
    BULLET_SHOOTER shooter = M_LaserShooter();
    shooter.laser.start_frames = 0;
    shooter.laser.firing_frames = 0;
    shooter.laser.end_frames = 4;
    shooter.laser.end_hit_frames = 2;
    LASER *const laser = BulletPool_SpawnLaser(&shooter);
    for (int32_t frame = 0; frame < 4; frame++) {
        fake_Player.laser_hit_count = 0;
        M_Frame();
        const float width = 8.0f - (float)frame * 8.0f / 4.0f;
        CHECK(laser->beam.scale_x == width / 16.0f);
        const int32_t expected = frame == 0 ? 2 : frame < 2 ? 1 : 0;
        CHECK_EQ_INT(fake_Player.laser_hit_count, expected);
        if (frame == 1) {
            CHECK(fake_Player.laser_hits[0].size.x == width / 2.0f);
        }
    }
    M_Frame();
    CHECK(!laser->active);
    M_Teardown();
}

TEST(a_cleared_laser_narrows_from_its_shown_width_without_hitting)
{
    M_Setup("laser_cleared");
    BULLET_SHOOTER shooter = M_LaserShooter();
    shooter.laser.start_frames = 40;
    shooter.laser.end_hit_frames = 5;
    LASER *const laser = BulletPool_SpawnLaser(&shooter);
    shooter.flags = LASER_FLAG_FADE;
    shooter.laser.start_frames = 1;
    shooter.laser.firing_frames = 100;
    const LASER *const firing = BulletPool_SpawnLaser(&shooter);
    M_Frames(12);
    CHECK(firing->state == LASER_FIRING);
    BulletPool_ClearAll();
    CHECK(laser->width == 11.0f * 8.0f / 40.0f);
    CHECK(firing->width == 8.0f);
    fake_Player.laser_hit_count = 0;
    M_Frame();
    CHECK(laser->beam.scale_x == laser->width / 16.0f);
    CHECK_EQ_INT(fake_Player.laser_hit_count, 0);
    M_Teardown();
}

TEST(a_fading_laser_fades_in_again_as_it_ends)
{
    M_Setup("laser_fade");
    BULLET_SHOOTER shooter = M_LaserShooter();
    shooter.flags = LASER_FLAG_FADE;
    shooter.laser.start_frames = 10;
    shooter.laser.firing_frames = 0;
    shooter.laser.end_frames = 20;
    LASER *const laser = BulletPool_SpawnLaser(&shooter);
    for (int32_t frame = 0; frame < 10; frame++) {
        M_Frame();
        const int32_t alpha = X87_Ftol((float)frame * 255.0f / 10.0f);
        CHECK(laser->beam.color == (uint32_t)alpha << 24);
    }
    M_Frame();
    CHECK_EQ_INT(laser->state, LASER_ENDING);
    CHECK(laser->beam.color == 0);
    for (int32_t frame = 1; frame < 15; frame++) {
        M_Frame();
        int32_t alpha = X87_Ftol((float)frame * 255.0f / 10.0f);
        if (alpha > 0xff) {
            alpha = 0xff;
        }
        CHECK(laser->beam.color == (uint32_t)alpha << 24);
    }
    M_Teardown();
}

TEST(a_fading_laser_cleared_as_it_starts_keeps_the_last_shown_width)
{
    M_Setup("laser_fade_clear");
    BULLET_SHOOTER shooter = M_LaserShooter();
    shooter.flags = LASER_FLAG_FADE;
    shooter.laser.start_frames = 10;
    M_LeaveLaser(false);
    LASER *const laser = BulletPool_SpawnLaser(&shooter);
    M_Frame();
    BulletPool_ClearAll();
    CHECK(laser->width == 3.0f);
    M_Teardown();
}

TEST(a_laser_ends_once_its_start_reaches_640)
{
    M_Setup("laser_far");
    BULLET_SHOOTER shooter = M_LaserShooter();
    shooter.laser.start_offset = 639.0f;
    shooter.laser.end_offset = 650.0f;
    shooter.laser.max_length = 10.0f;
    shooter.laser.start_frames = 0;
    shooter.laser.firing_frames = 100;
    LASER *const laser = BulletPool_SpawnLaser(&shooter);
    M_Frame();
    CHECK(laser->start_offset == 645.0f);
    CHECK(!laser->active);
    CHECK_EQ_INT(laser->timer.current, 1);
    M_Teardown();
}

static void M_StartDraw(void)
{
    GfxRecorder_Start();
    if (Anm_GetTexture(M_SLOT) == nullptr) {
        CHECK(IS_OK(Anm_CreateTexture(M_SLOT, 256, 256, ANM_TEXTURE_RGBA8)));
    }
    Playfield_ResetArea();
    Playfield_Update();
    Playfield_SetViewport(true);
}

static void M_DrawFrame(void)
{
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
}

static bool M_IsItemQuad(const int32_t index)
{
    return GfxRecorder_Quad(index)->texture == nullptr;
}

static float M_QuadCenterX(const int32_t index)
{
    const GFX_VERTEX *const v = GfxRecorder_Quad(index)->vertices;
    return (v[0].position.x + v[1].position.x + v[2].position.x
            + v[3].position.x)
        / 4.0f;
}

TEST(the_bullets_draw_by_size_class_each_against_the_walk)
{
    M_Setup("draw_classes");
    M_StartDraw();
    static const int16_t types[] = { 1, 0, 10, 1 };
    const BULLET *bullets[4];
    for (int32_t i = 0; i < 4; i++) {
        BULLET_SHOOTER shooter = M_Shooter(types[i], 0.0f, 0.0f);
        shooter.pos.x = 110.0f + 10.0f * (float)i;
        bullets[i] = M_Fire(&shooter);
    }
    M_Frame();
    M_DrawFrame();
    static const int32_t order[] = { 2, 3, 0, 1 };
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 5);
    CHECK(M_IsItemQuad(0));
    for (int32_t i = 0; i < 4; i++) {
        const float x = 32.0f + 110.0f + 10.0f * (float)order[i];
        CHECK(fabsf(M_QuadCenterX(1 + i) - x) <= 1.0f);
        CHECK(bullets[i]->sprites.flying.pos.y == 16.0f + 100.0f);
        CHECK(bullets[i]->sprites.flying.pos.z == 0.05f);
    }
    GfxRecorder_Stop();
    M_Teardown();
}

TEST(a_bullet_draws_the_sprite_of_its_state_in_white_and_turned)
{
    M_Setup("draw_bullet");
    M_StartDraw();
    BULLET_SHOOTER shooter = M_Shooter(1, 0.5f, 0.0f);
    shooter.flags = BULLET_FLAG_SPAWN_2;
    const BULLET *const bullet = M_Fire(&shooter);
    M_Frame();
    const ANM_VM *const vm = &bullet->sprites.spawning[1];
    CHECK(vm->color == COLOR_ARGB(0x80, 0x12, 0x34, 0x56));
    CHECK_EQ_INT(vm->auto_rotate, 1);
    M_DrawFrame();
    CHECK(vm->pos.x == 32.0f + bullet->pos.x);
    CHECK(vm->pos.y == 16.0f + bullet->pos.y);
    CHECK(vm->pos.z == 0.05f);
    CHECK(vm->color == COLOR_ARGB(0x80, 0xff, 0xff, 0xff));
    CHECK(vm->rotation.z == Angle_AddNormalize(bullet->angle, MATH_HALF_PI));
    CHECK(vm->rotation_changed);
    CHECK(bullet->sprites.flying.pos.z != 0.05f);
    BulletPool_ClearAll();
    M_DrawFrame();
    CHECK(bullet->sprites.fading.pos.z == 0.05f);
    GfxRecorder_Stop();
    M_Teardown();
}

TEST(a_laser_draws_its_beam_and_origin_before_the_items_and_bullets)
{
    M_Setup("draw_laser");
    M_StartDraw();
    BULLET_SHOOTER shooter = M_LaserShooter();
    shooter.aim = BULLET_AIM_FAN;
    LASER *const laser = BulletPool_SpawnLaser(&shooter);
    M_FireStill();
    M_Frame();
    laser->beam.color = COLOR_ARGB(0x40, 0x12, 0x34, 0x56);
    M_DrawFrame();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 4);
    CHECK(!M_IsItemQuad(0) && !M_IsItemQuad(1));
    CHECK(M_IsItemQuad(2) && !M_IsItemQuad(3));
    CHECK(fabsf(M_QuadCenterX(3) - (32.0f + 100.0f)) <= 1.0f);
    float s;
    float c;
    X87_SinCos(laser->angle, &s, &c);
    const float length =
        (laser->end_offset - laser->start_offset) / 2.0f + laser->start_offset;
    CHECK(laser->beam.pos.x == 32.0f + (c * length + 100.0f));
    CHECK(laser->beam.pos.y == 16.0f + (s * length + 100.0f));
    CHECK(laser->beam.pos.z == 0.05f);
    const ANM_VM *const origin = &laser->origin;
    CHECK(origin->pos.x == 32.0f + (c * laser->start_offset + 100.0f));
    CHECK(origin->pos.y == 16.0f + (s * laser->start_offset + 100.0f));
    CHECK(origin->pos.z == 0.05f);
    CHECK(origin->color == COLOR_ARGB(0xff, 0x12, 0x34, 0x56));
    const float scale = 8.0f / 10.0f * ((16.0f - laser->start_offset) / 16.0f);
    CHECK(origin->scale_x == scale && origin->scale_y == scale);
    GfxRecorder_Stop();
    M_Teardown();
}

TEST(a_laser_hides_its_origin_past_16_or_while_starting_hidden)
{
    M_Setup("draw_origin");
    M_StartDraw();
    BULLET_SHOOTER shooter = M_LaserShooter();
    shooter.aim = BULLET_AIM_FAN;
    LASER *const laser = BulletPool_SpawnLaser(&shooter);
    laser->hide_origin_while_starting = true;
    M_DrawFrame();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 2);
    laser->state = LASER_FIRING;
    M_DrawFrame();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 3);
    laser->start_offset = 16.0f;
    M_DrawFrame();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 2);
    laser->speed = 0.0f;
    laser->origin.scale_x = 0.0f;
    M_DrawFrame();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 3);
    CHECK(laser->origin.scale_x == 8.0f / 10.0f);
    CHECK(laser->origin.scale_y == 8.0f / 10.0f);
    GfxRecorder_Stop();
    M_Teardown();
}

// Starts the next laser from 50, 60 along angle 0.5, 70 long, 10 wide,
// shown 3 wide, starting, unless ending, 7 frames into its state. Sets
// what the shooter does not give through the laser, as ECL does.
static const LASER *M_Laser(const uint16_t flags, const bool ending)
{
    BULLET_SHOOTER shooter = M_Shooter(0, 0.5f, 0.0f);
    shooter.pos = (VEC3) { 50.0f, 60.0f, 0.0f };
    shooter.flags = flags;
    shooter.laser.end_offset = 70.0f;
    shooter.laser.width = 10.0f;
    shooter.laser.start_frames = 100;
    shooter.laser.end_hit_frames = 5;
    LASER *const laser = BulletPool_SpawnLaser(&shooter);
    laser->shown_width = 3.0f;
    laser->timer.current = 7;
    if (ending) {
        laser->state = LASER_ENDING;
    }
    return laser;
}

static VEC3 M_LaserPoint(const float t)
{
    float s;
    float c;
    X87_SinCos(0.5f, &s, &c);
    return (VEC3) { c * t + 50.0f, s * t + 60.0f, 0.0f };
}

static void M_CheckEnded(const LASER *const laser)
{
    CHECK(laser->state == LASER_ENDING);
    CHECK_EQ_INT(laser->timer.current, 0);
    CHECK(laser->width == 3.0f);
    CHECK_EQ_INT(laser->end_hit_frames, 0);
}

TEST(clear_all_fades_the_bullets_and_ends_the_lasers_that_do_not_resist)
{
    for (int32_t kept = 0; kept < 2; kept++) {
        M_Setup("clear_all");
        const BULLET *const fading = M_FireFading();
        const BULLET *const flying = M_FireStill();
        const LASER *const plain = M_Laser(0, false);
        const LASER *const resisting = M_Laser(LASER_FLAG_RESIST_CLEAR, false);
        const LASER *const ending = M_Laser(0, true);
        if (kept != 0) {
            BulletPool_ClearAllAndKeptLasers();
        } else {
            BulletPool_ClearAll();
        }
        CHECK(flying->state == BULLET_FADING);
        CHECK(fading->state == BULLET_FADING);
        M_CheckEnded(plain);
        if (kept != 0) {
            M_CheckEnded(resisting);
        } else {
            CHECK(resisting->state == LASER_STARTING);
            CHECK_EQ_INT(resisting->end_hit_frames, 5);
        }
        CHECK_EQ_INT(ending->timer.current, 7);
        CHECK_EQ_INT(ending->end_hit_frames, 0);
        CHECK_EQ_INT(g_BulletPool->clear_frames, 10);
        CHECK_EQ_INT(fake_Item.spawn_count, 0);
        M_Teardown();
    }
}

TEST(clear_all_to_items_turns_bullets_and_lasers_into_clear_items)
{
    M_Setup("to_items");
    BulletPool_ClearToBossStars();
    const BULLET *const fading = M_FireFading();
    BULLET_SHOOTER shooter = M_Shooter(1, 0.0f, 0.0f);
    shooter.pos.x = 30.0f;
    const BULLET *const flying = M_Fire(&shooter);
    const LASER *const plain = M_Laser(0, false);
    const LASER *const resisting = M_Laser(LASER_FLAG_RESIST_CLEAR, false);
    M_Laser(0, true);
    const BULLET_DROPS drops = BulletPool_ClearAllToItems();
    CHECK(flying->state == BULLET_FREE);
    CHECK(flying->sprites.flying.script == nullptr);
    CHECK(fading->state == BULLET_FADING);
    M_CheckEnded(plain);
    CHECK(resisting->state == LASER_STARTING);
    CHECK_EQ_INT(drops.count, 4);
    CHECK(drops.drops[0].pos.x == 30.0f);
    for (int32_t i = 0; i < 3; i++) {
        CHECK(
            M_SameVec(drops.drops[1 + i].pos, M_LaserPoint(32.0f * (float)i)));
    }
    for (int32_t i = 0; i < 4; i++) {
        CHECK_EQ_INT(drops.drops[i].type, ITEM_BOSS_STAR);
    }
    CHECK_EQ_INT(g_BulletPool->clear_frames, 10);
    M_Teardown();
}

TEST(a_bullet_fired_in_the_clear_frames_fades_after_its_commands)
{
    M_Setup("clear_frames");
    BulletPool_ClearAll();
    BULLET_SHOOTER shooter = M_Shooter(1, 0.0f, 0.0f);
    shooter.flags = BULLET_FLAG_SPAWN_1;
    BulletPool_SetShooterCommand(
        &shooter, 0, (BULLET_COMMAND) { .flag = BULLET_FLAG_START_FAST });
    const BULLET *bullet = M_Fire(&shooter);
    CHECK(bullet->state == BULLET_FADING);
    CHECK_EQ_INT(bullet->running, BULLET_FLAG_START_FAST);
    shooter.flags |= BULLET_FLAG_RESIST_CLEAR;
    bullet = M_Fire(&shooter);
    CHECK(bullet->state == BULLET_SPAWNING_1);
    M_Frames(9);
    CHECK_EQ_INT(g_BulletPool->clear_frames, 1);
    M_Frame();
    CHECK_EQ_INT(g_BulletPool->clear_frames, 0);
    shooter.flags = 0;
    CHECK(M_Fire(&shooter)->state == BULLET_FLYING);
    M_Frame();
    CHECK_EQ_INT(g_BulletPool->clear_frames, 0);
    M_Teardown();
}

TEST(clear_all_with_bonus_scores_every_bullet_up_to_the_cap)
{
    M_Setup("bonus");
    M_FireFading();
    for (int32_t i = 0; i < 3; i++) {
        M_FireStill();
    }
    const LASER *const resisting = M_Laser(LASER_FLAG_RESIST_CLEAR, false);
    int32_t total;
    const BULLET_DROPS drops =
        BulletPool_ClearAllWithBonus(2050, false, &total);
    CHECK_EQ_INT(total, 8110);
    static const int32_t scores[] = { 2000, 2020, 2040, 2050 };
    CHECK_EQ_INT(fake_Ascii.popup_count, 4);
    for (int32_t i = 0; i < 4; i++) {
        CHECK_EQ_INT(fake_Ascii.popups[i].value, scores[i]);
        CHECK(
            fake_Ascii.popups[i].color
            == (i == 3 ? COLOR_ARGB(0xff, 0xff, 0xff, 0x00) : COLOR_WHITE));
        CHECK(g_BulletPool->bullets[i].state == BULLET_FADING);
    }
    CHECK_EQ_INT(drops.count, 4);
    M_CheckEnded(resisting);
    CHECK_EQ_INT(g_BulletPool->clear_frames, 10);
    M_Teardown();
}

TEST(clear_all_with_bonus_gives_the_first_bullet_2000_above_the_cap)
{
    M_Setup("bonus_cap");
    M_FireStill();
    M_FireStill();
    int32_t total;
    CHECK_EQ_INT(BulletPool_ClearAllWithBonus(1000, false, &total).count, 2);
    CHECK_EQ_INT(total, 3000);
    CHECK(fake_Ascii.popups[0].color == COLOR_ARGB(0xff, 0xff, 0xff, 0x00));
    CHECK_EQ_INT(BulletPool_ClearAllWithBonus(1000, false, &total).count, 2);
    CHECK_EQ_INT(total, 3000);
    M_Teardown();
}

TEST(clear_all_with_bonus_to_items_drops_items_at_and_along_each_laser)
{
    M_Setup("bonus_items");
    M_Laser(LASER_FLAG_RESIST_CLEAR, false);
    M_Laser(0, true);
    int32_t total;
    const BULLET_DROPS drops = BulletPool_ClearAllWithBonus(5000, true, &total);
    CHECK_EQ_INT(total, 0);
    CHECK_EQ_INT(drops.count, 4);
    CHECK(M_SameVec(drops.drops[0].pos, (VEC3) { 50.0f, 60.0f, 0.0f }));
    CHECK(M_SameVec(drops.drops[3].pos, M_LaserPoint(64.0f)));
    M_Teardown();
}

TEST(clear_circle_turns_the_bullets_within_it_into_stars)
{
    M_Setup("circle");
    BulletPool_ClearToBossStars();
    const BULLET *const fading = M_FireFading();
    BULLET_SHOOTER shooter = M_Shooter(1, 0.0f, 0.0f);
    shooter.pos.x = 103.0f;
    const BULLET *const near = M_Fire(&shooter);
    shooter.pos.x = 104.0f;
    const BULLET *const edge = M_Fire(&shooter);
    const VEC3 center = { 100.0f, 100.0f, 0.1f };
    const BULLET_DROPS drops = BulletPool_ClearCircleToItems(center, 3.5f);
    CHECK(near->state == BULLET_FREE);
    CHECK(near->sprites.flying.script == nullptr);
    CHECK(edge->state == BULLET_FLYING);
    CHECK(fading->state == BULLET_FADING);
    CHECK_EQ_INT(drops.count, 1);
    CHECK(drops.drops[0].pos.x == 103.0f);
    CHECK_EQ_INT(drops.drops[0].type, ITEM_STAR);
    M_Teardown();
}

TEST(stop_all_stops_every_bullet_in_color_0_and_keeps_its_behaviors)
{
    M_Setup("stop_all");
    BULLET_SHOOTER shooter = M_Shooter(1, 0.5f, 2.0f);
    shooter.color = 3;
    BulletPool_SetShooterCommand(
        &shooter, 0,
        (BULLET_COMMAND) {
            .args = { 0.0f, 0.25f },
            .frames = 10,
            .flag = BULLET_FLAG_CURVE,
        });
    const BULLET *const bullet = M_Fire(&shooter);
    CHECK_EQ_INT(bullet->sprites.flying.sprite, M_SPRITE_16 + 3);
    BulletPool_StopAll();
    CHECK(M_SameVec(bullet->velocity, (VEC3) {}));
    CHECK(bullet->speed == 0.0f);
    CHECK_EQ_INT(bullet->color, 0);
    CHECK_EQ_INT(bullet->sprites.flying.sprite, M_SPRITE_16);
    CHECK_EQ_INT(bullet->running, BULLET_FLAG_CURVE);
    M_Teardown();
}

TEST(the_setters_add_the_flag_and_a_bullet_starts_its_commands_over)
{
    M_Setup("setters");
    BULLET_SHOOTER shooter;
    BulletPool_ResetShooter(&shooter);
    CHECK_EQ_INT(shooter.bullet_sound, -1);
    CHECK_EQ_INT(shooter.type, 0);
    const BULLET_COMMAND command = {
        .args = { 1.0f, 2.0f },
        .frames = 3,
        .count = 4,
        .flag = BULLET_FLAG_TURN_TO,
        .concurrent = true,
    };
    shooter.flags = BULLET_FLAG_SOUND;
    BulletPool_SetShooterCommand(&shooter, 4, command);
    CHECK_EQ_INT(shooter.flags, BULLET_FLAG_SOUND | BULLET_FLAG_TURN_TO);
    CHECK(shooter.commands[4].args[1] == 2.0f);
    CHECK_EQ_INT(shooter.commands[4].count, 4);
    BULLET_SHOOTER still = M_Shooter(1, 0.0f, 0.0f);
    still.color = 2;
    BulletPool_SetShooterCommand(
        &still, 0,
        (BULLET_COMMAND) {
            .args = { 0.0f, -999.0f },
            .frames = 1,
            .flag = BULLET_FLAG_ACCELERATE,
        });
    const BULLET *const bullet = M_Fire(&still);
    M_Frames(2);
    CHECK_EQ_INT(bullet->running, 0);
    CHECK(bullet->next_command != 0);
    // BulletPool_Spin sets command 0 of the bullet.
    BulletPool_Spin(0);
    CHECK_EQ_INT(bullet->flags, BULLET_FLAG_ACCELERATE | BULLET_FLAG_CURVE);
    CHECK_EQ_INT(bullet->next_command, 0);
    M_Frame();
    CHECK_EQ_INT(bullet->running, BULLET_FLAG_CURVE);
    M_Teardown();
}
