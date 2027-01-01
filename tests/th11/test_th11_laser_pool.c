#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th11/th11_anm_builder.h"
#include "tests/th11/th11_data.h"
#include "th11/anm.h"
#include "th11/bullet_pool.h"
#include "th11/bullet_type.h"
#include "th11/chain.h"
#include "th11/game_time.h"
#include "th11/item_pool.h"
#include "th11/laser_pool.h"
#include "th11/player/movement.h"
#include "th11/player/shots.h"
#include "th11/random.h"
#include "th11/render.h"
#include "th11/session.h"
#include "th11/sound.h"

#include "core/base/memory.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"

#include <math.h>
#include <string.h>

#define M_SCRIPT_COUNT 194

static const TH11_DATA_FILE m_Version = { "th11_0100a.ver", "0100a" };

static const int32_t m_ColorCounts[BULLET_TYPE_COUNT] = {
    16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 8, 8, 8,
    8,  8,  4,  16, 8,  8,  8,  8,  3,  16, 16, 16, 8, 4,
};

static const BULLET_FLAG m_EmptyMotions[] = {
    BULLET_FLAG_START_FAST,     BULLET_FLAG_CURVE,  BULLET_FLAG_TURN_TO,
    BULLET_FLAG_TURN_AT_PLAYER, BULLET_FLAG_WRAP_X, BULLET_FLAG_WRAP_Y,
    BULLET_FLAG_HOME,
};

static const float m_Speeds[] = { 0, 0.5f, 0.99f, 1, 1.01f, 1.5f };

static const int32_t m_GrazeValues[] = { 500, 400, 300, 200, 200 };
static const float m_CutLengths[] = { 16, 24, 32, 40, 64 };
static const int32_t m_FullCancelCounts[] = { 0, 1, 1, 2, 3 };
static const int32_t m_LineCutCounts[] = { 1, 1, 2, 2, 4 };

static ANM_BUILDER m_Builder;
static char *m_Directory;
static LASER_INPUT m_Input;
static VEC3 m_PlayerPos;
static VEC3 m_HalfSize;
static VEC3 m_BossPos;
static int32_t m_Mode;
static uint32_t m_PlayerFlags;
static int32_t m_Invulnerable;
static bool m_HudBlocked;
static bool m_ChangeGuards;
static int32_t m_Hits;
static PLAYER_SHOTS m_Shots;
static PLAYER_MOVEMENT m_Movement;
static SHOT_TYPE m_ShotType;
static SHOT_LIST m_Lists[2];
static ANM_VM m_Primary;
static ITEM_PLAYER m_ItemPlayer;
// Keeps the items from being collected.
static const int32_t m_ItemMode = PLAYER_MODE_DYING;
static VEC3 m_Min;
static VEC3 m_Max;

static void M_SetVector(
    VEC3 *const value, const float x, const float y, const float z)
{
    value->x = x;
    value->y = y;
    value->z = z;
}

static void M_CheckFloat(const float value, const float expected)
{
    uint32_t value_bits;
    uint32_t expected_bits;
    memcpy(&value_bits, &value, sizeof(value));
    memcpy(&expected_bits, &expected, sizeof(expected));
    CHECK_EQ_INT(value_bits, expected_bits);
}

static void M_Hit(void)
{
    m_Hits++;
    if (m_ChangeGuards) {
        m_Mode = 4;
        m_Invulnerable = 6;
    }
}

static void M_WriteAnm(
    const char *const path, const int32_t count, const bool deleted)
{
    AnmBuilder_Init(&m_Builder);
    for (int32_t chunk = 0; chunk < 2; chunk++) {
        ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&m_Builder, 512, 32, "@");
        for (int32_t sprite = chunk * 200; sprite < (chunk + 1) * 200;
             sprite++) {
            AnmBuilder_AddSprite(anm, sprite, (float)sprite, 0, 8, 16);
        }
        for (int32_t i = chunk * 100; i < count && i < (chunk + 1) * 100; i++) {
            const int32_t script = AnmBuilder_BeginScript(anm, i);
            const uint32_t sprite = 0;
            const uint32_t alpha = 255;
            const uint32_t anchor = 0x10001;
            AnmBuilder_Instr(anm, script, 3, 0, 0, &sprite, 1);
            AnmBuilder_Instr(anm, script, 51, 0, 0, &alpha, 1);
            AnmBuilder_Instr(anm, script, 65, 0, 0, &anchor, 1);
            if (deleted) {
                AnmBuilder_Instr(anm, script, 1, 0, 0, nullptr, 0);
            } else {
                AnmBuilder_Instr(anm, script, 63, 0, 0, nullptr, 0);
                const uint32_t interrupt = 2;
                AnmBuilder_Instr(anm, script, 64, 0, 0, &interrupt, 1);
                AnmBuilder_Instr(anm, script, 3, 0, 0, &sprite, 1);
                AnmBuilder_Instr(anm, script, 51, 0, 0, &alpha, 1);
                AnmBuilder_Instr(anm, script, 65, 0, 0, &anchor, 1);
                AnmBuilder_Instr(anm, script, 63, 0, 0, nullptr, 0);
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
    M_SetVector(&m_HalfSize, 1, 1, 0);
    m_Mode = 0;
    m_PlayerFlags = 0;
    m_Invulnerable = 0;
    m_HudBlocked = false;
    m_ChangeGuards = false;
    m_Hits = 0;
    memset(&m_Shots, 0, sizeof(m_Shots));
    memset(&m_Movement, 0, sizeof(m_Movement));
    memset(&m_ShotType, 0, sizeof(m_ShotType));
    memset(m_Lists, 0, sizeof(m_Lists));
    memset(&m_Primary, 0, sizeof(m_Primary));
    memset(&m_ItemPlayer, 0, sizeof(m_ItemPlayer));
    CHECK(Result_Log(Anm_Load(PLAYER_ANM_SLOT, "bullet.anm"), LOG_LEVEL_ERROR));
    Anm_StartScript(&m_Primary, PLAYER_ANM_SLOT, 0);
    m_ShotType.power_levels = 0;
    m_ShotType.power_unit = 20;
    m_ShotType.list_count = 2;
    m_ShotType.lists = m_Lists;
    m_ShotType.speed = 4.5f;
    m_ShotType.speed_diagonal = 3.125f;
    m_ShotType.speed_focused = 2;
    m_ShotType.speed_diagonal_focused = 1.375f;
    CHECK(Result_Log(
        Player_CreateMovement(&m_Movement, &m_ShotType, &m_Primary),
        LOG_LEVEL_ERROR));
    CHECK(
        Result_Log(Player_CreateShots(&m_Shots, &m_Movement), LOG_LEVEL_ERROR));
    m_Input.shots = &m_Shots;
    m_Input.player_pos = &m_PlayerPos;
    m_Input.player_half_size = &m_HalfSize;
    m_Input.player_mode = &m_Mode;
    m_Input.player_flags = &m_PlayerFlags;
    m_Input.invulnerable_frames = &m_Invulnerable;
    m_Input.hud_blocked = &m_HudBlocked;
    m_Input.begin_collision = M_Hit;
}

static void M_Begin(void)
{
    m_Directory = TestDir_Prepare("laser-pool");
    Th11Data_WriteArchive(m_Directory, &m_Version, 1);
    M_WriteAnm("bullet.anm", M_SCRIPT_COUNT, false);
    M_WriteAnm("missing.anm", 193, false);
    M_WriteAnm("deleted.anm", M_SCRIPT_COUNT, true);
    GfxRecorder_Start();
    CHECK(Result_Log(Th11Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    M_Init();
    CHECK(Result_Log(LaserPool_Register(&m_Input), LOG_LEVEL_ERROR));
    LaserPool_SetEnabled(true);
}

static void M_End(void)
{
    LaserPool_Remove();
    ItemPool_Remove();
    Player_DestroyShots(&m_Shots);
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

static bool M_WasDrawn(const uint32_t generation)
{
    for (int32_t i = 0; i < GfxRecorder_QuadCount(); i++) {
        if ((GfxRecorder_QuadId(i) >> 32) == generation) {
            return true;
        }
    }
    return false;
}

static LASER_SPAWN M_Line(void)
{
    return (LASER_SPAWN) {
        .kind = LASER_LINE,
        .pos = { 0, 100, 0 },
        .speed = 2,
        .length = 32,
        .max_length = 32,
        .width = 8,
        .sound = -1,
        .command_sound = -1,
    };
}

static LASER_SPAWN M_Beam(void)
{
    return (LASER_SPAWN) {
        .kind = LASER_BEAM,
        .pos = { 0, 100, 0 },
        .length = 64,
        .max_length = 64,
        .width = 8,
        .wait_frames = 2,
        .grow_frames = 2,
        .hold_frames = 3,
        .shrink_frames = 2,
        .sound = -1,
        .command_sound = -1,
    };
}

static LASER *M_Spawn(const LASER_SPAWN *const spawn)
{
    const int32_t id = LaserPool_Spawn(spawn);
    LASER *const laser = LaserPool_Find(
        (spawn->kind == LASER_BEAM && (spawn->flags & LASER_BEAM_SET_ID) != 0)
            ? spawn->id
            : id);
    CHECK(laser != nullptr);
    return laser;
}

static void M_Command(
    LASER_SPAWN *const spawn, const int32_t index, const BULLET_FLAG flag,
    const float a, const float b, const int32_t frames, const int32_t count,
    const bool concurrent)
{
    spawn->commands[index] = (BULLET_COMMAND) {
        .args = { a, b },
        .frames = frames,
        .count = count,
        .concurrent = concurrent,
        .flag = flag,
    };
}

static void M_Items(void)
{
    M_SetVector(&m_Min, -4, 396, 0);
    M_SetVector(&m_Max, 4, 404, 0);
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

TEST(registration_requires_an_initialized_player_and_live_guard_storage)
{
    M_Begin();
    LASER_INPUT invalid = m_Input;
    invalid.shots = nullptr;
    CHECK(!IS_OK(LaserPool_Register(&invalid)));
    PLAYER_SHOTS empty = {};
    invalid = m_Input;
    invalid.shots = &empty;
    CHECK(!IS_OK(LaserPool_Register(&invalid)));
    invalid = m_Input;
    invalid.player_mode = nullptr;
    CHECK(!IS_OK(LaserPool_Register(&invalid)));
    invalid = m_Input;
    invalid.player_flags = nullptr;
    CHECK(!IS_OK(LaserPool_Register(&invalid)));
    invalid = m_Input;
    invalid.invulnerable_frames = nullptr;
    CHECK(!IS_OK(LaserPool_Register(&invalid)));
    invalid = m_Input;
    invalid.begin_collision = nullptr;
    CHECK(!IS_OK(LaserPool_Register(&invalid)));
    CHECK_EQ_INT(g_LaserPool->count, 0);
    CHECK(
        Result_Log(Anm_Load(BULLET_ANM_SLOT, "missing.anm"), LOG_LEVEL_ERROR));
    CHECK(!IS_OK(LaserPool_Register(&m_Input)));
    M_End();
}

TEST(registers_disabled_replaces_ownership_and_retains_shared_animations)
{
    M_Begin();
    LASER_SPAWN spawn = M_Line();
    spawn.length = 0;
    spawn.max_length = 8;
    LASER *laser = M_Spawn(&spawn);
    CHECK(Result_Log(LaserPool_Register(&m_Input), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(g_LaserPool->count, 0);
    laser = M_Spawn(&spawn);
    M_Run(1);
    M_CheckFloat(laser->length, 0);
    const ANM_FILE *const file = Anm_GetFile(BULLET_ANM_SLOT);
    LaserPool_SetEnabled(true);
    M_Run(1);
    M_CheckFloat(laser->length, 2);
    LaserPool_Remove();
    LaserPool_Remove();
    CHECK(Anm_GetFile(BULLET_ANM_SLOT) == file);
    CHECK_EQ_INT(g_LaserPool->count, 0);
    M_End();
}

TEST(unknown_kinds_use_an_id_full_pools_return_zero_and_find_takes_the_first)
{
    M_Begin();
    LASER_SPAWN spawn = M_Line();
    spawn.kind = (LASER_KIND)42;
    CHECK_EQ_INT(LaserPool_Spawn(&spawn), 0x10001);
    CHECK_EQ_INT(g_LaserPool->count, 0);
    spawn.kind = LASER_LINE;
    for (int32_t i = 0; i < LASER_COUNT; i++) {
        CHECK_EQ_INT(LaserPool_Spawn(&spawn), 0x10002 + i);
    }
    CHECK_EQ_INT(LaserPool_Spawn(&spawn), 0);
    LASER *const first = LaserPool_Find(0x10002);
    LASER *const second = first->next;
    Laser_SetId(first, 9);
    Laser_SetId(second, 9);
    CHECK(LaserPool_Find(9) == first);
    Laser_SetId(first, 0);
    CHECK(LaserPool_Find(0) == nullptr);
    CHECK(LaserPool_Find(9) == second);
    LaserPool_Reset();
    CHECK_EQ_INT(g_LaserPool->count, 0);
    CHECK_EQ_INT(g_LaserPool->last_id, 0x10101);
    M_End();
}

TEST(beam_object_identity_override_does_not_change_returned_generated_identity)
{
    M_Begin();
    LASER_SPAWN spawn = M_Beam();
    spawn.flags = LASER_BEAM_SET_ID;
    spawn.id = 19;
    const int32_t generated = LaserPool_Spawn(&spawn);
    CHECK_EQ_INT(generated, 0x10001);
    CHECK(LaserPool_Find(generated) == nullptr);
    CHECK_EQ_INT(LaserPool_Find(19)->id, 19);
    M_End();
}

TEST(line_grows_then_moves_and_trims_against_total_distance)
{
    M_Begin();
    LASER_SPAWN spawn = M_Line();
    spawn.length = 0;
    spawn.max_length = 16;
    spawn.speed = 8;
    spawn.distance = 20;
    LASER *const laser = M_Spawn(&spawn);
    const int32_t id = laser->id;
    M_Run(1);
    M_CheckFloat(laser->length, 8);
    M_CheckFloat(laser->pos.x, 0);
    M_Run(1);
    M_CheckFloat(laser->length, 16);
    M_Run(1);
    M_CheckFloat(laser->pos.x, 8);
    M_CheckFloat(laser->length, 12);
    M_CheckFloat(laser->spawn.max_length, 12);
    M_Run(1);
    M_CheckFloat(laser->length, 4);
    M_Run(1);
    CHECK(LaserPool_Find(id) == nullptr);
    M_End();
}

TEST(positive_initial_line_length_starts_traveled_and_hides_flare)
{
    M_Begin();
    LASER_SPAWN spawn = M_Line();
    LASER *const laser = M_Spawn(&spawn);
    M_CheckFloat(laser->traveled, 0.01f);
    M_Draw();
    CHECK(M_WasDrawn(laser->sprite.presentation_generation));
    CHECK(!M_WasDrawn(laser->flare.presentation_generation));
    M_End();
}

TEST(body_overrides_anchors_and_flare_keeps_script_anchors_and_additive_blend)
{
    M_Begin();
    LASER_SPAWN spawn = M_Line();
    spawn.length = 0;
    spawn.max_length = 16;
    spawn.flags = LASER_LINE_ADDITIVE;
    LASER *const laser = M_Spawn(&spawn);
    CHECK_EQ_INT(laser->sprite.anchor_x, ANM_ANCHOR_CENTER);
    CHECK_EQ_INT(laser->sprite.anchor_y, ANM_ANCHOR_END);
    CHECK_EQ_INT(laser->flare.anchor_x, ANM_ANCHOR_START);
    CHECK_EQ_INT(laser->flare.anchor_y, ANM_ANCHOR_START);
    CHECK_EQ_INT(laser->sprite.draw_mode, ANM_DRAW_MODE_ROTATED);
    CHECK_EQ_INT(laser->flare.draw_mode, ANM_DRAW_MODE_ROTATED);
    CHECK_EQ_INT(laser->sprite.blend_mode, ANM_BLEND_ADD);
    CHECK_EQ_INT(laser->flare.blend_mode, ANM_BLEND_ADD);
    M_Run(1);
    M_Draw();
    CHECK(M_WasDrawn(laser->sprite.presentation_generation));
    CHECK(M_WasDrawn(laser->flare.presentation_generation));
    M_CheckFloat(laser->sprite.pos.x, 224);
    M_CheckFloat(laser->sprite.pos.y, 116);
    M_CheckFloat(laser->sprite.scale_x, 1);
    M_CheckFloat(laser->sprite.scale_y, 0.125f);
    M_End();
}

TEST(all_compiled_types_and_valid_colors_use_shared_sprite_remapping)
{
    M_Begin();
    for (int32_t type = 0; type < BULLET_TYPE_COUNT; type++) {
        LaserPool_Reset();
        for (int32_t color = 0; color < m_ColorCounts[type]; color++) {
            LASER_SPAWN spawn = M_Line();
            spawn.type = (int16_t)type;
            spawn.color = (int16_t)color;
            LASER *const laser = M_Spawn(&spawn);
            CHECK_EQ_INT(
                laser->sprite.script_index, g_BulletTypes[type].script);
            CHECK_EQ_INT(
                laser->sprite.sprite,
                g_BulletTypes[type].sprites[0] < 0
                    ? 0
                    : g_BulletTypes[type].sprites[color * 3]);
            CHECK_EQ_INT(laser->flare.script_index, color + 47);
        }
    }
    M_End();
}

TEST(ended_embedded_scripts_do_not_remove_the_laser_owner)
{
    M_Begin();
    LaserPool_Remove();
    CHECK(
        Result_Log(Anm_Load(BULLET_ANM_SLOT, "deleted.anm"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(LaserPool_Register(&m_Input), LOG_LEVEL_ERROR));
    LaserPool_SetEnabled(true);
    LASER_SPAWN spawn = M_Line();
    spawn.speed = 0;
    LASER *const laser = M_Spawn(&spawn);
    CHECK_EQ_INT(laser->sprite.pc, -1);
    M_Run(3);
    CHECK_EQ_INT(g_LaserPool->count, 1);
    M_End();
}

TEST(line_outside_grace_requires_both_origin_and_tip_outside)
{
    M_Begin();
    LASER_SPAWN spawn = M_Line();
    spawn.pos.x = 400;
    spawn.speed = 0;
    const int32_t id = LaserPool_Spawn(&spawn);
    M_Run(30);
    CHECK(LaserPool_Find(id) != nullptr);
    M_Run(1);
    CHECK(LaserPool_Find(id) == nullptr);
    spawn.pos.x = 200;
    spawn.angle = MATH_PI;
    spawn.length = 100;
    spawn.max_length = 100;
    LASER *const laser = M_Spawn(&spawn);
    M_Run(31);
    CHECK_EQ_INT(g_LaserPool->count, 1);
    Laser_SetPosition(laser, (VEC3) { 400, 100, 0 });
    M_Run(1);
    CHECK_EQ_INT(g_LaserPool->count, 0);
    M_End();
}

TEST(freeze_updates_commands_at_zero_speed_and_restores_global_time)
{
    M_Begin();
    LASER_SPAWN spawn = M_Line();
    M_Command(&spawn, 0, BULLET_FLAG_COUNTDOWN, 0, 0, 5, 0, false);
    M_Command(&spawn, 1, BULLET_FLAG_WAIT, 0, 0, 2, 0, false);
    LASER *const laser = M_Spawn(&spawn);
    GameTime_SlowDown(0.5f);
    m_Input.freezes_time = true;
    M_Run(2);
    M_CheckFloat(laser->pos.x, 0);
    CHECK_EQ_INT(laser->timer.current, 0);
    CHECK_EQ_INT(laser->countdown, 3);
    CHECK_EQ_INT(laser->wait_timer.current, 2);
    CHECK(laser->started);
    M_CheckFloat(GameTime_GetSpeed(), 0.5f);
    LaserPool_FreeAll();
    M_Run(1);
    CHECK_EQ_INT(g_LaserPool->count, 0);
    M_End();
}

TEST(blocked_hidden_and_disabled_callbacks_keep_their_distinct_work)
{
    M_Begin();
    LASER_SPAWN spawn = M_Line();
    LASER *const laser = M_Spawn(&spawn);
    m_Input.blocks_updates = true;
    M_Run(1);
    M_CheckFloat(laser->pos.x, 0);
    M_Draw();
    CHECK(M_WasDrawn(laser->sprite.presentation_generation));
    m_Input.blocks_updates = false;
    m_Input.hides_lasers = true;
    M_Run(1);
    M_Draw();
    M_CheckFloat(laser->pos.x, 0);
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 0);
    m_Input.hides_lasers = false;
    LaserPool_SetEnabled(false);
    M_Run(1);
    M_Draw();
    M_CheckFloat(laser->pos.x, 0);
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 0);
    LaserPool_SetEnabled(true);
    M_Run(1);
    M_CheckFloat(laser->pos.x, 2);
    M_End();
}

TEST(time_scale_affects_movement_and_grace_at_fixed_thresholds)
{
    M_Begin();
    for (int32_t i = 0; i < 6; i++) {
        LaserPool_Reset();
        LASER_SPAWN spawn = M_Line();
        LASER *const laser = M_Spawn(&spawn);
        GameTime_SlowDown(m_Speeds[i]);
        M_Run(1);
        M_CheckFloat(laser->pos.x, 2 * m_Speeds[i]);
        CHECK_EQ_INT(laser->timer.current, (int32_t)m_Speeds[i]);
        M_CheckFloat(laser->start_timer.elapsed, 30 - m_Speeds[i]);
    }
    M_End();
}

TEST(
    inherited_empty_motion_methods_keep_their_blocking_flags_without_moving_extra)
{
    M_Begin();
    for (int32_t i = 0; i < 7; i++) {
        LaserPool_Reset();
        LASER_SPAWN spawn = M_Line();
        M_Command(&spawn, 0, m_EmptyMotions[i], 1, 1, 4, 1, false);
        M_Command(&spawn, 1, BULLET_FLAG_STORE, 0, 0, 42, 0, false);
        LASER *const laser = M_Spawn(&spawn);
        M_Run(2);
        CHECK_EQ_INT(laser->running, m_EmptyMotions[i]);
        CHECK_EQ_INT(laser->next_command, 1);
        M_CheckFloat(laser->pos.x, 4);
        M_CheckFloat(laser->angle, 0);
    }
    M_End();
}

TEST(acceleration_expires_before_the_next_nonconcurrent_command_can_start)
{
    M_Begin();
    LASER_SPAWN spawn = M_Line();
    M_Command(&spawn, 0, BULLET_FLAG_ACCELERATE, 1, 0, 2, 0, false);
    M_Command(&spawn, 1, BULLET_FLAG_PLAY_SOUND, 0, 0, 24, 0, false);
    LASER *const laser = M_Spawn(&spawn);
    CHECK_EQ_INT(laser->next_command, 0);
    M_Run(1);
    M_CheckFloat(laser->pos.x, 3);
    M_Run(1);
    M_CheckFloat(laser->pos.x, 7);
    M_Run(1);
    CHECK_EQ_INT(laser->running, 0);
    CHECK_EQ_INT(laser->next_command, 1);
    M_Run(1);
    CHECK_EQ_INT(g_SoundEvents->queue[0], 24);
    M_End();
}

TEST(relative_turns_keep_raw_angles_and_reset_the_shared_timer)
{
    M_Begin();
    LASER_SPAWN spawn = M_Line();
    M_Command(&spawn, 0, BULLET_FLAG_TURN, 1000, 3, 0, 1, false);
    LASER *const laser = M_Spawn(&spawn);
    M_Run(1);
    M_CheckFloat(laser->angle, 1000);
    M_CheckFloat(laser->speed, 3);
    CHECK_EQ_INT(laser->turn.count, 1);
    CHECK_EQ_INT(laser->turn.timer.current, 1);
    CHECK_EQ_INT(laser->running, 0);
    M_End();
}

TEST(bounce_mutates_source_count_and_defers_last_nodes_new_child)
{
    M_Begin();
    LASER_SPAWN spawn = M_Line();
    spawn.pos.x = 190;
    spawn.length = 16;
    spawn.max_length = 16;
    spawn.speed = 0;
    M_Command(&spawn, 0, BULLET_FLAG_BOUNCE, 0, 0, 2, 8, false);
    LASER *const parent = M_Spawn(&spawn);
    M_Run(1);
    CHECK_EQ_INT(g_LaserPool->count, 2);
    CHECK_EQ_INT(parent->spawn.commands[0].frames, 1);
    const LASER *const child = parent->next;
    CHECK(child != nullptr);
    M_CheckFloat(parent->angle, 0);
    M_CheckFloat(child->pos.x, 178);
    CHECK(!child->started);
    CHECK_EQ_INT(child->spawn.commands[0].frames, 1);
    M_Run(1);
    CHECK(child->started);
    CHECK_EQ_INT(child->spawn.commands[0].frames, 0);
    M_End();
}

TEST(appended_children_can_be_reached_after_an_existing_later_node)
{
    M_Begin();
    LASER_SPAWN spawn = M_Line();
    spawn.pos.x = 190;
    spawn.length = 16;
    spawn.max_length = 16;
    spawn.speed = 0;
    M_Command(&spawn, 0, BULLET_FLAG_BOUNCE, 0, 0, 1, 8, false);
    LASER *const parent = M_Spawn(&spawn);
    LASER_SPAWN later = M_Line();
    later.speed = 0;
    M_Spawn(&later);
    M_Run(1);
    CHECK_EQ_INT(g_LaserPool->count, 3);
    CHECK(parent->next->next->started);
    CHECK_EQ_INT(parent->next->next->timer.current, 1);
    M_End();
}

TEST(corner_bounce_spawns_two_children_in_bottom_then_right_order)
{
    M_Begin();
    LASER_SPAWN spawn = M_Line();
    spawn.pos = (VEC3) { 180, 440, 0 };
    spawn.angle = MATH_QUARTER_PI;
    spawn.speed = 0;
    M_Command(&spawn, 0, BULLET_FLAG_BOUNCE, 0, 0, 1, 10, false);
    LASER *const parent = M_Spawn(&spawn);
    M_Run(1);
    CHECK_EQ_INT(g_LaserPool->count, 3);
    const LASER *const bottom = parent->next;
    const LASER *const right = bottom->next;
    CHECK(bottom->pos.y < 448);
    CHECK(bottom->pos.x > 192);
    CHECK(right->pos.x < 192);
    CHECK(right->pos.y > 448);
    M_CheckFloat(bottom->angle, -MATH_QUARTER_PI);
    CHECK(!bottom->started);
    CHECK(!right->started);
    M_End();
}

TEST(countdown_ticks_only_while_some_pattern_is_running)
{
    M_Begin();
    LASER_SPAWN spawn = M_Line();
    M_Command(&spawn, 0, BULLET_FLAG_COUNTDOWN, 0, 0, 5, 0, false);
    LASER *const first = M_Spawn(&spawn);
    M_Run(2);
    CHECK_EQ_INT(first->countdown, 5);
    M_Command(&spawn, 1, BULLET_FLAG_WAIT, 0, 0, 1, 0, false);
    LASER *const second = M_Spawn(&spawn);
    M_Run(3);
    CHECK_EQ_INT(second->countdown, 3);
    CHECK_EQ_INT(second->running, 0);
    M_End();
}

TEST(appearance_uses_base_script_plus_color_and_removes_sprite_transform)
{
    M_Begin();
    LASER_SPAWN spawn = M_Line();
    M_Command(&spawn, 0, BULLET_FLAG_CHANGE_TYPE, 0, 0, 1, 2, false);
    LASER *const laser = M_Spawn(&spawn);
    M_Run(1);
    CHECK_EQ_INT(laser->sprite.script_index, 36);
    CHECK(laser->sprite.transform_sprite == nullptr);
    CHECK_EQ_INT(laser->sprite.anchor_x, ANM_ANCHOR_START);
    CHECK_EQ_INT(laser->sprite.anchor_y, ANM_ANCHOR_START);
    CHECK_EQ_INT(laser->sprite.draw_mode, ANM_DRAW_MODE_UNROTATED);
    M_End();
}

TEST(jump_skips_a_store_unknown_flags_pass_and_cancel_leaves_the_laser_waiting)
{
    M_Begin();
    LASER_SPAWN spawn = M_Line();
    M_Command(&spawn, 0, BULLET_FLAG_NOP, 0, 0, 0, 0, false);
    M_Command(&spawn, 1, BULLET_FLAG_JUMP, 0, 0, 3, 0, false);
    M_Command(&spawn, 2, BULLET_FLAG_STORE, 0, 0, 99, 0, false);
    M_Command(&spawn, 3, (BULLET_FLAG)0x40000000u, 0, 0, 0, 0, false);
    M_Command(&spawn, 4, BULLET_FLAG_STORE, 0, 0, 42, 0, false);
    M_Command(&spawn, 5, BULLET_FLAG_CANCEL, 0, 0, 0, 0, false);
    LASER *const laser = M_Spawn(&spawn);
    M_Run(1);
    CHECK_EQ_INT(laser->id, 42);
    CHECK_EQ_INT(laser->state, LASER_WAITING);
    CHECK_EQ_INT(laser->next_command, 6);
    CHECK_EQ_INT(g_LaserPool->count, 1);
    M_End();
}

TEST(wrap_commands_share_timer_and_acceleration_angle_sentinels_are_distinct)
{
    M_Begin();
    LASER_SPAWN spawn = M_Line();
    spawn.angle = 0.25f;
    M_Command(&spawn, 0, BULLET_FLAG_ACCELERATE, 1, -990, 2, 0, false);
    M_Command(&spawn, 1, BULLET_FLAG_WRAP_X, 0, 0, 4, 0, true);
    M_Command(&spawn, 2, BULLET_FLAG_WRAP_Y, 0, 0, 7, 0, true);
    LASER *const laser = M_Spawn(&spawn);
    M_Run(1);
    M_CheckFloat(laser->accelerate.angle, 0.25f);
    CHECK_EQ_INT(laser->wrap_timer.current, 7);
    M_Command(&spawn, 0, BULLET_FLAG_ACCELERATE, 1, 990, 2, 0, false);
    spawn.angle = 0;
    LASER *const aimed = M_Spawn(&spawn);
    M_Run(1);
    M_CheckFloat(aimed->accelerate.angle, MATH_HALF_PI);
    M_End();
}

TEST(beam_state_transitions_reset_timers_and_fall_through_active_and_fade)
{
    M_Begin();
    LASER_SPAWN spawn = M_Beam();
    LASER *const laser = M_Spawn(&spawn);
    const int32_t id = laser->id;
    CHECK_EQ_INT(laser->state, LASER_WAITING);
    M_CheckFloat(laser->width, 2);
    M_Run(2);
    CHECK_EQ_INT(laser->state, LASER_WAITING);
    M_Run(1);
    CHECK_EQ_INT(laser->state, LASER_GROWING);
    CHECK_EQ_INT(laser->timer.current, 1);
    M_Run(1);
    M_CheckFloat(laser->width, 4);
    M_Run(1);
    CHECK_EQ_INT(laser->state, LASER_ON);
    M_CheckFloat(laser->width, 8);
    M_Run(3);
    CHECK_EQ_INT(laser->state, LASER_SHRINKING);
    M_CheckFloat(laser->width, 8);
    M_Run(1);
    M_CheckFloat(laser->width, 4);
    M_Run(1);
    CHECK(LaserPool_Find(id) == nullptr);
    M_End();
}

TEST(zero_beam_durations_grow_then_remove_on_the_same_frame)
{
    M_Begin();
    LASER_SPAWN spawn = M_Beam();
    spawn.wait_frames = 0;
    spawn.grow_frames = 0;
    spawn.hold_frames = 0;
    spawn.shrink_frames = 0;
    LASER *const laser = M_Spawn(&spawn);
    const int32_t id = laser->id;
    M_Run(1);
    CHECK_EQ_INT(laser->state, LASER_GROWING);
    M_Run(1);
    CHECK(LaserPool_Find(id) == nullptr);
    M_End();
}

TEST(beams_follow_the_boss_then_apply_source_velocity_and_angular_speed)
{
    M_Begin();
    LASER_SPAWN spawn = M_Beam();
    spawn.flags = LASER_BEAM_FOLLOW_BOSS;
    spawn.velocity = (VEC3) { 2, 3, 4 };
    spawn.turn_speed = 0.25f;
    M_SetVector(&m_BossPos, 10, 20, 30);
    m_Input.boss_pos = &m_BossPos;
    LASER *const laser = M_Spawn(&spawn);
    M_Run(1);
    M_CheckFloat(laser->pos.x, 12);
    M_CheckFloat(laser->pos.y, 23);
    M_CheckFloat(laser->pos.z, 34);
    M_CheckFloat(laser->angle, 0.25f);
    m_Input.boss_pos = nullptr;
    M_Run(1);
    M_CheckFloat(laser->pos.x, 14);
    M_End();
}

TEST(source_vector_and_turn_speed_commands_write_kind_specific_parameters)
{
    M_Begin();
    LASER_SPAWN line = M_Line();
    LASER *const first = M_Spawn(&line);
    Laser_SetSourceMotion(first, (VEC3) { 0.25f, 80, 40 });
    Laser_SetTurnSpeed(first, 16);
    M_CheckFloat(first->spawn.angle, 0.25f);
    M_CheckFloat(first->spawn.max_length, 80);
    M_CheckFloat(first->spawn.length, 40);
    M_CheckFloat(first->spawn.width, 16);
    M_CheckFloat(first->width, 8);
    LASER_SPAWN beam = M_Beam();
    LASER *const second = M_Spawn(&beam);
    Laser_SetSourceMotion(second, (VEC3) { 2, 3, 4 });
    Laser_SetTurnSpeed(second, 0.5f);
    M_Run(1);
    M_CheckFloat(second->pos.x, 2);
    M_CheckFloat(second->pos.y, 103);
    M_CheckFloat(second->angle, 0.5f);
    Laser_SetSpeed(first, 0);
    Laser_SetWidth(first, 12);
    Laser_SetAngle(first, 1);
    M_CheckFloat(first->speed, 0);
    M_CheckFloat(first->width, 12);
    M_CheckFloat(first->angle, 1);
    M_End();
}

TEST(hit_callback_mutations_are_observed_by_later_lasers_in_the_same_calc)
{
    M_Begin();
    M_SetVector(&m_PlayerPos, 20, 100, 0);
    m_ChangeGuards = true;
    LASER_SPAWN spawn = M_Line();
    spawn.length = 64;
    spawn.max_length = 64;
    spawn.speed = 0;
    LASER *const first = M_Spawn(&spawn);
    LASER *const second = M_Spawn(&spawn);
    M_Run(1);
    CHECK_EQ_INT(m_Hits, 1);
    CHECK_EQ_INT(m_Mode, 4);
    CHECK_EQ_INT(m_Invulnerable, 6);
    M_CheckFloat(first->pos.x, 32);
    M_CheckFloat(second->pos.x, 0);
    M_End();
}

TEST(player_mode_flag_invulnerability_and_optional_hud_guard_hits)
{
    M_Begin();
    M_SetVector(&m_PlayerPos, 20, 100, 0);
    LASER_SPAWN spawn = M_Line();
    spawn.length = 64;
    spawn.max_length = 64;
    spawn.speed = 0;
    for (int32_t guard = 0; guard < 6; guard++) {
        LaserPool_Reset();
        m_Mode = 0;
        m_PlayerFlags = 0;
        m_Invulnerable = 0;
        m_HudBlocked = false;
        if (guard < 3) {
            m_Mode = guard + 2;
        } else if (guard == 3) {
            m_PlayerFlags = 2;
        } else if (guard == 4) {
            m_Invulnerable = 1;
        } else {
            m_HudBlocked = true;
        }
        M_Spawn(&spawn);
        M_Run(1);
        CHECK_EQ_INT(m_Hits, 0);
    }
    m_Input.hud_blocked = nullptr;
    m_Mode = 0;
    m_PlayerFlags = 0;
    m_Invulnerable = 0;
    LaserPool_Reset();
    M_Spawn(&spawn);
    M_Run(1);
    CHECK_EQ_INT(m_Hits, 1);
    M_End();
}

TEST(graze_returns_before_hit_guards_and_line_timer_counts_only_contact_frames)
{
    M_Begin();
    M_SetVector(&m_PlayerPos, 20, 105, 0);
    m_Mode = 2;
    m_PlayerFlags = 2;
    m_Invulnerable = 100;
    m_HudBlocked = true;
    LASER_SPAWN spawn = M_Line();
    spawn.length = 64;
    spawn.max_length = 64;
    spawn.speed = 0;
    LASER *const laser = M_Spawn(&spawn);
    M_Run(1);
    CHECK_EQ_INT(g_Session->graze, 1);
    CHECK_EQ_INT(g_Session->gauge.value, 400);
    m_PlayerPos.y = 200;
    M_Run(4);
    CHECK_EQ_INT(laser->graze_timer.current, 1);
    m_PlayerPos.y = 105;
    M_Run(3);
    CHECK_EQ_INT(g_Session->graze, 2);
    CHECK_EQ_INT(m_Hits, 0);
    Anm_UpdatePrimary();
    const ANM_VM *const effect = Anm_GetLayer(22);
    CHECK(effect != nullptr);
    M_CheckFloat(effect->pos_offset.x, 244);
    M_CheckFloat(effect->pos_offset.y, 121);
    M_End();
}

TEST(graze_gauge_values_cover_every_difficulty_for_line_and_beam)
{
    M_Begin();
    for (int32_t kind = 0; kind < 2; kind++) {
        for (int32_t difficulty = 0; difficulty < 5; difficulty++) {
            LaserPool_Reset();
            Session_Reset();
            Session_SetDifficulty(difficulty);
            M_SetVector(&m_PlayerPos, 20, 104, 0);
            LASER_SPAWN spawn = kind == 0 ? M_Line() : M_Beam();
            spawn.length = 64;
            spawn.max_length = 64;
            spawn.speed = 0;
            spawn.wait_frames = 0;
            spawn.grow_frames = 0;
            spawn.hold_frames = 20;
            M_Spawn(&spawn);
            M_Run(1);
            CHECK_EQ_INT(g_Session->gauge.value, m_GrazeValues[difficulty]);
        }
    }
    M_End();
}

TEST(line_and_beam_large_width_collision_formulas_stay_distinct)
{
    M_Begin();
    M_SetVector(&m_PlayerPos, 20, 117, 0);
    LASER_SPAWN spawn = M_Line();
    spawn.length = 64;
    spawn.max_length = 64;
    spawn.width = 64;
    spawn.speed = 0;
    M_Spawn(&spawn);
    M_Run(1);
    CHECK_EQ_INT(m_Hits, 0);
    LaserPool_Reset();
    spawn = M_Beam();
    spawn.width = 64;
    spawn.wait_frames = 0;
    spawn.grow_frames = 0;
    spawn.hold_frames = 10;
    M_Spawn(&spawn);
    M_Run(2);
    CHECK_EQ_INT(m_Hits, 1);
    M_End();
}

TEST(hit_geometry_rotates_with_the_laser_and_trims_both_ends)
{
    M_Begin();
    LASER_SPAWN spawn = M_Line();
    spawn.angle = MATH_HALF_PI;
    spawn.length = 64;
    spawn.max_length = 64;
    spawn.speed = 0;
    M_SetVector(&m_PlayerPos, 0, 120, 0);
    M_Spawn(&spawn);
    M_Run(1);
    CHECK_EQ_INT(m_Hits, 1);
    LaserPool_Reset();
    spawn.angle = 0;
    m_Hits = 0;
    M_SetVector(&m_PlayerPos, 4, 100, 0);
    M_Spawn(&spawn);
    M_Run(1);
    CHECK_EQ_INT(m_Hits, 0);
    LaserPool_Reset();
    m_PlayerPos.x = 60;
    M_Spawn(&spawn);
    M_Run(1);
    CHECK_EQ_INT(m_Hits, 0);
    M_End();
}

TEST(full_cancel_and_partial_cut_use_different_terminal_sample_boundaries)
{
    M_Begin();
    for (int32_t kind = 0; kind < 2; kind++) {
        for (int32_t i = 0; i < 5; i++) {
            LaserPool_Reset();
            LASER_SPAWN spawn = kind == 0 ? M_Line() : M_Beam();
            spawn.length = m_CutLengths[i];
            spawn.max_length = m_CutLengths[i];
            LASER *laser = M_Spawn(&spawn);
            CHECK_EQ_INT(
                Laser_Cancel(laser, false, false), m_FullCancelCounts[i]);
            CHECK_EQ_INT(laser->state, LASER_REMOVED);
            LaserPool_Reset();
            laser = M_Spawn(&spawn);
            CHECK_EQ_INT(
                Laser_CutRect(
                    laser, (VEC3) { 0, 100, 0 }, (VEC3) { 1000, 1000, 0 },
                    false, false),
                kind == 0 ? m_LineCutCounts[i] : m_FullCancelCounts[i]);
        }
    }
    M_End();
}

TEST(line_cut_keeps_initial_and_trailing_runs_in_source_order)
{
    M_Begin();
    LASER_SPAWN spawn = M_Line();
    spawn.length = 160;
    spawn.max_length = 160;
    spawn.speed = 0;
    LASER *const laser = M_Spawn(&spawn);
    CHECK_EQ_INT(Laser_CutCircle(laser, (VEC3) { 56, 100, 0 }, 0, 0, false), 1);
    CHECK_EQ_INT(g_LaserPool->count, 2);
    M_CheckFloat(laser->length, 48);
    const LASER *const child = laser->next;
    M_CheckFloat(child->pos.x, 64);
    M_CheckFloat(child->length, 96);
    CHECK_EQ_INT(child->kind, LASER_LINE);
    M_CheckFloat(child->traveled, 0.01f);
    M_End();
}

TEST(beam_cut_turns_later_retained_runs_into_zero_default_line_requests)
{
    M_Begin();
    LASER_SPAWN spawn = M_Beam();
    spawn.length = 160;
    spawn.max_length = 240;
    spawn.width = 20;
    LASER *const laser = M_Spawn(&spawn);
    CHECK_EQ_INT(Laser_CutCircle(laser, (VEC3) { 56, 100, 0 }, 0, 0, false), 1);
    M_CheckFloat(laser->length, 48);
    CHECK_EQ_INT(g_LaserPool->count, 2);
    const LASER *const child = laser->next;
    CHECK_EQ_INT(child->kind, LASER_LINE);
    M_CheckFloat(child->length, 80);
    M_CheckFloat(child->pos.x, 64);
    M_CheckFloat(child->speed, 8);
    M_CheckFloat(child->spawn.distance, 176);
    CHECK_EQ_INT(child->spawn.sound, 0);
    CHECK_EQ_INT(child->spawn.command_sound, 0);
    M_End();
}

TEST(leading_line_cut_moves_origin_and_discards_short_leftovers)
{
    M_Begin();
    LASER_SPAWN spawn = M_Line();
    spawn.length = 80;
    spawn.max_length = 80;
    spawn.speed = 0;
    LASER *const laser = M_Spawn(&spawn);
    CHECK_EQ_INT(
        Laser_CutRect(
            laser, (VEC3) { 16, 100, 0 }, (VEC3) { 32, 4, 0 }, false, false),
        2);
    M_CheckFloat(laser->pos.x, 32);
    M_CheckFloat(laser->length, 48);
    M_CheckFloat(laser->traveled, 32);
    LaserPool_Reset();
    spawn.length = 32;
    spawn.max_length = 32;
    LASER *const short_laser = M_Spawn(&spawn);
    CHECK_EQ_INT(
        Laser_CutCircle(short_laser, (VEC3) { 8, 100, 0 }, 0, 0, false), 1);
    CHECK_EQ_INT(short_laser->cancelled, 1);
    M_CheckFloat(short_laser->length, 16);
    M_End();
}

TEST(infinite_rectangle_retained_segments_ignore_the_radius_viewport_filter)
{
    M_Begin();
    LASER_SPAWN spawn = M_Beam();
    spawn.pos.x = -250;
    spawn.length = 80;
    spawn.max_length = 80;
    LASER *laser = M_Spawn(&spawn);
    CHECK_EQ_INT(
        Laser_CutCircle(laser, (VEC3) { -242, 100, 0 }, 0, 0, false), 1);
    CHECK_EQ_INT(g_LaserPool->count, 1);
    M_CheckFloat(laser->length, 0);
    LaserPool_Reset();
    laser = M_Spawn(&spawn);
    CHECK_EQ_INT(
        Laser_CutRect(
            laser, (VEC3) { -242, 100, 0 }, (VEC3) { 0, 0, 0 }, false, false),
        1);
    CHECK_EQ_INT(g_LaserPool->count, 2);
    M_CheckFloat(laser->next->pos.x, -234);
    M_End();
}

TEST(protection_filters_spare_countdown_lines_and_flagged_beams)
{
    M_Begin();
    LASER_SPAWN spawn = M_Line();
    M_Command(&spawn, 0, BULLET_FLAG_COUNTDOWN, 0, 0, 3, 0, false);
    LASER *const line = M_Spawn(&spawn);
    M_Run(1);
    CHECK_EQ_INT(Laser_Cancel(line, false, true), 0);
    CHECK_EQ_INT(line->state, LASER_ON);
    CHECK_EQ_INT(Laser_CutCircle(line, line->pos, 100, 0, true), 0);
    CHECK_EQ_INT(
        Laser_CutRect(line, line->pos, (VEC3) { 100, 100, 0 }, false, true), 0);
    spawn = M_Beam();
    spawn.flags = LASER_BEAM_PROTECTED;
    LASER *const beam = M_Spawn(&spawn);
    CHECK_EQ_INT(Laser_Cancel(beam, false, true), 0);
    CHECK_EQ_INT(Laser_CutCircle(beam, beam->pos, 100, 0, true), 0);
    CHECK_EQ_INT(Laser_Cancel(beam, false, false), 3);
    M_End();
}

TEST(cancel_items_and_radius_retaliation_use_the_neighbor_owners)
{
    M_Begin();
    M_Items();
    LASER_SPAWN spawn = M_Line();
    spawn.length = 64;
    spawn.max_length = 64;
    LASER *const laser = M_Spawn(&spawn);
    CHECK_EQ_INT(Laser_Cancel(laser, true, false), 3);
    CHECK_EQ_INT(g_ItemPool->cancel_count, 3);
    LaserPool_Reset();
    LASER *const cut = M_Spawn(&spawn);
    CHECK_EQ_INT(
        Laser_CutCircle(
            cut, (VEC3) { 8, 100, 0 }, 0, LASER_CLEAR_RETALIATION, false),
        1);
    CHECK_EQ_INT(m_Shots.bullets[0].state, PLAYER_BULLET_FLYING);
    CHECK(m_Shots.bullets[0].shot == &m_Shots.retaliation_shot);
    // Retaliation starts one velocity step behind the canceled sample.
    M_CheckFloat(m_Shots.bullets[0].motion.pos.x, 20);
    M_CheckFloat(m_Shots.bullets[0].motion.angle, MATH_PI);
    CHECK(Anm_Find(m_Shots.bullets[0].vm) != nullptr);
    M_End();
}

TEST(unordered_radius_hits_cancel_and_retaliate_but_beam_drops_stay_ordered)
{
    M_Begin();
    M_Items();
    LASER_SPAWN spawn = M_Beam();
    spawn.length = 32;
    spawn.max_length = 32;
    LASER *const laser = M_Spawn(&spawn);
    CHECK_EQ_INT(
        Laser_CutCircle(
            laser, (VEC3) { NAN, NAN, 0 }, 0,
            LASER_CLEAR_ITEMS | LASER_CLEAR_RETALIATION, false),
        1);
    CHECK_EQ_INT(g_ItemPool->cancel_count, 0);
    CHECK_EQ_INT(m_Shots.bullets[0].state, PLAYER_BULLET_FLYING);
    LaserPool_Reset();
    spawn = M_Line();
    spawn.length = 32;
    spawn.max_length = 32;
    LASER *const line = M_Spawn(&spawn);
    CHECK_EQ_INT(
        Laser_CutCircle(
            line, (VEC3) { NAN, NAN, 0 }, 0, LASER_CLEAR_ITEMS, false),
        2);
    CHECK_EQ_INT(g_ItemPool->cancel_count, 2);
    M_End();
}

TEST(full_clear_preserves_effect_z_while_partial_cuts_force_zero)
{
    M_Begin();
    LASER_SPAWN spawn = M_Line();
    spawn.pos.z = 7;
    LASER *laser = M_Spawn(&spawn);
    Laser_Cancel(laser, false, false);
    Anm_UpdatePrimary();
    const ANM_VM *effect = Anm_GetLayer(22);
    CHECK(effect != nullptr);
    M_CheckFloat(effect->pos_offset.z, 7);
    Anm_RemoveFile(BULLET_ANM_SLOT);
    Anm_UpdatePrimary();
    LaserPool_Reset();
    laser = M_Spawn(&spawn);
    Laser_CutRect(laser, spawn.pos, (VEC3) { 100, 100, 0 }, false, false);
    Anm_UpdatePrimary();
    effect = Anm_GetLayer(22);
    CHECK(effect != nullptr);
    M_CheckFloat(effect->pos_offset.z, 0);
    M_End();
}

TEST(partial_clear_defers_deletion_until_the_next_manager_update)
{
    M_Begin();
    LASER_SPAWN spawn = M_Line();
    LASER *const laser = M_Spawn(&spawn);
    const int32_t id = laser->id;
    CHECK_EQ_INT(
        Laser_CutCircle(laser, (VEC3) { 0, 100, 0 }, 100, 0, false), 2);
    CHECK_EQ_INT(laser->cancelled, 1);
    CHECK(LaserPool_Find(id) == laser);
    M_Run(1);
    CHECK(LaserPool_Find(id) == nullptr);
    M_End();
}

TEST(public_pool_clear_forms_walk_live_objects_and_skip_already_removed_ones)
{
    M_Begin();
    LASER_SPAWN spawn = M_Line();
    M_Items();
    LASER *const first = M_Spawn(&spawn);
    LASER *const second = M_Spawn(&spawn);
    CHECK_EQ_INT(LaserPool_Cancel(first->id), 1);
    CHECK_EQ_INT(LaserPool_CancelToItems(second->id), 1);
    CHECK_EQ_INT(g_ItemPool->cancel_count, 1);
    LaserPool_CancelAll();
    LaserPool_CancelAllToItems();
    M_Run(1);
    CHECK_EQ_INT(g_LaserPool->count, 0);
    M_Spawn(&spawn);
    CHECK_EQ_INT(
        LaserPool_CutRect((VEC3) { 0, 100, 0 }, (VEC3) { 1000, 1000, 0 }), 2);
    M_Run(1);
    M_Spawn(&spawn);
    CHECK_EQ_INT(LaserPool_CutCircleToItems((VEC3) { 0, 100, 0 }, 1000), 2);
    M_Run(1);
    M_Spawn(&spawn);
    CHECK_EQ_INT(
        LaserPool_CutRectToItems(
            (VEC3) { 0, 100, 0 }, (VEC3) { 1000, 1000, 0 }),
        2);
    M_Run(1);
    M_Spawn(&spawn);
    CHECK_EQ_INT(LaserPool_CutCircle((VEC3) { 0, 100, 0 }, 1000), 2);
    M_Run(1);
    CHECK_EQ_INT(g_LaserPool->count, 0);
    M_End();
}

TEST(probe_circle_uses_rotated_radius_boxes_and_ordered_rejection)
{
    M_Begin();
    LASER_SPAWN spawn = M_Line();
    LASER *const laser = M_Spawn(&spawn);
    CHECK_EQ_INT(Laser_ProbeCircle(laser, (VEC3) { 16, 100, 0 }, 0), 2);
    CHECK_EQ_INT(Laser_ProbeCircle(laser, (VEC3) { 16, 105, 0 }, 0), 0);
    CHECK_EQ_INT(Laser_ProbeCircle(laser, (VEC3) { 16, 105, 0 }, 1), 2);
    CHECK_EQ_INT(Laser_ProbeCircle(laser, (VEC3) { NAN, NAN, 0 }, 0), 2);
    Laser_SetAngle(laser, MATH_HALF_PI);
    CHECK_EQ_INT(Laser_ProbeCircle(laser, (VEC3) { 0, 116, 0 }, 0), 2);
    M_End();
}

TEST(waiting_aim_steers_or_warns_with_player_overlap)
{
    M_Begin();
    LASER_SPAWN spawn = M_Beam();
    spawn.wait_frames = 200;
    spawn.angle = 0.25f;
    LASER *const laser = M_Spawn(&spawn);
    Laser_SetAngle(laser, 0);
    LaserPool_AdjustWaitingAim(0);
    M_CheckFloat(laser->angle, 0.25f * 0.1f);
    // The fifth step shows the float rounding of the product.
    for (int32_t i = 0; i < 4; i++) {
        LaserPool_AdjustWaitingAim(0);
    }
    M_CheckFloat(laser->angle, 0x1.a35698p-4f);
    CHECK(!laser->sprite.use_color2);
    M_SetVector(&m_PlayerPos, 20, 100, 0);
    LaserPool_AdjustWaitingAim(0);
    CHECK(laser->sprite.use_color2);
    CHECK_EQ_INT(laser->sprite.color2, 0xffff4040);
    M_End();
}

TEST(waiting_aim_uses_full_small_difference_and_sixty_frame_warning)
{
    M_Begin();
    LASER_SPAWN spawn = M_Beam();
    spawn.wait_frames = 60;
    spawn.angle = 0.01f;
    LASER *const warning = M_Spawn(&spawn);
    Laser_SetAngle(warning, 0);
    LaserPool_AdjustWaitingAim(0);
    CHECK(warning->sprite.use_color2);
    LaserPool_Reset();
    spawn.wait_frames = 200;
    LASER *const small = M_Spawn(&spawn);
    Laser_SetAngle(small, 0);
    LaserPool_AdjustWaitingAim(0);
    M_CheckFloat(small->angle, 0.01f);
    M_End();
}

TEST(draws_body_and_flare_in_spawn_order_with_stable_generation_ids)
{
    M_Begin();
    LASER_SPAWN spawn = M_Beam();
    LASER *const first = M_Spawn(&spawn);
    LASER *const second = M_Spawn(&spawn);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 4);
    CHECK_EQ_INT(
        GfxRecorder_QuadId(0) >> 32, first->sprite.presentation_generation);
    CHECK_EQ_INT(
        GfxRecorder_QuadId(1) >> 32, first->flare.presentation_generation);
    CHECK_EQ_INT(
        GfxRecorder_QuadId(2) >> 32, second->sprite.presentation_generation);
    CHECK_EQ_INT(
        GfxRecorder_QuadId(3) >> 32, second->flare.presentation_generation);
    M_End();
}

static void M_Retail(
    const LASER_KIND kind, const int32_t first, const int32_t last)
{
    CHECK(Result_Log(Th11Data_MountRetail(), LOG_LEVEL_ERROR));
    GfxRecorder_Start();
    M_Init();
    CHECK(Result_Log(LaserPool_Register(&m_Input), LOG_LEVEL_ERROR));
    LaserPool_SetEnabled(true);
    uint32_t generations[BULLET_TYPE_COUNT] = {};
    bool drawn[BULLET_TYPE_COUNT] = {};
    for (int32_t type = first; type < last; type++) {
        LASER_SPAWN spawn = kind == LASER_LINE ? M_Line() : M_Beam();
        spawn.type = (int16_t)type;
        spawn.pos.x = (float)((type - first) * 20 - 100);
        spawn.angle = MATH_HALF_PI;
        spawn.width = 12;
        spawn.length = 32;
        spawn.max_length = 32;
        spawn.distance = 64;
        LASER *const laser = M_Spawn(&spawn);
        generations[type] = laser->sprite.presentation_generation;
        CHECK(laser->sprite.sprite_data != nullptr);
        CHECK(laser->flare.sprite_data != nullptr);
    }
    for (int32_t frame = 0; frame < 40; frame++) {
        M_Run(1);
        Anm_UpdatePrimary();
        M_Draw();
        for (int32_t type = first; type < last; type++) {
            drawn[type] |= M_WasDrawn(generations[type]);
        }
    }
    for (int32_t type = first; type < last; type++) {
        CHECK(drawn[type]);
    }
    CHECK_EQ_INT(g_LaserPool->count, 0);
    printf(
        "  real laser resources: kind=%d types=%d..%d drawn_ticks=40\n", kind,
        first, last - 1);
    M_End();
}

TEST(retail_small_line_types_draw_and_finish_lifetime)
{
    M_Retail(LASER_LINE, 0, 12);
}

TEST(retail_large_line_types_draw_and_finish_lifetime)
{
    M_Retail(LASER_LINE, 12, 23);
}

TEST(retail_extended_line_types_draw_and_finish_lifetime)
{
    M_Retail(LASER_LINE, 23, 29);
}

TEST(retail_small_beam_types_draw_and_finish_lifetime)
{
    M_Retail(LASER_BEAM, 0, 12);
}

TEST(retail_large_beam_types_draw_and_finish_lifetime)
{
    M_Retail(LASER_BEAM, 12, 23);
}

TEST(retail_extended_beam_types_draw_and_finish_lifetime)
{
    M_Retail(LASER_BEAM, 23, 29);
}
