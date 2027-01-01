#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th11/th11_anm_builder.h"
#include "tests/th11/th11_data.h"
#include "th11/anm.h"
#include "th11/bullet_pool.h"
#include "th11/chain.h"
#include "th11/game_time.h"
#include "th11/item_pool.h"
#include "th11/player/movement.h"
#include "th11/playfield.h"
#include "th11/random.h"
#include "th11/render.h"
#include "th11/session.h"
#include "th11/sound.h"

#include "core/base/memory.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"

#include <limits.h>
#include <math.h>
#include <string.h>

#define M_SCRIPT_COUNT 194
#define M_SPRITE_COUNT 400

static const TH11_DATA_FILE m_Version = { "th11_0100a.ver", "0100a" };

static const int32_t m_Scripts[BULLET_TYPE_COUNT] = {
    0,  34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 63,  64,  65,
    66, 67, 72, 95, 68, 69, 70, 71, 45, 33, 96, 46, 191, 193,
};

static const int32_t m_FirstSprites[BULLET_TYPE_COUNT] = {
    0,   32,  48,  64, 80,  96,  112, 128, 144, 160, 176, 192, 256, 264, 272,
    280, 288, 296, 0,  256, 264, 272, 280, 208, 16,  0,   64,  377, 385,
};

static const int32_t m_Layers[BULLET_TYPE_COUNT] = {
    5, 3, 3, 4, 4, 4, 3, 4, 4, 4, 4, 3, 1, 2, 2,
    2, 2, 0, 2, 2, 2, 1, 2, 3, 5, 2, 4, 3, 0,
};

static const float m_Hitboxes[BULLET_TYPE_COUNT] = {
    4, 6, 6,  4, 4,  4, 4, 4, 4, 0, 4, 6, 10, 8,  8,
    8, 8, 14, 6, 10, 8, 8, 8, 6, 4, 6, 4, 10, 14,
};

static const BULLET_FLAG m_Turns[] = {
    BULLET_FLAG_TURN,
    BULLET_FLAG_TURN_TO,
    BULLET_FLAG_TURN_AT_PLAYER,
};

static const float m_Speeds[] = {
    0.0f, 0.5f, 0.99f, 1.0f, 1.01f, 1.5f,
};

static ANM_BUILDER m_Builder;
static BULLET_INPUT m_Input;
static bool m_SpellActive;
static int32_t m_SpellId;
static VEC3 m_PlayerPos;
static int32_t m_Collision;
static int32_t m_Rectangles;
static int32_t m_Circles;
static VEC3 m_CheckedPos;
static VEC2 m_CheckedSize;
static char *m_Directory;
static bool m_EdgeSprite;
static bool m_SizedSprites;
static bool m_NoSprites;
static ANM_VM m_Primary;
static SHOT_TYPE m_Shot;
static PLAYER_MOVEMENT m_Movement;
static ITEM_PLAYER m_ItemPlayer;
// Keeps the items from being collected.
static const int32_t m_ItemMode = PLAYER_MODE_DYING;
static VEC3 m_Min;
static VEC3 m_Max;

static uint32_t M_FloatBits(const float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static void M_CheckFloat(const float value, const float expected)
{
    CHECK_EQ_INT(M_FloatBits(value), M_FloatBits(expected));
}

static int32_t M_Rectangle(const VEC3 pos, const VEC2 size)
{
    m_Rectangles++;
    m_CheckedPos = pos;
    m_CheckedSize = size;
    return m_Collision;
}

static int32_t M_Circle(const VEC3 pos, const float radius)
{
    m_Circles++;
    m_CheckedPos = pos;
    m_CheckedSize.x = radius;
    return m_Collision;
}

static void M_WriteAnm(const char *const path, const int32_t scripts)
{
    AnmBuilder_Init(&m_Builder);
    for (int32_t chunk = 0; chunk < 2; chunk++) {
        ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&m_Builder, 512, 16, "@");
        for (int32_t i = chunk * 200; i < (chunk + 1) * 200; i++) {
            float width = 8.0f;
            if (m_EdgeSprite && i == 0) {
                width = 0x1.00001p+3f;
            } else if (m_SizedSprites) {
                // Types 1 to 3 keep their width in every color.
                if (i >= 32 && i < 48) {
                    width = 16;
                } else if (i >= 48 && i < 64) {
                    width = 32;
                } else if (i >= 64 && i < 80) {
                    width = 64;
                } else if (i == 80) {
                    width = 65;
                }
            }
            AnmBuilder_AddSprite(anm, i, (float)i, 0, width, 8);
        }
        for (int32_t i = chunk * 100; i < scripts && i < (chunk + 1) * 100;
             i++) {
            const int32_t script = AnmBuilder_BeginScript(anm, i);
            const uint32_t sprite = 0;
            const uint32_t alpha = 255;
            if (!m_NoSprites) {
                AnmBuilder_Instr(anm, script, 3, 0, 0, &sprite, 1);
            }
            AnmBuilder_Instr(anm, script, 51, 0, 0, &alpha, 1);
            AnmBuilder_Instr(anm, script, 63, 0, 0, nullptr, 0);
            const uint32_t cancel = 1;
            AnmBuilder_Instr(anm, script, 64, 0, 0, &cancel, 1);
            AnmBuilder_Instr(anm, script, 1, 4, 0, nullptr, 0);
            const uint32_t fly = 2;
            AnmBuilder_Instr(anm, script, 64, 0, 0, &fly, 1);
            if (!m_NoSprites) {
                AnmBuilder_Instr(anm, script, 3, 0, 0, &sprite, 1);
            }
            AnmBuilder_Instr(anm, script, 63, 0, 0, nullptr, 0);
            for (uint32_t interrupt = 7; interrupt <= 9; interrupt++) {
                AnmBuilder_Instr(anm, script, 64, 0, 0, &interrupt, 1);
                const uint32_t clear[] = {
                    10000,
                    0,
                };
                const uint32_t ready[] = {
                    10000,
                    1,
                };
                AnmBuilder_Instr(anm, script, 6, 0, 1, clear, 2);
                AnmBuilder_Instr(anm, script, 6, 2, 1, ready, 2);
                AnmBuilder_Instr(anm, script, 63, 2, 0, nullptr, 0);
            }
            AnmBuilder_End(anm, script);
        }
    }
    AnmBuilder_WriteFile(&m_Builder, m_Directory, path);
}

static void M_Init(void)
{
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    Render_Reset();
    Render_Select(RENDER_STAGE_PLAY_AREA);
    GameTime_Resume();
    Session_Reset();
    Sound_Reset();
    Random_Seed(123);
    Random_SeedEffects(456);
    memset(&m_Input, 0, sizeof(m_Input));
    memset(&m_PlayerPos, 0, sizeof(m_PlayerPos));
    m_PlayerPos.y = 400;
    m_SpellActive = false;
    m_SpellId = 0;
    m_Input.spell_active = &m_SpellActive;
    m_Input.spell_id = &m_SpellId;
    m_Input.player_pos = &m_PlayerPos;
    m_Input.check_rectangle = M_Rectangle;
    m_Input.check_circle = M_Circle;
    m_Collision = 0;
    m_Rectangles = 0;
    m_Circles = 0;
    memset(&m_Primary, 0, sizeof(m_Primary));
    memset(&m_Shot, 0, sizeof(m_Shot));
    memset(&m_Movement, 0, sizeof(m_Movement));
    memset(&m_ItemPlayer, 0, sizeof(m_ItemPlayer));
}

static void M_Begin(void)
{
    m_Directory = TestDir_Prepare("bullet-pool");
    Th11Data_WriteArchive(m_Directory, &m_Version, 1);
    m_EdgeSprite = false;
    m_SizedSprites = false;
    m_NoSprites = false;
    M_WriteAnm("bullet.anm", M_SCRIPT_COUNT);
    M_WriteAnm("missing.anm", 193);
    m_EdgeSprite = true;
    M_WriteAnm("edge.anm", M_SCRIPT_COUNT);
    m_EdgeSprite = false;
    m_SizedSprites = true;
    M_WriteAnm("sizes.anm", M_SCRIPT_COUNT);
    m_SizedSprites = false;
    m_NoSprites = true;
    M_WriteAnm("no-sprites.anm", M_SCRIPT_COUNT);
    m_NoSprites = false;
    GfxRecorder_Start();
    CHECK(Result_Log(Th11Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    M_Init();
    CHECK(Result_Log(BulletPool_Register(&m_Input), LOG_LEVEL_ERROR));
    BulletPool_SetEnabled(true);
}

static void M_End(void)
{
    BulletPool_Remove();
    ItemPool_Remove();
    Player_DestroyMovement(&m_Movement);
    Anm_InitVm(&m_Primary);
    Chain_Shutdown();
    Render_Shutdown();
    Anm_Shutdown();
    Th11Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
    m_Directory = nullptr;
}

static void M_Run(const int32_t frames)
{
    for (int32_t i = 0; i < frames; i++) {
        CHECK_EQ_INT(Chain_RunCalc(), CHAIN_RUN_CONTINUE);
    }
}

static void M_Draw(void)
{
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
}

static BULLET_SHOOTER M_Shooter(void)
{
    BULLET_SHOOTER shooter = {};
    BulletPool_ResetShooter(&shooter);
    shooter.pos.y = 100;
    shooter.aim = BULLET_AIM_FAN;
    shooter.flags = 0;
    shooter.bullet_sound = -1;
    return shooter;
}

static const BULLET *M_Bullet(const int32_t index)
{
    return &g_BulletPool->bullets[index];
}

static void M_Command(
    BULLET_SHOOTER *const shooter, const int32_t index, const BULLET_FLAG flag,
    const float first, const float second, const int32_t frames,
    const int32_t count, const bool concurrent)
{
    shooter->commands[index] = (BULLET_COMMAND) {
        .args = { first, second },
        .frames = frames,
        .count = count,
        .concurrent = concurrent,
        .flag = flag,
    };
}

static void M_Items(void)
{
    m_Shot.power_levels = 4;
    m_Shot.power_unit = 20;
    m_Shot.speed = 4.5f;
    m_Shot.speed_diagonal = 3.125f;
    m_Shot.speed_focused = 2.0f;
    m_Shot.speed_diagonal_focused = 1.375f;
    Anm_StartScript(&m_Primary, BULLET_ANM_SLOT, 0);
    CHECK(Result_Log(
        Player_CreateMovement(&m_Movement, &m_Shot, &m_Primary),
        LOG_LEVEL_ERROR));
    memset(&m_Min, 0, sizeof(m_Min));
    m_Min.x = -4;
    m_Min.y = 396;
    memset(&m_Max, 0, sizeof(m_Max));
    m_Max.x = 4;
    m_Max.y = 404;
    m_ItemPlayer.collect_min = &m_Min;
    m_ItemPlayer.collect_max = &m_Max;
    m_ItemPlayer.attract_min = &m_Min;
    m_ItemPlayer.attract_max = &m_Max;
    m_ItemPlayer.focused_min = &m_Min;
    m_ItemPlayer.focused_max = &m_Max;
    m_ItemPlayer.mode = &m_ItemMode;
    CHECK(Result_Log(
        ItemPool_Register(&m_Movement, &m_ItemPlayer), LOG_LEVEL_ERROR));
}

TEST(shooter_reset_keeps_its_flags_without_synthesizing_commands)
{
    BULLET_SHOOTER shooter;
    memset(&shooter, 0xaa, sizeof(shooter));
    BulletPool_ResetShooter(&shooter);
    CHECK_EQ_INT(shooter.columns, 1);
    CHECK_EQ_INT(shooter.rows, 1);
    CHECK_EQ_INT(shooter.flags, 0x83);
    CHECK_EQ_INT(shooter.sound, 7);
    CHECK_EQ_INT(shooter.bullet_sound, 24);
    M_CheckFloat(shooter.speed1, 2);
    for (int32_t i = 0; i < BULLET_COMMAND_COUNT; i++) {
        CHECK_EQ_INT(shooter.commands[i].flag, 0);
    }
}

TEST(registration_rejects_missing_collision_owners_and_scripts)
{
    M_Begin();
    BulletPool_Remove();
    CHECK(!IS_OK(BulletPool_Register(nullptr)));
    BULLET_INPUT input = m_Input;
    input.player_pos = nullptr;
    CHECK(!IS_OK(BulletPool_Register(&input)));
    input = m_Input;
    input.check_circle = nullptr;
    CHECK(!IS_OK(BulletPool_Register(&input)));
    input = m_Input;
    input.check_rectangle = nullptr;
    CHECK(!IS_OK(BulletPool_Register(&input)));
    input = m_Input;
    input.spell_active = nullptr;
    CHECK(!Result_Ignore(BulletPool_Register(&input)));
    input = m_Input;
    input.spell_id = nullptr;
    CHECK(!Result_Ignore(BulletPool_Register(&input)));
    CHECK(
        Result_Log(Anm_Load(BULLET_ANM_SLOT, "missing.anm"), LOG_LEVEL_ERROR));
    CHECK(!IS_OK(BulletPool_Register(&m_Input)));
    CHECK_EQ_INT(Chain_RunCalc(), CHAIN_RUN_QUIT);
    M_End();
}

TEST(registers_disabled_replaces_registration_and_keeps_shared_file)
{
    M_Begin();
    CHECK(Result_Log(BulletPool_Register(&m_Input), LOG_LEVEL_ERROR));
    BULLET_SHOOTER shooter = M_Shooter();
    BulletPool_FirePattern(&shooter);
    M_Run(1);
    M_CheckFloat(M_Bullet(0)->pos.x, 0);
    BulletPool_SetEnabled(true);
    M_Run(1);
    M_CheckFloat(M_Bullet(0)->pos.x, 2);
    BulletPool_Remove();
    BulletPool_Remove();
    CHECK(Anm_GetFile(BULLET_ANM_SLOT) != nullptr);
    CHECK_EQ_INT(Chain_RunCalc(), CHAIN_RUN_QUIT);
    M_End();
}

TEST(compiled_types_select_scripts_hitboxes_layers_and_color_sprite_tables)
{
    M_Begin();
    for (int32_t type = 0; type < BULLET_TYPE_COUNT; type++) {
        BULLET_SHOOTER shooter = M_Shooter();
        shooter.type = (int16_t)type;
        shooter.color = 0;
        BulletPool_FirePattern(&shooter);
        const BULLET *const bullet = M_Bullet(type);
        CHECK_EQ_INT(bullet->sprite.script_index, m_Scripts[type]);
        CHECK_EQ_INT(bullet->sprite.sprite, m_FirstSprites[type]);
        CHECK_EQ_INT(bullet->layer, m_Layers[type]);
        M_CheckFloat(bullet->hitbox_size.x, m_Hitboxes[type]);
        CHECK_EQ_INT(bullet->circle_hitbox, type == 17 || type == 28);
    }
    M_Run(1);
    CHECK_EQ_INT(g_BulletPool->count, 29);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 29);
    M_End();
}

TEST(color_remapping_uses_three_entries_per_color_and_all_cancel_kinds)
{
    M_Begin();
    BULLET_SHOOTER shooter = M_Shooter();
    shooter.color = 7;
    BulletPool_FirePattern(&shooter);
    CHECK_EQ_INT(M_Bullet(0)->sprite.sprite, 7);
    CHECK_EQ_INT(M_Bullet(0)->cancel_script, 16);
    shooter.type = 12;
    BulletPool_FirePattern(&shooter);
    CHECK_EQ_INT(M_Bullet(1)->sprite.sprite, 263);
    CHECK_EQ_INT(M_Bullet(1)->cancel_script, 32);
    shooter.type = 17;
    shooter.color = 0;
    BulletPool_FirePattern(&shooter);
    CHECK_EQ_INT(M_Bullet(2)->cancel_script, -1);
    shooter.type = 18;
    BulletPool_FirePattern(&shooter);
    CHECK_EQ_INT(M_Bullet(3)->cancel_script, 14);
    shooter.type = 25;
    BulletPool_FirePattern(&shooter);
    CHECK_EQ_INT(M_Bullet(4)->cancel_script, 4);
    M_End();
}

TEST(rows_divide_speed_drop_by_rows_and_fans_alternate_sides)
{
    M_Begin();
    BULLET_SHOOTER shooter = M_Shooter();
    shooter.rows = 2;
    shooter.columns = 3;
    shooter.speed1 = 6;
    shooter.speed2 = 2;
    shooter.angle2 = 0.25f;
    BulletPool_FirePattern(&shooter);
    M_CheckFloat(M_Bullet(0)->angle, 0);
    M_CheckFloat(M_Bullet(1)->angle, -0.25f);
    M_CheckFloat(M_Bullet(2)->angle, 0.25f);
    M_CheckFloat(M_Bullet(3)->speed, 4);
    M_CheckFloat(M_Bullet(5)->speed, 4);
    shooter.columns = 2;
    shooter.rows = 1;
    BulletPool_FirePattern(&shooter);
    M_CheckFloat(M_Bullet(6)->angle, 0.125f);
    M_CheckFloat(M_Bullet(7)->angle, -0.125f);
    M_End();
}

TEST(firing_adds_positive_zero_to_the_stored_angle_but_preserves_velocity_sign)
{
    M_Begin();
    BULLET_SHOOTER shooter = M_Shooter();
    shooter.columns = 3;
    shooter.angle1 = -0.0f;
    shooter.angle2 = 0.0f;
    BulletPool_FirePattern(&shooter);
    M_CheckFloat(M_Bullet(1)->angle, 0.0f);
    M_CheckFloat(M_Bullet(1)->velocity.y, -0.0f);
    M_End();
}

TEST(rings_and_offsets_round_each_step_to_float)
{
    M_Begin();
    for (int32_t aim = 2; aim <= 5; aim++) {
        BULLET_SHOOTER shooter = M_Shooter();
        shooter.columns = 3;
        shooter.aim = (BULLET_AIM)aim;
        shooter.angle1 = 0.125f;
        BulletPool_FirePattern(&shooter);
        const float initial = (aim & 1) == 0 ? MATH_HALF_PI : 0;
        const float half = aim >= 4 ? MATH_PI / 3 + initial : initial;
        const float ring = MATH_TWO_PI / 3 + half;
        M_CheckFloat(
            M_Bullet((aim - 2) * 3 + 1)->angle,
            Angle_AddNormalizeWide(shooter.angle1 + ring, 0));
    }
    M_End();
}

TEST(ring_column_angle_matches_retail_rounding)
{
    // A 16-column ring aimed at the player in stage 5 of normal_reimu_b.
    // Its 12th bullet takes the angle the retail trace shows.
    M_Begin();
    BULLET_SHOOTER shooter = M_Shooter();
    shooter.pos = (VEC3) { -0x1.dfc29p+6f, 0x1.82c29p+7f, 0 };
    m_PlayerPos.x = -137.921875f;
    m_PlayerPos.y = 184.21875f;
    shooter.columns = 16;
    shooter.aim = BULLET_AIM_RING_AT_PLAYER;
    BulletPool_FirePattern(&shooter);
    M_CheckFloat(M_Bullet(11)->angle, 0x1.a6382p+0f);
    M_End();
}

TEST(random_modes_advance_gameplay_rng_for_angle_then_speed)
{
    M_Begin();
    for (int32_t aim = 6; aim <= 8; aim++) {
        BULLET_SHOOTER shooter = M_Shooter();
        shooter.aim = (BULLET_AIM)aim;
        shooter.angle1 = 1;
        shooter.angle2 = -1;
        shooter.speed1 = 8;
        shooter.speed2 = 2;
        RANDOM_STATE expected;
        RandomState_Seed(&expected, 123);
        Random_Seed(123);
        const float first = (float)((float)RandomState_U32(&expected)
                                    * 2.3283064365386962890625e-10);
        float angle = 1;
        float speed = 8;
        if (aim == 6 || aim == 8) {
            angle = -1 + first * 2;
        }
        if (aim == 7) {
            speed = 2 + first * 6;
        }
        if (aim == 8) {
            const float second = (float)((float)RandomState_U32(&expected)
                                         * 2.3283064365386962890625e-10);
            speed = 2 + second * 6;
        }
        BulletPool_FirePattern(&shooter);
        M_CheckFloat(M_Bullet(aim - 6)->angle, angle);
        M_CheckFloat(M_Bullet(aim - 6)->speed, speed);
        CHECK_EQ_INT(g_Random->generated, expected.generated);
        CHECK_EQ_INT(g_EffectRandom->generated, 0);
    }
    M_End();
}

TEST(radial_conversion_squares_the_edge_in_float)
{
    // The edge squared rounds down in float, so a bullet that is inside
    // in double counts as outside.
    M_Begin();
    const float dx = 0x1.0f3334p+5f;
    BULLET_SHOOTER shooter = M_Shooter();
    shooter.pos = (VEC3) { dx, 100.0f, 0.0f };
    shooter.color = 6;
    BulletPool_FirePattern(&shooter);
    CHECK_EQ_INT(M_Bullet(0)->state, BULLET_FLYING);
    M_CheckFloat(M_Bullet(0)->pos.x, dx);
    BulletPool_ConvertRadial((VEC3) { 0.0f, 100.0f, 0.0f }, 0x1.07999ap+6f);
    CHECK(!M_Bullet(0)->converted);
    BulletPool_ConvertRadial((VEC3) { 0.0f, 100.0f, 0.0f }, 0x1.07999cp+6f);
    CHECK(M_Bullet(0)->converted);
    M_End();
}

TEST(spawn_offset_and_squared_player_cutoff_leave_cursor_on_rejection)
{
    M_Begin();
    BULLET_SHOOTER shooter = M_Shooter();
    shooter.pos = m_PlayerPos;
    shooter.spawn_distance = 3;
    BulletPool_SetSpawnDistanceSquared(10);
    BulletPool_FirePattern(&shooter);
    CHECK_EQ_INT(M_Bullet(0)->state, BULLET_FREE);
    CHECK(g_BulletPool->next_free == M_Bullet(0));
    M_CheckFloat(M_Bullet(0)->pos.x, 3);
    BulletPool_SetSpawnDistanceSquared(9);
    BulletPool_FirePattern(&shooter);
    CHECK_EQ_INT(M_Bullet(0)->state, BULLET_FLYING);
    M_CheckFloat(M_Bullet(0)->pos.z, 0.1f);
    M_End();
}

TEST(full_pool_stops_emission_but_still_posts_sound_and_wraps_cursor)
{
    M_Begin();
    BULLET_SHOOTER shooter = M_Shooter();
    shooter.columns = BULLET_COUNT;
    shooter.speed1 = 0;
    BulletPool_FirePattern(&shooter);
    CHECK(g_BulletPool->next_free == M_Bullet(0));
    M_Run(1);
    CHECK_EQ_INT(g_BulletPool->count, BULLET_COUNT);
    shooter.columns = 1;
    shooter.flags = BULLET_FLAG_SOUND;
    shooter.sound = 7;
    BulletPool_FirePattern(&shooter);
    CHECK_EQ_INT(g_SoundEvents->queue[0], 7);
    CHECK_EQ_INT(g_BulletPool->count, BULLET_COUNT);
    M_End();
}

TEST(spawn_command_zero_selects_half_speed_then_falls_through_to_active)
{
    M_Begin();
    BULLET_SHOOTER shooter = M_Shooter();
    M_Command(&shooter, 0, BULLET_FLAG_SPAWN, 0, 0, 0, 0, false);
    shooter.first_command = 1;
    BulletPool_FirePattern(&shooter);
    CHECK_EQ_INT(M_Bullet(0)->state, BULLET_SPAWNING);
    M_CheckFloat(M_Bullet(0)->pos.x, -8);
    M_Run(1);
    M_CheckFloat(M_Bullet(0)->pos.x, -7);
    CHECK_EQ_INT(M_Bullet(0)->sprite.int_vars[0], 0);
    M_Run(1);
    M_CheckFloat(M_Bullet(0)->pos.x, -6);
    CHECK_EQ_INT(M_Bullet(0)->sprite.int_vars[0], 1);
    M_Run(1);
    CHECK_EQ_INT(M_Bullet(0)->state, BULLET_FLYING);
    M_CheckFloat(M_Bullet(0)->pos.x, -3);
    M_End();
}

TEST(boost_wait_and_nonconcurrent_commands_follow_frame_boundaries)
{
    M_Begin();
    BULLET_SHOOTER shooter = M_Shooter();
    M_Command(&shooter, 0, BULLET_FLAG_START_FAST, 0, 0, 0, 0, false);
    M_Command(&shooter, 1, BULLET_FLAG_COUNTDOWN, 0, 0, 10, 0, false);
    BulletPool_FirePattern(&shooter);
    M_Run(1);
    M_CheckFloat(M_Bullet(0)->velocity.x, 7);
    CHECK_EQ_INT(M_Bullet(0)->next_command, 1);
    M_Run(17);
    CHECK_EQ_INT(M_Bullet(0)->running, 0);
    M_Run(1);
    CHECK_EQ_INT(M_Bullet(0)->countdown, 9);
    M_End();
}

TEST(accelerate_curve_and_wait_apply_together_then_stop_after_the_wait)
{
    M_Begin();
    BULLET_SHOOTER shooter = M_Shooter();
    M_Command(&shooter, 0, BULLET_FLAG_ACCELERATE, 1, 0, 2, 0, false);
    M_Command(&shooter, 1, BULLET_FLAG_CURVE, 2, 0.25f, 2, 0, true);
    M_Command(&shooter, 2, BULLET_FLAG_WAIT, 0, 0, 2, 0, true);
    BulletPool_FirePattern(&shooter);
    M_Run(1);
    M_CheckFloat(M_Bullet(0)->speed, 5);
    M_CheckFloat(M_Bullet(0)->angle, 0.25f);
    M_CheckFloat(M_Bullet(0)->velocity.x, (float)(cos((double)0.25f) * 5));
    CHECK_EQ_INT(M_Bullet(0)->wait.timer.current, 1);
    M_Run(2);
    CHECK_EQ_INT(M_Bullet(0)->running, 0);
    M_End();
}

TEST(repeated_relative_absolute_and_aim_turns_share_timer_and_count)
{
    M_Begin();
    for (int32_t i = 0; i < 3; i++) {
        BULLET_SHOOTER shooter = M_Shooter();
        shooter.angle1 = 0.5f;
        M_Command(&shooter, 0, m_Turns[i], 0.25f, -999, 1, 1, false);
        BulletPool_FirePattern(&shooter);
    }
    M_Run(1);
    for (int32_t i = 0; i < 3; i++) {
        CHECK_EQ_INT(M_Bullet(i)->turn.timer.current, 1);
    }
    const VEC3 from = M_Bullet(2)->pos;
    const float aim = X87_Atan2(m_PlayerPos.y - from.y, m_PlayerPos.x - from.x);
    M_Run(1);
    M_CheckFloat(M_Bullet(0)->angle, 0.75f);
    M_CheckFloat(M_Bullet(1)->angle, 0.25f);
    M_CheckFloat(M_Bullet(2)->angle, Angle_AddNormalizeWide(aim, 0.25f));
    for (int32_t i = 0; i < 3; i++) {
        CHECK_EQ_INT(M_Bullet(i)->running, 0);
        CHECK_EQ_INT(M_Bullet(i)->turn.count, 1);
    }
    M_End();
}

TEST(masked_bounce_checks_top_bottom_right_left_and_counts_corner_once)
{
    M_Begin();
    BULLET_SHOOTER shooter = M_Shooter();
    shooter.pos = (VEC3) {
        193,
        -1,
        0,
    };
    shooter.speed1 = 0;
    M_Command(&shooter, 0, BULLET_FLAG_BOUNCE, 0, 0, 1, 9, false);
    BulletPool_FirePattern(&shooter);
    M_Run(1);
    M_CheckFloat(M_Bullet(0)->pos.x, 191);
    M_CheckFloat(M_Bullet(0)->pos.y, 1);
    CHECK_EQ_INT(M_Bullet(0)->bounce.count, 1);
    CHECK_EQ_INT(M_Bullet(0)->running, 0);
    shooter.pos = (VEC3) {
        -193,
        449,
        0,
    };
    M_Command(&shooter, 0, BULLET_FLAG_BOUNCE, 0, 0, 1, 6, false);
    BulletPool_FirePattern(&shooter);
    M_Run(1);
    M_CheckFloat(M_Bullet(1)->pos.x, -191);
    M_CheckFloat(M_Bullet(1)->pos.y, 447);
    M_End();
}

TEST(unselected_bounce_side_still_replaces_speed_without_count_or_sound)
{
    M_Begin();
    BULLET_SHOOTER shooter = M_Shooter();
    shooter.pos.y = -1;
    M_Command(&shooter, 0, BULLET_FLAG_BOUNCE, 3, 0, 2, 8, false);
    BulletPool_FirePattern(&shooter);
    M_Run(1);
    M_CheckFloat(M_Bullet(0)->speed, 3);
    CHECK_EQ_INT(M_Bullet(0)->bounce.count, 0);
    CHECK_EQ_INT(g_SoundEvents->queue[0], -1);
    M_End();
}

TEST(wrap_uses_sprite_extent_and_scaled_remaining_count)
{
    M_Begin();
    BULLET_SHOOTER shooter = M_Shooter();
    shooter.pos.x = 197;
    shooter.speed1 = 0;
    M_Command(&shooter, 0, BULLET_FLAG_WRAP_X, 0, 0, 1, 0, false);
    BulletPool_FirePattern(&shooter);
    GameTime_SlowDown(0.5f);
    M_Run(1);
    M_CheckFloat(M_Bullet(0)->pos.x, -195);
    M_CheckFloat(M_Bullet(0)->wrap.x.elapsed, 0.5f);
    CHECK_EQ_INT(M_Bullet(0)->running, 0);
    shooter.pos = (VEC3) {
        0,
        453,
        0,
    };
    M_Command(&shooter, 0, BULLET_FLAG_WRAP_Y, 0, 0, 2, 0, false);
    BulletPool_FirePattern(&shooter);
    M_Run(1);
    M_CheckFloat(M_Bullet(1)->pos.y, -3);
    M_CheckFloat(M_Bullet(1)->wrap.y.elapsed, 1.5f);
    M_End();
}

TEST(wrap_expiry_is_checked_only_outside_the_playfield)
{
    M_Begin();
    BULLET_SHOOTER shooter = M_Shooter();
    shooter.speed1 = 0;
    M_Command(&shooter, 0, BULLET_FLAG_WRAP_X, 0, 0, 0, 0, false);
    BulletPool_FirePattern(&shooter);
    M_Run(1);
    CHECK_EQ_INT(M_Bullet(0)->running, BULLET_FLAG_WRAP_X);
    shooter.pos.y = -5;
    BulletPool_FirePattern(&shooter);
    M_Run(1);
    CHECK_EQ_INT(M_Bullet(1)->running, 0);
    M_CheckFloat(M_Bullet(1)->pos.x, 0);
    M_End();
}

TEST(homing_takes_signed_shortest_turn_across_pi)
{
    M_Begin();
    memset(&m_PlayerPos, 0, sizeof(m_PlayerPos));
    m_PlayerPos.x = -100;
    m_PlayerPos.y = 99;
    BULLET_SHOOTER shooter = M_Shooter();
    shooter.angle1 = 3.0f;
    shooter.speed1 = 0;
    M_Command(&shooter, 0, BULLET_FLAG_HOME, 0.5f, 0, 1, 0, false);
    BulletPool_FirePattern(&shooter);
    M_Run(1);
    CHECK(M_Bullet(0)->angle > 3.0f || M_Bullet(0)->angle < -3.0f);
    M_Run(1);
    CHECK_EQ_INT(M_Bullet(0)->running, 0);
    M_End();
}

TEST(tween_moves_by_velocity_then_restores_speed_after_target_snap)
{
    M_Begin();
    BULLET_SHOOTER shooter = M_Shooter();
    M_Command(&shooter, 0, BULLET_FLAG_MOVE, 8, 100, 2, 0, false);
    BulletPool_FirePattern(&shooter);
    M_Run(1);
    M_CheckFloat(M_Bullet(0)->pos.x, 4);
    M_Run(1);
    M_CheckFloat(M_Bullet(0)->pos.x, 8);
    M_Run(1);
    M_CheckFloat(M_Bullet(0)->pos.x, 10);
    M_CheckFloat(M_Bullet(0)->speed, 2);
    CHECK_EQ_INT(M_Bullet(0)->running, 0);
    M_End();
}

TEST(relative_tween_and_all_easing_modes_use_the_interpolator)
{
    M_Begin();
    for (int32_t mode = 0; mode <= 17; mode++) {
        BULLET_SHOOTER shooter = M_Shooter();
        shooter.speed1 = 0;
        M_Command(&shooter, 0, BULLET_FLAG_MOVE, 8, 4, 3, 0x100 | mode, false);
        BulletPool_FirePattern(&shooter);
    }
    M_Run(1);
    for (int32_t mode = 0; mode <= 17; mode++) {
        CHECK_EQ_INT(M_Bullet(mode)->move.interp.mode, mode);
        CHECK(isfinite(M_Bullet(mode)->pos.x));
        M_CheckFloat(M_Bullet(mode)->move.goal.y, 104);
    }
    M_Run(3);
    for (int32_t mode = 0; mode <= 17; mode++) {
        CHECK_EQ_INT(M_Bullet(mode)->running, 0);
        M_CheckFloat(M_Bullet(mode)->pos.x, 8);
    }
    M_End();
}

TEST(drift_resets_its_timer_and_expiry_clears_the_other_bits)
{
    M_Begin();
    BULLET_SHOOTER shooter = M_Shooter();
    shooter.speed1 = 0;
    M_Command(&shooter, 0, BULLET_FLAG_DRIFT, 0, 3, 1, 0, false);
    BulletPool_FirePattern(&shooter);
    M_Run(3);
    M_CheckFloat(M_Bullet(0)->pos.x, 9);
    CHECK_EQ_INT(M_Bullet(0)->drift.timer.current, 0);
    CHECK_EQ_INT(M_Bullet(0)->running, BULLET_FLAG_DRIFT);
    M_Command(&shooter, 0, BULLET_FLAG_CURVE, 1, 1, 3, 0, false);
    M_Command(&shooter, 1, BULLET_FLAG_DRIFT, 0, 3, 0, 0, true);
    BulletPool_FirePattern(&shooter);
    M_Run(1);
    CHECK_EQ_INT(M_Bullet(1)->running, BULLET_FLAG_DRIFT);
    M_End();
}

TEST(instant_velocity_sentinels_blend_store_and_jump_execute_immediately)
{
    M_Begin();
    BULLET_SHOOTER shooter = M_Shooter();
    M_Command(&shooter, 0, BULLET_FLAG_STORE, 0, 0, 123, 0, false);
    M_Command(&shooter, 1, BULLET_FLAG_JUMP, 0, 0, 3, 0, false);
    M_Command(&shooter, 2, BULLET_FLAG_CANCEL, 0, 0, 0, 0, false);
    M_Command(&shooter, 3, BULLET_FLAG_NOP, 0, 0, 0, 0, false);
    M_Command(&shooter, 4, BULLET_FLAG_SET_VELOCITY, 999, 3, 0, 0, false);
    M_Command(&shooter, 5, BULLET_FLAG_BLEND, 0, 0, 1, 0, false);
    BulletPool_FirePattern(&shooter);
    M_CheckFloat(M_Bullet(0)->angle, MATH_HALF_PI);
    M_CheckFloat(M_Bullet(0)->speed, 3);
    CHECK_EQ_INT(M_Bullet(0)->command_value, 123);
    CHECK_EQ_INT(M_Bullet(0)->sprite.blend_mode, ANM_BLEND_ADD);
    CHECK_EQ_INT(M_Bullet(0)->next_command, 6);
    CHECK_EQ_INT(M_Bullet(0)->state, BULLET_FLYING);
    M_End();
}

TEST(appearance_changes_reset_vm_hitbox_and_cancel_but_keep_draw_layer)
{
    M_Begin();
    BULLET_SHOOTER shooter = M_Shooter();
    M_Command(&shooter, 0, BULLET_FLAG_CHANGE_TYPE, 0, 0, 17, 0, false);
    BulletPool_FirePattern(&shooter);
    CHECK_EQ_INT(M_Bullet(0)->type, 17);
    CHECK_EQ_INT(M_Bullet(0)->layer, 5);
    CHECK(M_Bullet(0)->circle_hitbox);
    CHECK_EQ_INT(M_Bullet(0)->sprite.script_index, 72);
    CHECK_EQ_INT(M_Bullet(0)->cancel_script, -1);
    M_Command(&shooter, 0, BULLET_FLAG_CHANGE_TYPE_FLY, 0, 0, 12, 3, false);
    BulletPool_FirePattern(&shooter);
    CHECK_EQ_INT(M_Bullet(1)->sprite.script_index, 63);
    CHECK_EQ_INT(M_Bullet(1)->sprite.sprite, 259);
    CHECK_EQ_INT(M_Bullet(1)->cancel_script, 14);
    M_CheckFloat(M_Bullet(1)->hitbox_size.x, 10);
    M_End();
}

TEST(two_record_refire_decodes_type_aim_color_speeds_and_commands)
{
    M_Begin();
    BULLET_SHOOTER shooter = M_Shooter();
    const int32_t packed = 1 << 24 | 12 << 16 | 3 << 8 | 3;
    M_Command(&shooter, 0, BULLET_FLAG_FIRE, 4, 2, packed, 2, false);
    M_Command(&shooter, 1, 0, 0.25f, 0.5f, 1, 0, false);
    M_Command(&shooter, 2, BULLET_FLAG_STORE, 0, 0, 99, 0, false);
    M_Command(&shooter, 3, BULLET_FLAG_COUNTDOWN, 0, 0, 12, 0, false);
    BulletPool_FirePattern(&shooter);
    // Nested emission scans past the occupied parent without advancing it
    // first.
    CHECK_EQ_INT(M_Bullet(1)->type, 12);
    CHECK_EQ_INT(M_Bullet(2)->type, 12);
    CHECK_EQ_INT(M_Bullet(1)->color, 3);
    M_CheckFloat(M_Bullet(1)->speed, 4);
    CHECK_EQ_INT(M_Bullet(1)->countdown, 12);
    CHECK_EQ_INT(M_Bullet(0)->command_value, 99);
    CHECK(g_BulletPool->next_free == M_Bullet(1));
    M_End();
}

TEST(detached_refire_skips_one_following_command_and_cancels_parent)
{
    M_Begin();
    BULLET_SHOOTER shooter = M_Shooter();
    M_Command(
        &shooter, 0, BULLET_FLAG_FIRE, 2, 2,
        (int32_t)(0x80000000u | 1 << 24 | 3), 1, false);
    M_Command(&shooter, 1, 0, 0, 0, 1, 0, false);
    M_Command(&shooter, 2, BULLET_FLAG_STORE, 0, 0, 123, 0, false);
    BulletPool_FirePattern(&shooter);
    CHECK_EQ_INT(M_Bullet(0)->state, BULLET_CANCELLED);
    CHECK_EQ_INT(M_Bullet(0)->next_command, 3);
    CHECK_EQ_INT(M_Bullet(0)->command_value, 0);
    CHECK_EQ_INT(M_Bullet(1)->state, BULLET_FLYING);
    M_End();
}

TEST(rectangle_and_circle_collisions_use_the_callbacks_and_graze_once)
{
    M_Begin();
    BULLET_SHOOTER shooter = M_Shooter();
    shooter.speed1 = 0;
    BulletPool_FirePattern(&shooter);
    shooter.type = 17;
    BulletPool_FirePattern(&shooter);
    m_Collision = 2;
    M_Run(1);
    CHECK_EQ_INT(m_Rectangles, 1);
    CHECK_EQ_INT(m_Circles, 1);
    CHECK_EQ_INT(g_Session->graze, 2);
    CHECK_EQ_INT(g_Session->gauge.value, 1000);
    M_CheckFloat(m_CheckedSize.x, 14);
    M_Run(2);
    CHECK_EQ_INT(g_Session->graze, 2);
    m_Collision = 1;
    const int32_t timer = M_Bullet(0)->timer.current;
    M_Run(1);
    CHECK_EQ_INT(M_Bullet(0)->state, BULLET_CANCELLED);
    CHECK_EQ_INT(M_Bullet(0)->timer.current, timer + 1);
    M_End();
}

TEST(easy_graze_has_its_distinct_gauge_value_and_positions_effects)
{
    M_Begin();
    Session_SetDifficulty(0);
    BULLET_SHOOTER shooter = M_Shooter();
    shooter.speed1 = 0;
    BulletPool_FirePattern(&shooter);
    m_Collision = 2;
    M_Run(1);
    CHECK_EQ_INT(g_Session->gauge.value, 800);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_GRAZE);
    Anm_UpdatePrimary();
    const ANM_VM *const effect = Anm_GetLayer(22);
    CHECK(effect != nullptr);
    if (effect != nullptr) {
        CHECK_EQ_INT(effect->script_index, 156);
        M_CheckFloat(effect->pos_offset.x, 224);
        M_CheckFloat(effect->pos_offset.y, 116);
    }
    M_End();
}

TEST(countdown_filters_all_clear_and_circle_item_conversion)
{
    M_Begin();
    M_Items();
    BULLET_SHOOTER shooter = M_Shooter();
    shooter.speed1 = 0;
    M_Command(&shooter, 0, BULLET_FLAG_COUNTDOWN, 0, 0, 5, 0, false);
    BulletPool_FirePattern(&shooter);
    memset(shooter.commands, 0, sizeof(shooter.commands));
    shooter.pos.x = 10;
    BulletPool_FirePattern(&shooter);
    BulletPool_ClearAllButCountdown();
    CHECK_EQ_INT(M_Bullet(0)->state, BULLET_FLYING);
    CHECK_EQ_INT(M_Bullet(1)->state, BULLET_CANCELLED);
    BulletPool_ClearCircleButCountdown(
        (VEC3) {
            0,
            100,
            0,
        },
        20, true);
    CHECK_EQ_INT(g_ItemPool->next_cancel, 0);
    BulletPool_ClearCircleToItems(
        (VEC3) {
            0,
            100,
            0,
        },
        0);
    CHECK_EQ_INT(M_Bullet(0)->state, BULLET_CANCELLED);
    CHECK_EQ_INT(g_ItemPool->next_cancel, 1);
    CHECK_EQ_INT(g_ItemPool->cancel_items[0].type, ITEM_CANCEL);
    M_CheckFloat(g_ItemPool->cancel_items[0].velocity.y, -0.6f);
    M_End();
}

// Clears one bullet of a type and color from sizes.anm and returns the
// tint of its clear effect.
static uint32_t M_ClearTintOf(const int16_t type, const int16_t color)
{
    M_Begin();
    BulletPool_Remove();
    CHECK(Result_Log(Anm_Load(BULLET_ANM_SLOT, "sizes.anm"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(BulletPool_Register(&m_Input), LOG_LEVEL_ERROR));
    BulletPool_SetEnabled(true);
    BULLET_SHOOTER shooter = M_Shooter();
    shooter.speed1 = 0;
    shooter.type = type;
    shooter.color = color;
    shooter.pos.y = 2;
    BulletPool_FirePattern(&shooter);
    BulletPool_ClearRect();
    CHECK(M_Bullet(0)->removed);
    Anm_UpdatePrimary();
    const ANM_VM *const effect = Anm_GetLayer(22);
    CHECK(effect != nullptr);
    const uint32_t tint = effect != nullptr ? effect->color : 0;
    M_End();
    return tint;
}

TEST(clear_rect_frees_bullets_at_the_origin_with_tinted_effects)
{
    M_Begin();
    M_Items();
    BULLET_SHOOTER shooter = M_Shooter();
    shooter.speed1 = 0;
    shooter.color = 1;
    shooter.pos.y = 2;
    BulletPool_FirePattern(&shooter);
    shooter.pos.y = 100;
    BulletPool_FirePattern(&shooter);
    m_SpellActive = true;
    m_SpellId = 158;
    BulletPool_ClearRectToItems();
    CHECK(!M_Bullet(0)->removed);
    m_SpellActive = false;
    BulletPool_ClearRectToItems();
    CHECK(M_Bullet(0)->removed);
    CHECK(!M_Bullet(1)->removed);
    CHECK_EQ_INT(g_ItemPool->next_cancel, 1);
    Anm_UpdatePrimary();
    const ANM_VM *const effect = Anm_GetLayer(22);
    CHECK(effect != nullptr);
    if (effect != nullptr) {
        CHECK_EQ_INT(effect->script_index, 93);
        CHECK_EQ_INT(effect->color, 0xffff1010);
    }
    BulletPool_ClearRect();
    CHECK_EQ_INT(g_ItemPool->next_cancel, 1);
    M_End();
}

TEST(clear_rect_tints_pick_the_table_by_sprite_width)
{
    CHECK_EQ_INT(M_ClearTintOf(1, 3), 0xff801080);
    CHECK_EQ_INT(M_ClearTintOf(2, 3), 0xff1010ff);
    CHECK_EQ_INT(M_ClearTintOf(3, 3), 0xff808010);
}

TEST(spell_immunity_blocks_all_clear_and_shrinks_circle_radius)
{
    M_Begin();
    BULLET_SHOOTER shooter = M_Shooter();
    shooter.pos.x = 20;
    shooter.speed1 = 0;
    BulletPool_FirePattern(&shooter);
    m_SpellActive = true;
    m_SpellId = 158;
    BulletPool_ClearAll();
    CHECK_EQ_INT(M_Bullet(0)->state, BULLET_FLYING);
    BulletPool_ClearCircle(
        (VEC3) {
            0,
            100,
            0,
        },
        30);
    CHECK_EQ_INT(M_Bullet(0)->state, BULLET_FLYING);
    BulletPool_ClearCircle(
        (VEC3) {
            0,
            100,
            0,
        },
        54);
    CHECK_EQ_INT(M_Bullet(0)->state, BULLET_CANCELLED);
    M_End();
}

TEST(clearing_outside_marks_removed_and_inside_fade_resets_clear_timer)
{
    M_Begin();
    BULLET_SHOOTER shooter = M_Shooter();
    shooter.speed1 = 0;
    BulletPool_FirePattern(&shooter);
    shooter.pos.x = 201;
    BulletPool_FirePattern(&shooter);
    M_Run(2);
    BulletPool_ClearAll();
    CHECK_EQ_INT(M_Bullet(0)->timer.current, 0);
    CHECK_EQ_INT(M_Bullet(1)->timer.current, 2);
    CHECK(M_Bullet(1)->removed);
    M_Run(1);
    CHECK_EQ_INT(M_Bullet(1)->state, BULLET_FREE);
    M_Run(5);
    CHECK_EQ_INT(M_Bullet(0)->state, BULLET_FREE);
    M_End();
}

TEST(outside_grace_is_integer_frames_and_extended_top_is_minus_sixty_four)
{
    M_Begin();
    BULLET_SHOOTER shooter = M_Shooter();
    shooter.pos.y = -69;
    shooter.speed1 = 0;
    BulletPool_FirePattern(&shooter);
    GameTime_SlowDown(0);
    M_Run(10);
    CHECK_EQ_INT(M_Bullet(0)->state, BULLET_FLYING);
    CHECK_EQ_INT(M_Bullet(0)->keep_outside_frames, 0);
    M_Run(1);
    CHECK_EQ_INT(M_Bullet(0)->state, BULLET_FREE);
    shooter.pos.y = -67;
    BulletPool_FirePattern(&shooter);
    M_Run(20);
    CHECK_EQ_INT(M_Bullet(1)->state, BULLET_FLYING);
    M_End();
}

TEST(blocked_hidden_and_frozen_states_skip_different_work)
{
    M_Begin();
    BULLET_SHOOTER shooter = M_Shooter();
    BulletPool_FirePattern(&shooter);
    m_Input.blocks_updates = true;
    M_Run(1);
    CHECK_EQ_INT(g_BulletPool->count, 0);
    m_Input.blocks_updates = false;
    m_Input.freezes_bullets = true;
    M_Run(1);
    CHECK_EQ_INT(g_BulletPool->count, 1);
    M_CheckFloat(M_Bullet(0)->pos.x, 0);
    CHECK_EQ_INT(M_Bullet(0)->timer.current, 1);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    m_Input.hides_bullets = true;
    M_Run(1);
    M_Draw();
    CHECK_EQ_INT(M_Bullet(0)->timer.current, 1);
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 0);
    m_Input.hides_bullets = false;
    m_Input.freezes_bullets = false;
    M_Run(1);
    M_CheckFloat(M_Bullet(0)->pos.x, 2);
    M_End();
}

TEST(drawing_uses_layer_then_pool_order_and_orients_the_sprite)
{
    M_Begin();
    BULLET_SHOOTER shooter = M_Shooter();
    shooter.type = 0;
    shooter.pos.x = 20;
    BulletPool_FirePattern(&shooter);
    shooter.type = 17;
    shooter.pos.x = -20;
    BulletPool_FirePattern(&shooter);
    shooter.type = 0;
    shooter.pos.x = 40;
    BulletPool_FirePattern(&shooter);
    M_Run(1);
    CHECK(g_BulletPool->layers[0] == M_Bullet(1));
    CHECK(g_BulletPool->layers[5] == M_Bullet(0));
    CHECK(M_Bullet(0)->next_drawn == M_Bullet(2));
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 3);
    M_CheckFloat(M_Bullet(0)->sprite.pos.x, 246);
    M_CheckFloat(M_Bullet(0)->sprite.pos.y, 116);
    M_End();
}

TEST(proximity_checks_corners_and_ignores_free_and_cancelled_bullets)
{
    M_Begin();
    BULLET_SHOOTER shooter = M_Shooter();
    shooter.speed1 = 0;
    BulletPool_FirePattern(&shooter);
    CHECK_EQ_INT(
        BulletPool_CountNearby(
            (VEC3) {
                2,
                102,
                0,
            },
            0),
        1);
    CHECK_EQ_INT(
        BulletPool_CountNearby(
            (VEC3) {
                0,
                100,
                0,
            },
            1),
        0);
    CHECK_EQ_INT(
        BulletPool_CountNearby(
            (VEC3) {
                0,
                100,
                0,
            },
            3),
        1);
    BulletPool_ClearAll();
    CHECK_EQ_INT(
        BulletPool_CountNearby(
            (VEC3) {
                0,
                100,
                0,
            },
            100),
        0);
    M_End();
}

TEST(reset_marks_listed_file_animations_and_clears_pool_and_cursor)
{
    M_Begin();
    BULLET_SHOOTER shooter = M_Shooter();
    BulletPool_FirePattern(&shooter);
    M_Run(1);
    const ANM_ID id = Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, BULLET_ANM_SLOT, 0, 22);
    CHECK(Anm_Find(id) != nullptr);
    BulletPool_Reset();
    CHECK_EQ_INT(M_Bullet(0)->state, BULLET_FREE);
    CHECK(g_BulletPool->next_free == M_Bullet(0));
    CHECK(Anm_Find(id)->removing);
    Anm_UpdatePrimary();
    CHECK(Anm_Find(id) == nullptr);
    M_End();
}

TEST(slowdown_scales_motion_but_countdown_remains_integer_and_wraps)
{
    M_Begin();
    for (int32_t i = 0; i < 6; i++) {
        BULLET_SHOOTER shooter = M_Shooter();
        M_Command(&shooter, 0, BULLET_FLAG_COUNTDOWN, 0, 0, INT_MIN, 0, false);
        BulletPool_FirePattern(&shooter);
        GameTime_SlowDown(m_Speeds[i]);
        M_Run(1);
        M_CheckFloat(M_Bullet(i)->pos.x, 2 * m_Speeds[i]);
        CHECK_EQ_INT(M_Bullet(i)->countdown, INT_MAX);
    }
    M_End();
}

static void M_LoadEdgeSprite(void)
{
    BulletPool_Remove();
    CHECK(Result_Log(Anm_Load(BULLET_ANM_SLOT, "edge.anm"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(BulletPool_Register(&m_Input), LOG_LEVEL_ERROR));
    BulletPool_SetEnabled(true);
}

TEST(outside_sprite_extents_round_to_float_at_the_boundary)
{
    M_Begin();
    M_LoadEdgeSprite();
    BULLET_SHOOTER shooter = M_Shooter();
    // 196 less half the edge sprite's width is 192 - 2^-18, which rounds
    // to the right edge in float.
    shooter.pos.x = 196;
    shooter.speed1 = 0;
    M_Command(&shooter, 0, BULLET_FLAG_STAY_OUTSIDE, 0, 0, 0, 0, false);
    BulletPool_FirePattern(&shooter);
    M_Run(1);
    CHECK_EQ_INT(M_Bullet(0)->state, BULLET_FREE);
    shooter.pos.x = 196.0f - 0x1p-16f;
    BulletPool_FirePattern(&shooter);
    M_Run(1);
    CHECK_EQ_INT(M_Bullet(1)->state, BULLET_FLYING);
    M_End();
}

TEST(wrap_span_rounds_to_float_before_the_move)
{
    M_Begin();
    M_LoadEdgeSprite();
    BULLET_SHOOTER shooter = M_Shooter();
    // The span 392 + 2^-17 rounds to 392 in float; kept in double, it
    // would put the move on a tie that rounds to -196.
    shooter.pos.x = 196.0f + 0x1p-16f;
    shooter.speed1 = 0;
    M_Command(&shooter, 0, BULLET_FLAG_WRAP_X, 0, 0, 1, 0, false);
    BulletPool_FirePattern(&shooter);
    M_Run(1);
    CHECK(M_Bullet(0)->pos.x == -196.0f + 0x1p-16f);
    M_End();
}

TEST(unknown_commands_advance_and_sounds_and_cancel_do_not_end_the_stream)
{
    M_Begin();
    BULLET_SHOOTER shooter = M_Shooter();
    M_Command(&shooter, 0, (BULLET_FLAG)0x40000000u, 0, 0, 0, 0, false);
    M_Command(&shooter, 1, BULLET_FLAG_PLAY_SOUND, 0, 0, 24, 0, false);
    M_Command(&shooter, 2, BULLET_FLAG_CANCEL, 0, 0, 0, 0, false);
    M_Command(&shooter, 3, BULLET_FLAG_STORE, 0, 0, 17, 0, false);
    BulletPool_FirePattern(&shooter);
    CHECK_EQ_INT(M_Bullet(0)->next_command, 4);
    CHECK_EQ_INT(M_Bullet(0)->command_value, 17);
    CHECK_EQ_INT(M_Bullet(0)->state, BULLET_CANCELLED);
    CHECK_EQ_INT(g_SoundEvents->queue[0], 24);
    M_End();
}

TEST(command_angles_select_own_or_player_heading_at_the_sentinels)
{
    M_Begin();
    BULLET_SHOOTER shooter = M_Shooter();
    shooter.angle1 = 0.25f;
    M_Command(&shooter, 0, BULLET_FLAG_ACCELERATE, 1, -990, 1, 0, false);
    BulletPool_FirePattern(&shooter);
    M_CheckFloat(M_Bullet(0)->accelerate.angle, 0.25f);
    M_Command(&shooter, 0, BULLET_FLAG_ACCELERATE, 1, 990, 1, 0, false);
    BulletPool_FirePattern(&shooter);
    M_CheckFloat(M_Bullet(1)->accelerate.angle, MATH_HALF_PI);
    M_End();
}

TEST(reused_slots_preserve_countdown_while_resetting_the_two_standalone_timers)
{
    M_Begin();
    BULLET_SHOOTER shooter = M_Shooter();
    shooter.columns = BULLET_COUNT;
    shooter.pos.x = 201;
    shooter.speed1 = 0;
    M_Command(&shooter, 0, BULLET_FLAG_COUNTDOWN, 0, 0, 5, 0, false);
    BulletPool_FirePattern(&shooter);
    BulletPool_ClearAll();
    M_Run(1);
    CHECK_EQ_INT(g_BulletPool->count, 0);
    memset(shooter.commands, 0, sizeof(shooter.commands));
    shooter.columns = 1;
    shooter.pos.x = 0;
    BulletPool_FirePattern(&shooter);
    CHECK_EQ_INT(M_Bullet(0)->countdown, 5);
    CHECK_EQ_INT(M_Bullet(0)->timer.current, 0);
    CHECK_EQ_INT(M_Bullet(0)->auxiliary_timer.current, 0);
    M_Run(1);
    CHECK_EQ_INT(M_Bullet(0)->countdown, 4);
    M_End();
}

TEST(proximity_weights_use_sprite_width_bins_and_unordered_radius_acceptance)
{
    M_Begin();
    BulletPool_Remove();
    CHECK(Result_Log(Anm_Load(BULLET_ANM_SLOT, "sizes.anm"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(BulletPool_Register(&m_Input), LOG_LEVEL_ERROR));
    BulletPool_SetEnabled(true);
    BULLET_SHOOTER shooter = M_Shooter();
    shooter.speed1 = 0;
    for (int16_t type = 0; type < 5; type++) {
        shooter.type = type;
        BulletPool_FirePattern(&shooter);
    }
    CHECK_EQ_INT(BulletPool_CountNearby(shooter.pos, 100), 16);
    CHECK_EQ_INT(BulletPool_CountNearby(shooter.pos, NAN), 16);
    BulletPool_ClearAll();
    CHECK_EQ_INT(BulletPool_CountNearby(shooter.pos, 100), 0);
    M_End();
}

TEST(proximity_ignores_live_bullets_without_a_sprite)
{
    M_Begin();
    BulletPool_Remove();
    CHECK(Result_Log(
        Anm_Load(BULLET_ANM_SLOT, "no-sprites.anm"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(BulletPool_Register(&m_Input), LOG_LEVEL_ERROR));
    BULLET_SHOOTER shooter = M_Shooter();
    BulletPool_FirePattern(&shooter);
    CHECK(M_Bullet(0)->sprite.sprite_data == nullptr);
    CHECK_EQ_INT(BulletPool_CountNearby(shooter.pos, 100), 0);
    M_End();
}

static void M_Retail(const int32_t first, const int32_t last)
{
    CHECK(Result_Log(Th11Data_MountRetail(), LOG_LEVEL_ERROR));
    GfxRecorder_Start();
    M_Init();
    CHECK(Result_Log(BulletPool_Register(&m_Input), LOG_LEVEL_ERROR));
    BulletPool_SetEnabled(true);
    for (int32_t type = first; type < last; type++) {
        BULLET_SHOOTER shooter = M_Shooter();
        shooter.type = (int16_t)type;
        shooter.speed1 = 0.5f;
        shooter.angle1 = MATH_HALF_PI;
        shooter.pos.x = (float)((type - first) * 20 - 90);
        BulletPool_FirePattern(&shooter);
        CHECK_EQ_INT(
            M_Bullet(type - first)->sprite.script_index, m_Scripts[type]);
        CHECK(M_Bullet(type - first)->sprite.script != nullptr);
        CHECK(M_Bullet(type - first)->sprite.sprite_data != nullptr);
    }
    bool drew[BULLET_TYPE_COUNT] = {};
    int32_t draws = 0;
    for (int32_t frame = 0; frame < 12; frame++) {
        M_Run(1);
        Anm_UpdatePrimary();
        M_Draw();
        draws += GfxRecorder_QuadCount();
        for (int32_t i = 0; i < last - first; i++) {
            for (int32_t quad = 0; quad < GfxRecorder_QuadCount(); quad++) {
                drew[i] |= (GfxRecorder_QuadId(quad) >> 32)
                    == M_Bullet(i)->sprite.presentation_generation;
            }
        }
    }
    CHECK_EQ_INT(g_BulletPool->count, last - first);
    CHECK(draws >= last - first);
    for (int32_t i = 0; i < last - first; i++) {
        CHECK(drew[i]);
    }
    BulletPool_ClearAll();
    for (int32_t frame = 0; frame < 64; frame++) {
        M_Run(1);
        Anm_UpdatePrimary();
        M_Draw();
    }
    CHECK_EQ_INT(g_BulletPool->count, 0);
    printf(
        "  real bullet.anm: types=%d..%d drawn_ticks=76 quads=%d\n", first,
        last - 1, draws);
    M_End();
}

TEST(retail_small_bullet_types_move_draw_and_cancel)
{
    M_Retail(0, 12);
}

TEST(retail_large_bullet_types_move_draw_and_cancel)
{
    M_Retail(12, 23);
}

TEST(retail_extended_bullet_types_move_draw_and_cancel)
{
    M_Retail(23, 29);
}
