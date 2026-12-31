#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th11/th11_anm_builder.h"
#include "tests/th11/th11_data.h"
#include "th11/angle.h"
#include "th11/anm.h"
#include "th11/bomb.h"
#include "th11/bullet_pool.h"
#include "th11/chain.h"
#include "th11/game_time.h"
#include "th11/gui.h"
#include "th11/item_pool.h"
#include "th11/laser_pool.h"
#include "th11/playfield.h"
#include "th11/random.h"
#include "th11/render.h"
#include "th11/session.h"
#include "th11/sound.h"
#include "th11/stage.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/gfx.h"
#include "core/math/common.h"

#include <math.h>
#include <string.h>

static const TH11_DATA_FILE m_Version = { "th11_0100a.ver", "0100a" };

static const char *const m_ShotFiles[] = {
    "pl00a.sht", "pl00b.sht", "pl00c.sht",
    "pl01a.sht", "pl01b.sht", "pl01c.sht",
};

static const int32_t m_PatchouliScripts[] = { 48, 50, 52, 54, 56 };

static const uint32_t m_MeshPointCount[] = { 10000, 7 };

static const BOMB_STRATEGY *const m_Strategies[] = {
    &g_BombYukari, &g_BombSuika,     &g_BombAya,
    &g_BombAlice,  &g_BombPatchouli, &g_BombNitori,
};

static ANM_BUILDER m_Builder;
static SHOT_TYPE m_Type;
static SHOT_LIST m_Lists[45];
static PLAYER_MOVEMENT m_Movement;
static PLAYER_SHOTS m_Shots;
static ANM_VM m_Primary;
static BOMB_INPUT m_Input;
static BULLET_INPUT m_BulletInput;
static LASER_INPUT m_LaserInput;
static ITEM_PLAYER m_ItemInput;
// Keeps the items from being collected.
static const int32_t m_ItemMode = PLAYER_MODE_DYING;
static uint32_t m_PlayerFlags;
static bool m_SpellActive;
static int32_t m_PlayerMode;
static int32_t m_SpellAge;
static int32_t m_SpellId;
static int32_t m_Guard;
static int32_t m_GuardCalls;
static int32_t m_Captures;
static uint32_t m_Count;
static int32_t m_Collisions;
static VEC3 m_Min;
static VEC3 m_Max;
static VEC3 m_HalfSize;
static char *m_Directory;
static bool m_MutateSpell;
static int32_t m_ClearCalls;
static VEC3 m_ClearPositions[32];
static float m_ClearRadii[32];
static bool m_ClearItems[32];
static int32_t m_ClearKinds[32];
static int32_t m_ExpectedBullet;
static LASER *m_ExpectedLaser;

static void M_SetFlags(const uint32_t clear, const uint32_t set)
{
    m_PlayerFlags = (m_PlayerFlags & ~clear) | set;
}

static void M_SetMode(const PLAYER_MODE mode)
{
    m_PlayerMode = mode;
}

static void M_SetGuard(const int32_t frames)
{
    m_Guard = frames;
    m_GuardCalls++;
}

static void M_LoseCapture(void)
{
    CHECK(g_Bomb->running);
    m_Captures++;
}

static void M_CountBomb(void)
{
    m_Count++;
}

static void M_Clear(
    const VEC3 pos, const float radius, const bool items, const int32_t kind)
{
    if (m_ExpectedBullet >= 0) {
        CHECK_EQ_INT(
            g_BulletPool->bullets[m_ExpectedBullet].state, BULLET_CANCELLED);
        m_ExpectedBullet = -1;
    }
    if (m_ExpectedLaser != nullptr) {
        CHECK_EQ_INT(m_ExpectedLaser->state, LASER_ON);
    }
    if (m_ClearCalls < 32) {
        m_ClearPositions[m_ClearCalls] = pos;
        m_ClearRadii[m_ClearCalls] = radius;
        m_ClearItems[m_ClearCalls] = items;
        m_ClearKinds[m_ClearCalls] = kind;
    }
    m_ClearCalls++;
    if (m_MutateSpell) {
        m_SpellActive = !m_SpellActive;
        m_SpellId = 158;
    }
}

static void M_ClearRadius(const VEC3 pos, const float radius, const bool items)
{
    M_Clear(pos, radius, items, 0);
}

static void M_ClearRetaliation(
    const VEC3 pos, const float radius, const bool items)
{
    M_Clear(pos, radius, items, 1);
}

static void M_ClearBand(const VEC3 pos, const float radius, const bool items)
{
    M_Clear(pos, radius, items, 2);
}

static int32_t M_CheckCircle(const VEC3 pos, const float radius)
{
    return 0;
}

static int32_t M_CheckRectangle(const VEC3 pos, const VEC2 size)
{
    return 0;
}

static void M_Collision(void)
{
    m_Collisions++;
}

static void M_Put32(
    uint8_t *const bytes, const int32_t offset, const int32_t value)
{
    memcpy(bytes + offset, &value, sizeof(value));
}

static void M_WriteStage(void)
{
    uint8_t bytes[0xb0] = {};
    M_Put32(bytes, 4, 0x90);
    M_Put32(bytes, 8, 0xa0);
    memcpy(bytes + 0x10, "text.anm", 9);
    M_Put32(bytes, 0x90, -1);
    const int16_t size = 8;
    memcpy(bytes + 0xa6, &size, sizeof(size));
    M_Put32(bytes, 0xa8, -1);
    Th11Data_WriteFile(m_Directory, "stage01.std", bytes, sizeof(bytes));
}

static uint32_t M_Bits(const float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static void M_WriteAnimations(const char *const path, const bool bullets)
{
    AnmBuilder_Init(&m_Builder);
    const int32_t chunks = bullets ? 2 : 1;
    for (int32_t chunk = 0; chunk < chunks; chunk++) {
        ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&m_Builder, 512, 16, "@");
        for (int32_t sprite = chunk * 200; sprite < (chunk + 1) * 200;
             sprite++) {
            AnmBuilder_AddSprite(anm, sprite, 0, 0, 8, 8);
        }
        const int32_t limit = bullets ? 194 : 83;
        for (int32_t script = chunk * 100;
             script < (chunk + 1) * 100 && script < limit; script++) {
            const int32_t index = AnmBuilder_BeginScript(anm, script);
            const uint32_t zero = 0;
            const uint32_t alpha = 255;
            AnmBuilder_Instr(anm, index, 3, 0, 0, &zero, 1);
            AnmBuilder_Instr(anm, index, 51, 0, 0, &alpha, 1);
            if (!bullets) {
                if (script == 81 || script == 82) {
                    AnmBuilder_Instr(anm, index, 6, 0, 1, m_MeshPointCount, 2);
                }
                const uint32_t scale[] = { M_Bits(12), M_Bits(40) };
                AnmBuilder_Instr(anm, index, 50, 0, 0, scale, 2);
                if (script == 37) {
                    const uint32_t points = 9;
                    AnmBuilder_Instr(anm, index, 84, 0, 0, &points, 1);
                    const uint32_t count[] = { 10000, 9 };
                    const uint32_t phase[] = { 10001, 2 };
                    AnmBuilder_Instr(anm, index, 6, 0, 1, count, 2);
                    AnmBuilder_Instr(anm, index, 6, 0, 1, phase, 2);
                }
                AnmBuilder_Instr(anm, index, 1, 1000, 0, nullptr, 0);
            } else {
                AnmBuilder_Instr(anm, index, 63, 0, 0, nullptr, 0);
                const uint32_t cancel = 1;
                AnmBuilder_Instr(anm, index, 64, 0, 0, &cancel, 1);
                AnmBuilder_Instr(anm, index, 1, 4, 0, nullptr, 0);
                const uint32_t fly = 2;
                AnmBuilder_Instr(anm, index, 64, 0, 0, &fly, 1);
                AnmBuilder_Instr(anm, index, 63, 0, 0, nullptr, 0);
            }
            AnmBuilder_End(anm, index);
        }
    }
    AnmBuilder_WriteFile(&m_Builder, m_Directory, path);
}

static void M_Init(const int32_t selection)
{
    Chain_Init();
    Session_Reset();
    Session_SetCharacter(selection / 3);
    Session_SetPartner(selection % 3);
    Sound_Reset();
    GameTime_Resume();
    Random_Seed(123);
    Random_SeedEffects(456);
    Anm_Init(&g_HeapAllocator);
    Render_Reset();
    Render_Select(RENDER_STAGE_PLAY_AREA);
    Anm_ResetDrawState();
    m_PlayerFlags = 0;
    m_PlayerMode = 1;
    m_SpellActive = false;
    m_SpellAge = 0;
    m_SpellId = 0;
    m_Guard = 0;
    m_GuardCalls = 0;
    m_Captures = 0;
    m_Count = 0;
    m_Collisions = 0;
    m_MutateSpell = false;
    m_ClearCalls = 0;
    m_ExpectedBullet = -1;
    m_ExpectedLaser = nullptr;
    memset(&m_Input, 0, sizeof(m_Input));
    memset(&m_BulletInput, 0, sizeof(m_BulletInput));
    memset(&m_LaserInput, 0, sizeof(m_LaserInput));
    memset(&m_ItemInput, 0, sizeof(m_ItemInput));
    memset(&m_Primary, 0, sizeof(m_Primary));
}

static void M_Register(void)
{
    Anm_StartScript(&m_Primary, PLAYER_ANM_SLOT, 0);
    CHECK(Result_Log(
        Player_CreateMovement(&m_Movement, &m_Type, &m_Primary),
        LOG_LEVEL_ERROR));
    CHECK(
        Result_Log(Player_CreateShots(&m_Shots, &m_Movement), LOG_LEVEL_ERROR));
    Player_SetMovementPosition(&m_Movement, (PLAYER_POINT) { 0, 38400 });
    memset(&m_Input, 0, sizeof(m_Input));
    m_Input.movement = &m_Movement;
    m_Input.shots = &m_Shots;
    m_Input.player_flags = &m_PlayerFlags;
    m_Input.player_mode = &m_PlayerMode;
    m_Input.spell_active = &m_SpellActive;
    m_Input.spell_age = &m_SpellAge;
    m_Input.spell_id = &m_SpellId;
    m_Input.set_player_flags = M_SetFlags;
    m_Input.set_player_mode = M_SetMode;
    m_Input.set_invulnerable_frames = M_SetGuard;
    m_Input.lose_capture = M_LoseCapture;
    m_Input.count_bomb = M_CountBomb;
    m_Input.clear_enemies_in_radius = M_ClearRadius;
    m_Input.clear_enemies_with_retaliation = M_ClearRetaliation;
    m_Input.clear_enemies_in_band = M_ClearBand;
    memset(&m_BulletInput, 0, sizeof(m_BulletInput));
    m_BulletInput.player_pos = &m_Movement.pos;
    m_BulletInput.check_circle = M_CheckCircle;
    m_BulletInput.check_rectangle = M_CheckRectangle;
    m_BulletInput.spell_active = &m_SpellActive;
    m_BulletInput.spell_id = &m_SpellId;
    CHECK(Result_Log(BulletPool_Register(&m_BulletInput), LOG_LEVEL_ERROR));
    memset(&m_LaserInput, 0, sizeof(m_LaserInput));
    m_LaserInput.shots = &m_Shots;
    m_LaserInput.player_pos = &m_Movement.pos;
    m_LaserInput.player_half_size = &m_HalfSize;
    m_LaserInput.player_flags = &m_PlayerFlags;
    m_LaserInput.player_mode = &m_PlayerMode;
    m_LaserInput.invulnerable_frames = &m_Guard;
    m_LaserInput.begin_collision = M_Collision;
    CHECK(Result_Log(LaserPool_Register(&m_LaserInput), LOG_LEVEL_ERROR));
    memset(&m_Min, 0, sizeof(m_Min));
    m_Min.x = -1;
    m_Min.y = -1;
    memset(&m_Max, 0, sizeof(m_Max));
    m_Max.x = 1;
    m_Max.y = 1;
    memset(&m_ItemInput, 0, sizeof(m_ItemInput));
    m_ItemInput.collect_min = &m_Min;
    m_ItemInput.collect_max = &m_Max;
    m_ItemInput.attract_min = &m_Min;
    m_ItemInput.attract_max = &m_Max;
    m_ItemInput.focused_min = &m_Min;
    m_ItemInput.focused_max = &m_Max;
    m_ItemInput.mode = &m_ItemMode;
    m_ItemInput.attraction_speed = 8;
    CHECK(Result_Log(
        ItemPool_Register(&m_Movement, &m_ItemInput), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Bomb_Register(&m_Input), LOG_LEVEL_ERROR));
}

static void M_Begin(const int32_t selection)
{
    m_Directory = TestDir_Prepare("bomb");
    Th11Data_WriteArchive(m_Directory, &m_Version, 1);
    M_WriteAnimations("player.anm", false);
    M_WriteAnimations("text.anm", false);
    M_WriteAnimations("bullet.anm", true);
    M_WriteStage();
    GfxRecorder_Start();
    CHECK(Result_Log(Th11Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    M_Init(selection);
    CHECK(Result_Log(Anm_Load(PLAYER_ANM_SLOT, "player.anm"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Anm_Load(0, "text.anm"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Anm_Load(BULLET_ANM_SLOT, "bullet.anm"), LOG_LEVEL_ERROR));
    memset(&m_Type, 0, sizeof(m_Type));
    memset(m_Lists, 0, sizeof(m_Lists));
    m_Type.speed = 4;
    m_Type.speed_focused = 2;
    m_Type.speed_diagonal = 3;
    m_Type.speed_diagonal_focused = 1;
    m_Type.power_levels = 8;
    m_Type.power_unit = 20;
    m_Type.list_count = selection == 4 ? 45 : 18;
    m_Type.lists = m_Lists;
    M_Register();
}

static void M_End(void)
{
    Bomb_Remove();
    LaserPool_Remove();
    BulletPool_Remove();
    ItemPool_Remove();
    Stage_Remove();
    Gui_EndStage(false);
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

static void M_Draw(void)
{
    Gfx_BeginTick((GFX_COLOR) {});
    Render_Select(RENDER_STAGE_PLAY_AREA);
    Anm_ResetDrawState();
    const ANM_DRAW draw = *Render_GetDraw();
    for (int32_t layer = 0; layer < ANM_LAYER_COUNT; layer++) {
        Anm_DrawLayer(layer, &draw);
    }
    Gfx_EndTick();
}

static void M_Tick(void)
{
    CHECK_EQ_INT(Chain_RunCalc(), CHAIN_RUN_CONTINUE);
    Anm_UpdatePrimary();
    M_Draw();
}

static void M_Run(const int32_t frames)
{
    for (int32_t i = 0; i < frames; i++) {
        M_Tick();
    }
}

static void M_StopVm(void)
{
    ANM_ID id = g_Bomb->vm;
    Anm_Remove(&id);
    Anm_UpdatePrimary();
    M_Tick();
}

static void M_FireBullet(
    const VEC3 pos, const float angle, const int32_t countdown)
{
    BULLET_SHOOTER shooter;
    BulletPool_ResetShooter(&shooter);
    shooter.pos = pos;
    shooter.aim = BULLET_AIM_FAN;
    shooter.speed1 = 0;
    shooter.angle1 = angle;
    shooter.flags = 0;
    shooter.bullet_sound = -1;
    if (countdown != 0) {
        shooter.commands[0] = (BULLET_COMMAND) {
            .flag = BULLET_FLAG_COUNTDOWN,
            .frames = countdown,
        };
    }
    BulletPool_FirePattern(&shooter);
}

static LASER *M_FireLaser(const VEC3 pos)
{
    const LASER_SPAWN spawn = {
        .kind = LASER_LINE,
        .pos = pos,
        .length = 32,
        .max_length = 32,
        .width = 8,
        .speed = 0,
        .type = 0,
        .color = 0,
        .sound = -1,
        .command_sound = -1,
    };
    const int32_t id = LaserPool_Spawn(&spawn);
    CHECK(id != 0);
    return LaserPool_Find(id);
}

static int32_t M_CountShots(void)
{
    int32_t count = 0;
    for (int32_t i = 0; i < PLAYER_BULLET_COUNT; i++) {
        count += m_Shots.bullets[i].state != PLAYER_BULLET_FREE;
    }
    return count;
}

static bool M_WasDrawn(const ANM_VM *const vm)
{
    for (int32_t i = 0; i < GfxRecorder_QuadCount(); i++) {
        if ((GfxRecorder_QuadId(i) >> 32) == vm->presentation_generation) {
            const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(i);
            if (quad->vertices[0].position.x != quad->vertices[1].position.x
                || quad->vertices[0].position.y
                    != quad->vertices[1].position.y) {
                return true;
            }
        }
    }
    return false;
}

static void M_CheckTwoColumnMesh(const bool alternate)
{
    M_Begin(0);
    MESH mesh;
    CHECK(Result_Ignore(Mesh_Create(&mesh, 3, 2, alternate)));
    Mesh_Reset(&mesh, -50, 80, 100, 50);
    ANM_VM *const first = Anm_Find(mesh.ids[0]);
    ANM_VM *const second = Anm_Find(mesh.ids[1]);
    CHECK(first != nullptr && second != nullptr);
    CHECK_EQ_INT(first->draw_mode, ANM_DRAW_MODE_UNROTATED);
    CHECK_EQ_INT(second->draw_mode, ANM_DRAW_MODE_UNROTATED);
    CHECK_EQ_INT(first->int_vars[0], alternate ? 2 : 7);
    CHECK_EQ_INT(second->int_vars[0], alternate ? 2 : 7);
    Anm_UpdatePrimary();
    M_Draw();
    CHECK(M_WasDrawn(first));
    CHECK(M_WasDrawn(second));
    CHECK(first->draw_arg == &mesh && second->draw_arg == &mesh);
    CHECK(first->strip[2].pos.y == mesh.positions[1].y);
    CHECK(second->strip[2].pos.x == mesh.positions[3].x);
    Mesh_Destroy(&mesh);
    CHECK(first->on_draw == nullptr && second->on_draw == nullptr);
    CHECK(first->draw_arg == nullptr && second->draw_arg == nullptr);
    CHECK(first->removing && second->removing);
    M_End();
}

TEST(two_column_normal_mesh_keeps_its_script_count_and_draws_quads)
{
    M_CheckTwoColumnMesh(false);
}

TEST(two_column_alternate_mesh_sets_count_and_draws_quads)
{
    M_CheckTwoColumnMesh(true);
}

TEST(registration_requires_live_facts_callbacks_and_resources)
{
    M_Begin(0);
    Bomb_Remove();
    CHECK(!Result_Ignore(Bomb_Register(nullptr)));
    BOMB_INPUT input = m_Input;
    input.spell_active = nullptr;
    CHECK(!Result_Ignore(Bomb_Register(&input)));
    input = m_Input;
    input.count_bomb = nullptr;
    CHECK(!Result_Ignore(Bomb_Register(&input)));
    input = m_Input;
    input.clear_enemies_with_retaliation = nullptr;
    CHECK(!Result_Ignore(Bomb_Register(&input)));
    input = m_Input;
    input.shots = nullptr;
    CHECK(!Result_Ignore(Bomb_Register(&input)));
    Anm_Free(PLAYER_ANM_SLOT);
    CHECK(!Result_Ignore(Bomb_Register(&m_Input)));
    CHECK(!g_Bomb->running);
    M_End();
}

TEST(inactive_and_terminal_calc_do_not_advance_the_special_timer)
{
    M_Begin(1);
    M_Run(3);
    CHECK_EQ_INT(g_Bomb->timer.current, 0);
    CHECK_EQ_INT(Bomb_Start(), BOMB_STARTED);
    M_Run(3);
    CHECK_EQ_INT(g_Bomb->timer.current, 3);
    M_StopVm();
    CHECK(!g_Bomb->running);
    CHECK_EQ_INT(g_Bomb->timer.current, 3);
    M_Run(3);
    CHECK_EQ_INT(g_Bomb->timer.current, 3);
    CHECK_EQ_INT(m_Guard, 40);
    M_End();
}

TEST(start_counts_from_0_with_no_previous_frame)
{
    M_Begin(1);
    M_Run(3);
    CHECK_EQ_INT(Bomb_Start(), BOMB_STARTED);
    CHECK_EQ_INT(g_Bomb->timer.current, 0);
    CHECK_EQ_INT(g_Bomb->timer.previous, -1);
    CHECK(g_Bomb->timer.elapsed == 0.0f);
    M_Run(1);
    CHECK_EQ_INT(g_Bomb->timer.current, 1);
    CHECK_EQ_INT(g_Bomb->timer.previous, 0);
    M_End();
}

TEST(busy_start_preserves_every_live_resource_and_common_effect)
{
    M_Begin(2);
    m_SpellActive = true;
    m_SpellAge = 60;
    CHECK_EQ_INT(Bomb_Start(), BOMB_STARTED);
    CHECK(g_Bomb->late_in_card);
    const ANM_ID id = g_Bomb->vm;
    const ANM_ID row = g_Bomb->mesh.ids[0];
    const uint32_t generated = g_Random->generated;
    M_Run(1);
    m_SpellAge = 0;
    const int32_t timer = g_Bomb->timer.current;
    CHECK_EQ_INT(Bomb_Start(), BOMB_BUSY);
    CHECK_EQ_INT(g_Bomb->vm, id);
    CHECK_EQ_INT(g_Bomb->mesh.ids[0], row);
    CHECK_EQ_INT(g_Bomb->timer.current, timer);
    CHECK_EQ_INT(m_Count, 1);
    CHECK_EQ_INT(m_Captures, 1);
    CHECK(g_Random->generated >= generated);
    CHECK(g_Bomb->late_in_card);
    M_End();
}

TEST(yukari_resets_the_real_primary_and_previous_movement_step)
{
    M_Begin(0);
    m_Primary.int_vars[4] = 77;
    m_Primary.rotation.z = 2;
    m_Primary.pos_offset = (VEC3) { 50, 60, 0 };
    m_Primary.layer = 22;
    m_Movement.previous_step = (PLAYER_POINT) { 12, 34 };
    m_Count = UINT32_MAX;
    CHECK_EQ_INT(Bomb_Start(), BOMB_STARTED);
    CHECK_EQ_INT(m_Count, 0);
    CHECK_EQ_INT(m_Primary.script_index, 26);
    CHECK_EQ_INT(m_Primary.int_vars[4], 0);
    CHECK(m_Primary.rotation.z == 0);
    CHECK(m_Primary.pos_offset.x == 50 && m_Primary.pos_offset.y == 60);
    CHECK_EQ_INT(m_Movement.previous_step.x, 0);
    CHECK_EQ_INT(m_Movement.previous_step.y, 0);
    CHECK_EQ_INT(m_PlayerFlags, 2);
    CHECK(g_Bomb->pos.x == 0 && g_Bomb->pos.y == 224);
    CHECK(!Anm_Find(g_Bomb->vm)->game_random);
    CHECK_EQ_INT(Anm_Find(g_Bomb->auxiliary_vm)->script_index, 36);
    m_Movement.previous_step = (PLAYER_POINT) { -8, 9 };
    M_StopVm();
    CHECK_EQ_INT(m_Primary.script_index, 0);
    CHECK_EQ_INT(m_Movement.previous_step.x, 0);
    CHECK_EQ_INT(m_Movement.previous_step.y, 0);
    CHECK_EQ_INT(m_PlayerFlags, 0);
    CHECK_EQ_INT(m_Guard, 40);
    M_End();
}

TEST(yukari_pulses_only_at_frame_180_then_clears_before_growing)
{
    M_Begin(0);
    CHECK_EQ_INT(Bomb_Start(), BOMB_STARTED);
    M_Run(180);
    CHECK_EQ_INT(m_ClearCalls, 0);
    CHECK_EQ_INT(m_Shots.damage_sources[0].flags, 0);
    Sound_Reset();
    M_Tick();
    CHECK_EQ_INT(m_ClearCalls, 1);
    CHECK(m_ClearRadii[0] == 32);
    CHECK(g_Bomb->radius == 42);
    CHECK_EQ_INT(m_Shots.damage_sources[0].damage, 50);
    CHECK(
        m_Shots.damage_sources[0].radius == 32
        && m_Shots.damage_sources[0].growth == 10);
    CHECK_EQ_INT(m_Shots.damage_sources[0].lifetime.current, 30);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_SLASH);
    CHECK_EQ_INT(g_SoundEvents->queue[1], SOUND_EFFECT_NEP_00);
    CHECK_EQ_INT(g_SoundEvents->pan_counts[1], -1);
    M_Tick();
    CHECK_EQ_INT(m_Shots.damage_sources[1].flags, 0);
    CHECK(m_ClearRadii[1] == 42 && g_Bomb->radius == 52);
    CHECK_EQ_INT(m_GuardCalls, 0);
    M_End();
}

TEST(suika_clears_fixed_96_and_retaliates_without_item_effects)
{
    M_Begin(1);
    m_SpellActive = true;
    m_SpellId = 158;
    CHECK_EQ_INT(Bomb_Start(), BOMB_STARTED);
    const VEC3 origin = g_Bomb->pos;
    Player_SetMovementPosition(&m_Movement, (PLAYER_POINT) { 8192, 25600 });
    M_FireBullet((VEC3) { 0, 300, 0 }, 0.4f, 0);
    m_ExpectedBullet = 0;
    M_Tick();
    CHECK(g_Bomb->pos.x == origin.x && g_Bomb->pos.y == origin.y);
    CHECK_EQ_INT(m_ClearKinds[0], 1);
    CHECK(m_ClearRadii[0] == 32);
    CHECK(!m_ClearItems[0]);
    CHECK_EQ_INT(M_CountShots(), 1);
    CHECK_EQ_INT(g_ItemPool->next_cancel, 0);
    CHECK_EQ_INT(m_Guard, 40);
    CHECK(Anm_Find(g_Bomb->vm)->game_random);
    M_End();
}

TEST(suika_frame_200_interrupts_once_and_only_its_display_radius_grows)
{
    M_Begin(1);
    CHECK_EQ_INT(Bomb_Start(), BOMB_STARTED);
    M_Run(200);
    CHECK(g_Bomb->radius == 32);
    Sound_Reset();
    M_Tick();
    CHECK(g_Bomb->radius == 42);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_SLASH);
    CHECK_EQ_INT(g_SoundEvents->pan_counts[1], -1);
    CHECK_EQ_INT(m_ClearCalls, 201);
    Sound_Reset();
    M_Tick();
    CHECK(g_Bomb->radius == 52);
    CHECK_EQ_INT(g_SoundEvents->queue[0], -1);
    CHECK(m_ClearRadii[0] == 96 && m_ClearRadii[31] == 96);
    M_End();
}

TEST(suika_lasers_drop_items_when_the_enemy_clear_ends_the_spell)
{
    M_Begin(1);
    m_SpellActive = true;
    m_SpellId = 162;
    CHECK_EQ_INT(Bomb_Start(), BOMB_STARTED);
    LASER *const laser = M_FireLaser((VEC3) { 20, 300, 0 });
    m_MutateSpell = true;
    M_Tick();
    CHECK_EQ_INT(m_ClearKinds[0], 1);
    CHECK(m_ClearRadii[0] == 96);
    CHECK(!m_ClearItems[0]);
    CHECK_EQ_INT(laser->cancelled, 1);
    CHECK(g_ItemPool->next_cancel > 0);
    M_End();
}

TEST(suika_keeps_the_player_invulnerable_on_the_frame_its_vm_ends)
{
    M_Begin(1);
    CHECK_EQ_INT(Bomb_Start(), BOMB_STARTED);
    M_Run(2);
    const int32_t clears = m_ClearCalls;
    m_Guard = 0;
    m_GuardCalls = 0;
    M_StopVm();
    CHECK(!g_Bomb->running);
    CHECK_EQ_INT(m_Guard, 40);
    CHECK_EQ_INT(m_GuardCalls, 1);
    CHECK_EQ_INT(m_ClearCalls, clears);
    M_End();
}

TEST(mesh_rows_publish_their_own_grid_and_release_callbacks)
{
    M_Begin(0);
    MESH first;
    MESH second;
    CHECK(Result_Ignore(Mesh_Create(&first, 3, 4, false)));
    CHECK(Result_Ignore(Mesh_Create(&second, 4, 3, true)));
    Mesh_Reset(&first, -192, 0, 384, 448);
    Mesh_Reset(&second, -60, 0, 120, 128);
    CHECK(first.positions[4].x == 224 && first.positions[4].y == 16);
    CHECK(first.positions[1].y == (float)(16.0f + 448.0f / 3.0f));
    ANM_VM *const a = Anm_Find(first.ids[0]);
    ANM_VM *const b = Anm_Find(second.ids[0]);
    CHECK(a->draw_arg == &first && b->draw_arg == &second);
    CHECK_EQ_INT(a->script_index, 81);
    CHECK_EQ_INT(b->script_index, 82);
    CHECK_EQ_INT(b->layer, 28);
    first.vertices[1].pos.x = 45;
    first.vertices[1].color = COLOR_ARGB(0xff, 0xff, 0x80, 0x80);
    second.vertices[1].pos.y = 63;
    Anm_UpdatePrimary();
    M_Draw();
    CHECK(a->strip[2].pos.x == 45);
    CHECK_EQ_INT(a->strip[2].color, COLOR_ARGB(0xff, 0xff, 0x80, 0x80));
    CHECK(b->strip[2].pos.y == 63);
    CHECK(M_WasDrawn(a));
    CHECK(M_WasDrawn(b));
    bool color_recorded = false;
    for (int32_t i = 0; i < GfxRecorder_QuadCount(); i++) {
        if ((GfxRecorder_QuadId(i) >> 32) == a->presentation_generation) {
            const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(i);
            for (int32_t vertex = 0; vertex < 4; vertex++) {
                if (quad->vertices[vertex].position.x == 45) {
                    CHECK_EQ_INT(quad->vertices[vertex].color.red, 255);
                    CHECK_EQ_INT(quad->vertices[vertex].color.green, 128);
                    CHECK_EQ_INT(quad->vertices[vertex].color.blue, 128);
                    CHECK_EQ_INT(quad->vertices[vertex].color.alpha, 255);
                    color_recorded = true;
                }
            }
        }
    }
    CHECK(color_recorded);
    Mesh_Destroy(&first);
    CHECK(a->on_draw == nullptr && a->draw_arg == nullptr);
    CHECK_EQ_INT(first.rows, 0);
    Mesh_Destroy(&first);
    Mesh_Destroy(&second);
    M_End();
}

TEST(mesh_invalid_dimensions_and_missing_text_leave_empty_storage)
{
    M_Begin(0);
    MESH mesh;
    CHECK(!Result_Ignore(Mesh_Create(&mesh, 1, 4, false)));
    CHECK_EQ_INT(mesh.rows, 0);
    CHECK(
        mesh.ids == nullptr && mesh.vertices == nullptr
        && mesh.positions == nullptr);
    Anm_Free(0);
    CHECK(!Result_Ignore(Mesh_Create(&mesh, 3, 4, false)));
    CHECK_EQ_INT(mesh.rows, 0);
    M_End();
}

TEST(aya_follows_live_player_and_clears_old_radius_before_scale_snapshot)
{
    M_Begin(2);
    CHECK_EQ_INT(Bomb_Start(), BOMB_STARTED);
    ANM_VM *const vm = Anm_Find(g_Bomb->vm);
    CHECK(vm->on_draw == nullptr && vm->on_update != nullptr);
    Player_SetMovementPosition(&m_Movement, (PLAYER_POINT) { 1280, 25600 });
    M_Tick();
    CHECK(m_ClearRadii[0] == 32);
    CHECK(g_Bomb->radius == 40);
    CHECK(g_Bomb->pos.x == 10 && g_Bomb->pos.y == 200);
    CHECK(vm->pos_offset.x == 234 && vm->pos_offset.y == 216);
    CHECK_EQ_INT(g_Bomb->mesh.rows, 13);
    CHECK_EQ_INT(g_Bomb->mesh.columns, 13);
    CHECK_EQ_INT(g_Bomb->mesh.vertices[0].color >> 24, 0);
    const int32_t center = 6 * 13 + 6;
    CHECK_EQ_INT(g_Bomb->mesh.vertices[center].color, 0xffff4040);
    // Float grid steps leave the center just off axis, so it moves too.
    CHECK(g_Bomb->mesh.positions[center].x == 234.0f - 0x1p-15f);
    CHECK(g_Bomb->mesh.positions[center].y == 216.0f - 0x1p-15f);
    const float shift_x =
        g_Bomb->mesh.positions[center].x - g_Bomb->mesh.vertices[center].pos.x;
    const float shift_y =
        g_Bomb->mesh.positions[center].y - g_Bomb->mesh.vertices[center].pos.y;
    CHECK(shift_x > 45.25f && shift_x < 45.26f);
    CHECK(shift_x == shift_y);
    CHECK(
        g_Bomb->mesh.vertices[center + 1].pos.y
        > g_Bomb->mesh.positions[center + 1].y);
    CHECK_EQ_INT(Bomb_CalcDamage((VEC3) { 50, 200, 0 }, (VEC3) {}), 0);
    CHECK_EQ_INT(Bomb_CalcDamage((VEC3) { 49.99f, 200, 0 }, (VEC3) {}), 17);
    M_StopVm();
    CHECK_EQ_INT(g_Bomb->mesh.rows, 0);
    CHECK_EQ_INT(Bomb_CalcDamage(m_Movement.pos, (VEC3) {}), 0);
    M_End();
}

TEST(aya_damage_compares_against_the_float_squared_radius)
{
    M_Begin(2);
    CHECK_EQ_INT(Bomb_Start(), BOMB_STARTED);
    Player_SetMovementPosition(&m_Movement, (PLAYER_POINT) { 1280, 25600 });
    M_Tick();
    // 40 + 2^-17 squared rounds down in float, onto the target's own
    // distance, so only a float compare leaves the target outside.
    const float radius = 40.0f + 0x1p-17f;
    ANM_VM *const vm = Anm_Find(g_Bomb->vm);
    vm->scale_y = radius;
    M_Tick();
    CHECK(g_Bomb->radius == radius);
    const VEC3 target = { g_Bomb->pos.x + radius, g_Bomb->pos.y, 0 };
    CHECK(radius * radius < (double)radius * radius);
    CHECK_EQ_INT(Bomb_CalcDamage(target, (VEC3) {}), 0);
    M_End();
}

TEST(aya_ring_jitters_after_real_vm_step_and_draws_without_more_randomness)
{
    M_Begin(2);
    CHECK_EQ_INT(Bomb_Start(), BOMB_STARTED);
    ANM_VM *const vm = Anm_Find(g_Bomb->vm);
    RANDOM_STATE expected = *g_Random;
    const float dx0 = (float)(RandomState_F32Signed(&expected) * 8.0);
    const float dy0 = (float)(RandomState_F32Signed(&expected) * 8.0);
    const float dx1 = (float)(RandomState_F32Signed(&expected) * 8.0);
    const float dy1 = (float)(RandomState_F32Signed(&expected) * 8.0);
    for (int32_t i = 4; i < 32; i++) {
        RandomState_F32Signed(&expected);
    }
    const VEC3 base0 = vm->strip[0].pos;
    const VEC3 base1 = vm->strip[1].pos;
    M_Tick();
    CHECK_EQ_INT(g_Random->seed, expected.seed);
    CHECK_EQ_INT(g_Random->generated, expected.generated);
    CHECK(vm->strip[0].pos.x == base0.x + dx0);
    CHECK(vm->strip[0].pos.y == base0.y + dy0);
    CHECK(vm->strip[1].pos.x == base1.x + dx1);
    CHECK(vm->strip[1].pos.y == base1.y + dy1);
    CHECK(vm->strip[16].pos.x == vm->strip[0].pos.x);
    CHECK(vm->strip[17].pos.y == vm->strip[1].pos.y);
    CHECK(vm->strip[16].v == vm->strip[15].v + 0.25f);
    const uint32_t generated = g_Random->generated;
    M_Draw();
    CHECK_EQ_INT(g_Random->generated, generated);
    CHECK(M_WasDrawn(vm));
    M_End();
}

TEST(alice_uses_four_source_jitters_per_column_and_two_vertex_jitters_per_tick)
{
    M_Begin(3);
    RANDOM_STATE expected = *g_Random;
    CHECK_EQ_INT(Bomb_Start(), BOMB_STARTED);
    const MESH *const mesh = &g_Bomb->mesh;
    CHECK_EQ_INT(mesh->rows, 4);
    CHECK_EQ_INT(mesh->columns, 13);
    CHECK(g_Bomb->pos.y == 268);
    const int32_t count = mesh->columns;
    for (int32_t column = 0; column < count; column++) {
        for (int32_t row = 0; row < 4; row++) {
            const float jitter =
                (float)(RandomState_F32Signed(&expected) * 4.0);
            CHECK(
                mesh->positions[row * count + column].x
                == mesh->vertices[row * count + column].pos.x + jitter);
        }
        CHECK_EQ_INT(
            mesh->vertices[count + column].color,
            column == count - 1 //
                ? COLOR_WHITE
                : COLOR_ARGB(0xff, 0xff, 0x80, 0x80));
        CHECK_EQ_INT(
            mesh->vertices[2 * count + column].color,
            column == count - 1 //
                ? COLOR_WHITE
                : COLOR_ARGB(0xff, 0xff, 0x80, 0x80));
    }
    CHECK_EQ_INT(g_Random->seed, expected.seed);
    CHECK_EQ_INT(m_Guard, 120);
    CHECK_EQ_INT(m_Captures, 1);
    CHECK_EQ_INT(m_Count, 1);
    const float first = mesh->positions[count].x
        + (float)(RandomState_F32Signed(&expected) * 8.0);
    const float second = mesh->positions[2 * count].x
        + (float)(RandomState_F32Signed(&expected) * 8.0);
    for (int32_t i = 2; i < (count - 1) * 2; i++) {
        RandomState_F32Signed(&expected);
    }
    M_Tick();
    CHECK(mesh->vertices[count].pos.x == first);
    CHECK(mesh->vertices[2 * count].pos.x == second);
    CHECK_EQ_INT(g_Random->seed, expected.seed);
    CHECK_EQ_INT(m_GuardCalls, 1);
    CHECK_EQ_INT(m_ClearKinds[0], 0);
    CHECK_EQ_INT(m_ClearKinds[1], 2);
    CHECK(m_ClearRadii[0] == 48 && m_ClearRadii[1] == 32);
    M_StopVm();
    CHECK_EQ_INT(m_GuardCalls, 1);
    M_End();
}

TEST(alice_signals_and_destroys_mesh_only_after_frame_90)
{
    M_Begin(3);
    CHECK_EQ_INT(Bomb_Start(), BOMB_STARTED);
    M_Run(91);
    CHECK(g_Bomb->running);
    CHECK_EQ_INT(g_Bomb->timer.current, 91);
    CHECK_EQ_INT(g_Bomb->mesh.rows, 4);
    M_Tick();
    CHECK(!g_Bomb->running);
    CHECK_EQ_INT(g_Bomb->timer.current, 91);
    CHECK_EQ_INT(g_Bomb->mesh.rows, 0);
    CHECK_EQ_INT(m_GuardCalls, 1);
    M_End();
}

TEST(alice_damage_uses_strict_circle_and_inclusive_full_box_overlap)
{
    M_Begin(3);
    CHECK_EQ_INT(Bomb_Start(), BOMB_STARTED);
    const VEC3 center = g_Bomb->pos;
    CHECK_EQ_INT(
        Bomb_CalcDamage((VEC3) { center.x + 47.99f, center.y, 0 }, (VEC3) {}),
        50);
    CHECK_EQ_INT(
        Bomb_CalcDamage((VEC3) { center.x + 48, center.y, 0 }, (VEC3) {}), 0);
    CHECK_EQ_INT(
        Bomb_CalcDamage(
            (VEC3) { center.x + 20, center.y - 100, 0 }, (VEC3) { 8, 0, 0 }),
        8);
    CHECK_EQ_INT(
        Bomb_CalcDamage(
            (VEC3) { center.x + 20.01f, center.y - 100, 0 },
            (VEC3) { 8, 0, 0 }),
        0);
    CHECK_EQ_INT(
        Bomb_CalcDamage(
            (VEC3) { center.x, center.y - 449, 0 }, (VEC3) { 0, 2, 0 }),
        8);
    CHECK_EQ_INT(
        Bomb_CalcDamage(
            (VEC3) { center.x, center.y - 449.01f, 0 }, (VEC3) { 0, 2, 0 }),
        0);
    M_End();
}

TEST(alice_reloads_spell_after_radius_callback_before_band_pass)
{
    M_Begin(3);
    CHECK_EQ_INT(Bomb_Start(), BOMB_STARTED);
    M_FireBullet((VEC3) { 0, 268, 0 }, 0, 0);
    M_FireBullet((VEC3) { 20, 200, 0 }, 0, 0);
    M_FireBullet((VEC3) { 10, 200, 0 }, 0, 0);
    m_MutateSpell = true;
    m_ExpectedBullet = 0;
    M_Tick();
    CHECK(m_ClearRadii[0] == 48 && m_ClearItems[0]);
    CHECK(m_ClearRadii[1] == (float)(32.0 / 3.0) && !m_ClearItems[1]);
    CHECK_EQ_INT(g_BulletPool->bullets[1].state, BULLET_FLYING);
    CHECK_EQ_INT(g_BulletPool->bullets[2].state, BULLET_CANCELLED);
    CHECK_EQ_INT(g_ItemPool->next_cancel, 1);
    M_End();
}

TEST(alice_lasers_drop_items_when_the_band_clear_ends_the_spell)
{
    M_Begin(3);
    CHECK_EQ_INT(Bomb_Start(), BOMB_STARTED);
    LASER *const laser = M_FireLaser((VEC3) { 0, 268, 0 });
    m_MutateSpell = true;
    M_Tick();
    CHECK_EQ_INT(m_ClearKinds[0], 0);
    CHECK(m_ClearItems[0]);
    CHECK_EQ_INT(m_ClearKinds[1], 2);
    CHECK(!m_ClearItems[1]);
    CHECK(!m_SpellActive);
    CHECK_EQ_INT(laser->cancelled, 1);
    CHECK(g_ItemPool->next_cancel > 0);
    M_End();
}

TEST(patchouli_uses_root_then_related_children_without_unrelated_vms)
{
    M_Begin(4);
    CHECK_EQ_INT(Bomb_Start(), BOMB_STARTED);
    ANM_VM *const root = Anm_Find(g_Bomb->vm);
    const VEC3 root_position = root->pos_offset;
    for (int32_t i = 0; i < 5; i++) {
        const ANM_ID id =
            Anm_SpawnChild(root, ANM_SPAWN_PRIMARY_BACK, m_PatchouliScripts[i]);
        ANM_VM *const child = Anm_Find(id);
        CHECK(child != nullptr);
        child->scale_y = 20;
        child->pos = (VEC3) { 1, 2, 0 };
        child->origin = (VEC3) { 3, 4, 0 };
    }
    const ANM_ID unrelated = Anm_SpawnAt(
        ANM_SPAWN_PRIMARY_BACK, PLAYER_ANM_SLOT, 48, 22, root_position);
    Anm_Find(unrelated)->scale_y = 999;
    m_MutateSpell = true;
    M_Tick();
    CHECK_EQ_INT(m_ClearCalls, 5);
    for (int32_t i = 0; i < 5; i++) {
        CHECK(m_ClearPositions[i].x == 4 && m_ClearPositions[i].y == 306);
        CHECK(m_ClearRadii[i] == 20 || m_ClearRadii[i] == (float)(20.0 / 3.0));
        CHECK_EQ_INT(m_ClearItems[i], i % 2 == 0);
    }
    CHECK(g_Bomb->radius == 40);
    CHECK_EQ_INT(Bomb_CalcDamage((VEC3) { 4, 306, 0 }, (VEC3) {}), 100);
    CHECK_EQ_INT(Bomb_CalcDamage((VEC3) { 24, 306, 0 }, (VEC3) {}), 0);
    CHECK_EQ_INT(Bomb_CalcDamage((VEC3) { 23.99f, 306, 0 }, (VEC3) {}), 100);
    M_End();
}

TEST(patchouli_finds_matching_root_and_skips_missing_related_scripts)
{
    M_Begin(4);
    CHECK_EQ_INT(Bomb_Start(), BOMB_STARTED);
    ANM_VM *const root = Anm_Find(g_Bomb->vm);
    Anm_ChangeScript(root, PLAYER_ANM_SLOT, 48);
    M_Tick();
    CHECK_EQ_INT(m_ClearCalls, 1);
    CHECK_EQ_INT(Bomb_CalcDamage((VEC3) { 0, 300, 0 }, (VEC3) {}), 20);
    M_StopVm();
    CHECK_EQ_INT(m_Guard, 40);
    M_End();
}

TEST(patchouli_queues_only_four_positional_pulses_and_no_initial_nep)
{
    M_Begin(4);
    Player_SetMovementPosition(&m_Movement, (PLAYER_POINT) { 8192, 38400 });
    CHECK_EQ_INT(Bomb_Start(), BOMB_STARTED);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_SLASH);
    CHECK_EQ_INT(g_SoundEvents->queue[1], -1);
    for (int32_t frame = 0; frame <= 50; frame++) {
        Sound_Reset();
        M_Tick();
        const bool pulse = frame > 1 && frame < 50 && frame % 10 == 0;
        CHECK_EQ_INT(g_SoundEvents->queue[0], pulse ? SOUND_EFFECT_SLASH : -1);
        if (pulse) {
            CHECK(g_SoundEvents->pan_sums[0] > 0);
        }
    }
    M_End();
}

TEST(nitori_initializes_flag_without_capture_loss_then_follows_live_player)
{
    M_Begin(5);
    m_PlayerFlags = 0x80;
    CHECK_EQ_INT(Bomb_Start(), BOMB_STARTED);
    CHECK_EQ_INT(m_PlayerFlags, 0x84);
    CHECK_EQ_INT(m_Captures, 0);
    CHECK_EQ_INT(m_Count, 0);
    CHECK_EQ_INT(g_Bomb->detonation_timer.current, 0);
    Player_SetMovementPosition(&m_Movement, (PLAYER_POINT) { 1280, 25600 });
    M_Tick();
    CHECK(g_Bomb->pos.x == 10 && g_Bomb->pos.y == 200);
    CHECK(Anm_Find(g_Bomb->vm)->pos_offset.x == 234);
    CHECK_EQ_INT(m_GuardCalls, 0);
    M_End();
}

TEST(nitori_missing_vm_refunds_power_once_and_refreshes_options)
{
    M_Begin(5);
    Session_SetPower(15);
    CHECK_EQ_INT(Bomb_Start(), BOMB_STARTED);
    const int32_t old_options = m_Movement.option_count;
    M_StopVm();
    CHECK(!g_Bomb->running);
    CHECK_EQ_INT(m_PlayerFlags & 4u, 0);
    CHECK_EQ_INT(g_Session->player.power, 25);
    CHECK(m_Movement.option_count > old_options);
    CHECK_EQ_INT(m_Movement.option_count, 1);
    CHECK(m_Movement.options[0].vm != 0);
    CHECK_EQ_INT(m_Captures, 0);
    CHECK_EQ_INT(m_Count, 0);
    CHECK_EQ_INT(m_GuardCalls, 0);
    Bomb_Remove();
    CHECK_EQ_INT(g_Session->player.power, 25);
    M_End();
}

TEST(nitori_active_replacement_and_repeated_removal_refund_only_once)
{
    M_Begin(5);
    Session_SetPower(0);
    CHECK_EQ_INT(Bomb_Start(), BOMB_STARTED);
    const ANM_ID old = g_Bomb->vm;
    CHECK(Result_Ignore(Bomb_Register(&m_Input)));
    CHECK_EQ_INT(g_Session->player.power, 10);
    CHECK(!g_Bomb->running);
    CHECK(Anm_Find(old)->removing);
    CHECK_EQ_INT(Bomb_Start(), BOMB_STARTED);
    Bomb_Remove();
    CHECK_EQ_INT(g_Session->player.power, 20);
    Bomb_Remove();
    CHECK_EQ_INT(g_Session->player.power, 20);
    CHECK(Anm_GetFile(PLAYER_ANM_SLOT) != nullptr);
    CHECK(Anm_GetFile(0) != nullptr);
    M_End();
}

static void M_Detonate(const int32_t mode, const bool clear_flag)
{
    M_Begin(5);
    Session_SetPower(0);
    CHECK_EQ_INT(Bomb_Start(), BOMB_STARTED);
    m_PlayerMode = mode;
    if (clear_flag) {
        m_PlayerFlags &= ~4u;
    }
    M_Tick();
    CHECK_EQ_INT(m_PlayerMode, 1);
    CHECK_EQ_INT(m_Captures, 1);
    CHECK_EQ_INT(m_Count, 1);
    CHECK_EQ_INT(g_Bomb->detonation_timer.current, 2);
    CHECK(m_ClearRadii[0] == 32 && g_Bomb->radius == 42);
    CHECK_EQ_INT(m_Shots.damage_sources[0].damage, 75);
    CHECK(m_Shots.damage_sources[0].growth == 20);
    M_Run(29);
    CHECK(!g_Bomb->running);
    CHECK_EQ_INT(g_Bomb->vm, 0);
    CHECK_EQ_INT(g_Bomb->detonation_timer.current, 31);
    CHECK_EQ_INT(g_Bomb->timer.current, 29);
    CHECK_EQ_INT(m_Captures, 30);
    CHECK_EQ_INT(m_Count, 30);
    CHECK_EQ_INT(m_GuardCalls, 30);
    CHECK_EQ_INT(m_Guard, 40);
    CHECK(g_Bomb->radius == 332);
    CHECK_EQ_INT(m_Shots.damage_sources[1].flags, 0);
    Bomb_Remove();
    CHECK_EQ_INT(g_Session->player.power, 0);
    M_End();
}

TEST(nitori_flag_loss_detonates_for_thirty_updates_without_a_refund)
{
    M_Detonate(1, true);
}

TEST(nitori_mode_two_detonates_even_while_shield_flag_is_set)
{
    M_Detonate(2, false);
}

TEST(nitori_mode_four_detonates_even_while_shield_flag_is_set)
{
    M_Detonate(4, false);
}

TEST(nitori_tints_the_stage_on_start_middle_end_and_missing_vm)
{
    M_Begin(5);
    CHECK(Result_Log(Stage_Load(1), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(Bomb_Start(), BOMB_STARTED);
    M_Tick();
    CHECK_EQ_INT(g_Stage->tint, 0xff808080);
    M_Run(29);
    CHECK_EQ_INT(g_Stage->tint, 0xff242424);
    M_Tick();
    CHECK_EQ_INT(g_Stage->tint, 0xff202020);
    M_StopVm();
    CHECK_EQ_INT(g_Stage->tint, 0xff202020);
    M_End();
}

TEST(nitori_tint_fades_after_frame_890_and_uses_detonation_precedence)
{
    M_Begin(5);
    CHECK(Result_Log(Stage_Load(1), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(Bomb_Start(), BOMB_STARTED);
    GameTime_SlowDown(890);
    M_Tick();
    GameTime_Resume();
    M_Tick();
    CHECK_EQ_INT(g_Stage->tint, 0xff202020);
    M_Run(10);
    CHECK_EQ_INT(g_Stage->tint, 0xff404040);
    m_PlayerFlags &= ~4u;
    M_Tick();
    M_Tick();
    CHECK_EQ_INT(g_Stage->tint, 0xff262626);
    M_End();
}

TEST(update_damage_and_destruction_read_current_session_selection)
{
    M_Begin(1);
    Session_SetPower(0);
    CHECK_EQ_INT(Bomb_Start(), BOMB_STARTED);
    Session_SetPartner(2);
    CHECK_EQ_INT(Bomb_CalcDamage(g_Bomb->pos, (VEC3) {}), 17);
    CHECK(g_Bomb->strategy == &g_BombAya);
    Session_SetPartner(1);
    M_Tick();
    CHECK(g_Bomb->strategy == &g_BombSuika);
    CHECK_EQ_INT(m_ClearKinds[0], 1);
    Session_SetCharacter(1);
    Session_SetPartner(2);
    Bomb_Remove();
    CHECK_EQ_INT(g_Session->player.power, 10);
    M_End();
}

TEST(radius_group_keeps_entry_adjustment_then_reloads_laser_item_flags)
{
    M_Begin(2);
    CHECK_EQ_INT(Bomb_Start(), BOMB_STARTED);
    M_FireBullet((VEC3) { 0, 300, 0 }, 0, 0);
    m_ExpectedBullet = 0;
    LASER *const laser = M_FireLaser((VEC3) { 0, 300, 0 });
    m_ExpectedLaser = laser;
    m_MutateSpell = true;
    M_Tick();
    CHECK(m_ClearRadii[0] == 32 && m_ClearItems[0]);
    CHECK_EQ_INT(laser->cancelled, 1);
    CHECK_EQ_INT(g_ItemPool->next_cancel, 1);
    m_ExpectedLaser = nullptr;
    M_End();
}

TEST(restricted_radius_divides_once_for_bullets_and_enemy_but_not_lasers)
{
    M_Begin(2);
    m_SpellActive = true;
    m_SpellId = 158;
    CHECK_EQ_INT(Bomb_Start(), BOMB_STARTED);
    M_FireBullet((VEC3) { 10, 300, 0 }, 0, 0);
    M_FireBullet((VEC3) { 20, 300, 0 }, 0, 0);
    LASER *const laser = M_FireLaser((VEC3) { 20, 300, 0 });
    m_MutateSpell = true;
    M_Tick();
    CHECK(m_ClearRadii[0] == (float)(32.0 / 3.0));
    CHECK(!m_ClearItems[0]);
    CHECK_EQ_INT(g_BulletPool->bullets[0].state, BULLET_CANCELLED);
    CHECK_EQ_INT(g_BulletPool->bullets[1].state, BULLET_FLYING);
    CHECK_EQ_INT(laser->cancelled, 1);
    CHECK(g_ItemPool->next_cancel > 0);
    M_End();
}

TEST(retaliation_circle_accepts_equality_and_nan_but_spares_countdowns)
{
    M_Begin(1);
    M_FireBullet((VEC3) { 12, 100, 0 }, 0.1f, 0);
    M_FireBullet((VEC3) { 12.001f, 100, 0 }, 0.2f, 0);
    M_FireBullet((VEC3) { 0, 100, 0 }, 0.3f, 5);
    M_FireBullet((VEC3) { NAN, 100, 0 }, 0.4f, 0);
    const float expected = Angle_Normalize(
        (float)(g_BulletPool->bullets[0].angle + (double)MATH_PI));
    BulletPool_ClearCircleWithRetaliation(
        (VEC3) { 0, 100, 0 }, 10, false, &m_Shots);
    CHECK_EQ_INT(g_BulletPool->bullets[0].state, BULLET_CANCELLED);
    CHECK_EQ_INT(g_BulletPool->bullets[1].state, BULLET_FLYING);
    CHECK_EQ_INT(g_BulletPool->bullets[2].state, BULLET_FLYING);
    CHECK_EQ_INT(g_BulletPool->bullets[3].state, BULLET_CANCELLED);
    CHECK_EQ_INT(M_CountShots(), 2);
    CHECK_EQ_INT(M_Bits(m_Shots.bullets[0].motion.angle), M_Bits(expected));
    BulletPool_ClearCircleWithRetaliation(
        (VEC3) { 0, 100, 0 }, 10, false, &m_Shots);
    CHECK_EQ_INT(M_CountShots(), 2);
    CHECK_EQ_INT(g_ItemPool->next_cancel, 0);
    M_End();
}

TEST(retaliation_circle_divides_for_spell_158_through_161_only)
{
    M_Begin(1);
    M_FireBullet((VEC3) { 20, 100, 0 }, 0, 0);
    m_SpellActive = true;
    for (int32_t id = 158; id <= 161; id++) {
        m_SpellId = id;
        BulletPool_ClearCircleWithRetaliation(
            (VEC3) { 0, 100, 0 }, 30, true, &m_Shots);
        CHECK_EQ_INT(g_BulletPool->bullets[0].state, BULLET_FLYING);
    }
    m_SpellId = 162;
    BulletPool_ClearCircleWithRetaliation(
        (VEC3) { 0, 100, 0 }, 30, true, &m_Shots);
    CHECK_EQ_INT(g_BulletPool->bullets[0].state, BULLET_CANCELLED);
    CHECK_EQ_INT(M_CountShots(), 1);
    CHECK_EQ_INT(g_ItemPool->next_cancel, 1);
    CHECK_EQ_INT(g_ItemPool->cancel_items[0].type, ITEM_CANCEL);
    CHECK(g_ItemPool->cancel_items[0].velocity.y == -0.6f);
    M_End();
}

TEST(retaliation_and_cancel_items_use_strict_visible_margin_two)
{
    M_Begin(1);
    M_FireBullet((VEC3) { -194, 100, 0 }, 0, 0);
    M_FireBullet((VEC3) { -193.999f, 100, 0 }, 0, 0);
    M_FireBullet((VEC3) { 194, 100, 0 }, 0, 0);
    M_FireBullet((VEC3) { 0, -2, 0 }, 0, 0);
    M_FireBullet((VEC3) { 0, -1.999f, 0 }, 0, 0);
    M_FireBullet((VEC3) { 0, 450, 0 }, 0, 0);
    BulletPool_ClearCircleWithRetaliation(
        (VEC3) { 0, 200, 0 }, 600, true, &m_Shots);
    for (int32_t i = 0; i < 6; i++) {
        CHECK_EQ_INT(g_BulletPool->bullets[i].state, BULLET_CANCELLED);
    }
    CHECK_EQ_INT(M_CountShots(), 2);
    CHECK_EQ_INT(g_ItemPool->next_cancel, 2);
    M_End();
}

TEST(band_includes_x_and_y_boundaries_and_accepts_unordered_values)
{
    M_Begin(3);
    M_FireBullet((VEC3) { -32, 100, 0 }, 0, 0);
    M_FireBullet((VEC3) { 32, 100, 0 }, 0, 0);
    M_FireBullet((VEC3) { 32.001f, 100, 0 }, 0, 0);
    M_FireBullet((VEC3) { 0, 100.001f, 0 }, 0, 0);
    M_FireBullet((VEC3) { 0, 100, 0 }, 0, 9);
    M_FireBullet((VEC3) { NAN, NAN, 0 }, 0, 0);
    BulletPool_ClearBand((VEC3) { 0, 100, 0 }, 32, true);
    CHECK_EQ_INT(g_BulletPool->bullets[0].state, BULLET_CANCELLED);
    CHECK_EQ_INT(g_BulletPool->bullets[1].state, BULLET_CANCELLED);
    CHECK_EQ_INT(g_BulletPool->bullets[2].state, BULLET_FLYING);
    CHECK_EQ_INT(g_BulletPool->bullets[3].state, BULLET_FLYING);
    CHECK_EQ_INT(g_BulletPool->bullets[4].state, BULLET_FLYING);
    CHECK_EQ_INT(g_BulletPool->bullets[5].state, BULLET_CANCELLED);
    CHECK_EQ_INT(g_ItemPool->next_cancel, 3);
    CHECK_EQ_INT(M_CountShots(), 0);
    M_End();
}

TEST(band_reloads_live_spell_facts_on_each_call_without_double_division)
{
    M_Begin(3);
    M_FireBullet((VEC3) { 20, 100, 0 }, 0, 0);
    m_SpellActive = true;
    m_SpellId = 158;
    BulletPool_ClearBand((VEC3) { 0, 100, 0 }, 32, false);
    CHECK_EQ_INT(g_BulletPool->bullets[0].state, BULLET_FLYING);
    m_SpellActive = false;
    BulletPool_ClearBand((VEC3) { 0, 100, 0 }, 32, true);
    CHECK_EQ_INT(g_BulletPool->bullets[0].state, BULLET_CANCELLED);
    CHECK_EQ_INT(g_ItemPool->next_cancel, 1);
    M_End();
}

TEST(mode_start_pans_the_slash_only_and_spell_age_59_is_not_late)
{
    M_Begin(1);
    Player_SetMovementPosition(&m_Movement, (PLAYER_POINT) { 8192, 38400 });
    m_SpellActive = true;
    m_SpellAge = 59;
    CHECK_EQ_INT(Bomb_Start(), BOMB_STARTED);
    CHECK(!g_Bomb->late_in_card);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_SLASH);
    CHECK(g_SoundEvents->pan_sums[0] > 0);
    CHECK_EQ_INT(g_SoundEvents->queue[1], SOUND_EFFECT_NEP_00);
    CHECK_EQ_INT(g_SoundEvents->pan_sums[1], 0);
    CHECK_EQ_INT(g_SoundEvents->pan_counts[1], 1);
    M_End();
}

static bool M_RelatedDrawn(const ANM_VM *const root)
{
    for (const ANM_VM *vm = root; vm != nullptr; vm = vm->next_child) {
        if (M_WasDrawn(vm)) {
            return true;
        }
    }
    return false;
}

static bool M_CheckMeshGeometry(void)
{
    const MESH *const mesh = &g_Bomb->mesh;
    bool drawn = false;
    for (int32_t row = 0; row + 1 < mesh->rows; row++) {
        const ANM_VM *const vm = Anm_Find(mesh->ids[row]);
        CHECK(vm != nullptr);
        CHECK(vm->draw_arg == mesh);
        for (int32_t column = 0; column < mesh->columns; column++) {
            const ANM_VERTEX *const source =
                &mesh->vertices[row * mesh->columns + column];
            CHECK(vm->strip[column * 2].pos.x == source->pos.x);
            CHECK(vm->strip[column * 2].pos.y == source->pos.y);
            CHECK_EQ_INT(vm->strip[column * 2].color, source->color);
        }
        drawn |= M_WasDrawn(vm);
    }
    return drawn;
}

static void M_RunRetail(const int32_t selection, const bool detonate)
{
    READER probe;
    CHECK(Result_Log(Th11Data_OpenRetailArchive(&probe), LOG_LEVEL_ERROR));
    Reader_Close(&probe);
    GfxRecorder_Start();
    CHECK(Result_Log(Th11Data_MountRetail(), LOG_LEVEL_ERROR));
    m_Directory = nullptr;
    M_Init(selection);
    CHECK(Result_Log(
        Anm_Load(PLAYER_ANM_SLOT, selection < 3 ? "pl00.anm" : "pl01.anm"),
        LOG_LEVEL_ERROR));
    CHECK(Result_Log(Anm_Load(0, "text.anm"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Anm_Load(BULLET_ANM_SLOT, "bullet.anm"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(
        Player_LoadShotType(m_ShotFiles[selection], &m_Type), LOG_LEVEL_ERROR));
    M_Register();
    CHECK_EQ_INT(Bomb_Start(), BOMB_STARTED);
    CHECK(g_Bomb->strategy == m_Strategies[selection]);
    const ANM_ID primary = g_Bomb->vm;
    const ANM_ID auxiliary = g_Bomb->auxiliary_vm;
    bool drawn = false;
    bool mesh_drawn = false;
    bool observed_mesh = false;
    int32_t frames = 0;
    for (; frames < 1200
         && (g_Bomb->running || Anm_Find(primary) != nullptr
             || Anm_Find(auxiliary) != nullptr);
         frames++) {
        if (selection == 5 && detonate && frames == 20) {
            m_PlayerFlags &= ~4u;
        }
        M_Tick();
        const ANM_VM *const vm = Anm_Find(primary);
        if (vm != nullptr) {
            drawn |= M_RelatedDrawn(vm);
        }
        if (g_Bomb->mesh.rows > 0) {
            observed_mesh = true;
            mesh_drawn |= M_CheckMeshGeometry();
        }
    }
    CHECK(frames < 1200);
    CHECK(!g_Bomb->running);
    CHECK(drawn);
    if (selection == 2 || selection == 3) {
        CHECK(observed_mesh && mesh_drawn);
    }
    if (selection == 5 && !detonate) {
        CHECK(frames >= 890);
        CHECK_EQ_INT(m_Count, 0);
        CHECK_EQ_INT(g_Session->player.power, 10);
    } else {
        CHECK(m_Count > 0);
    }
    if (selection == 5 && detonate) {
        CHECK_EQ_INT(g_Session->player.power, 0);
        CHECK_EQ_INT(m_Shots.damage_sources[0].damage, 75);
    }
    M_End();
    Player_FreeShotType(&m_Type);
}

TEST(retail_yukari_special_draws_through_natural_cleanup)
{
    M_RunRetail(0, false);
}

TEST(retail_suika_special_draws_through_signaled_cleanup)
{
    M_RunRetail(1, false);
}

TEST(retail_aya_ring_and_mesh_draw_through_natural_cleanup)
{
    M_RunRetail(2, false);
}

TEST(retail_alice_columns_draw_through_signaled_cleanup)
{
    M_RunRetail(3, false);
}

TEST(retail_patchouli_related_effects_draw_through_natural_cleanup)
{
    M_RunRetail(4, false);
}

TEST(retail_nitori_shield_draws_its_full_natural_lifetime_and_refunds)
{
    M_RunRetail(5, false);
}

TEST(retail_nitori_detonation_uses_interrupt_cleanup)
{
    M_RunRetail(5, true);
}

TEST(nitori_refund_shows_full_power_banner_only_on_strict_overshoot)
{
    M_Begin(5);
    CHECK(Result_Log(Anm_Load(GUI_SLOT, "player.anm"), LOG_LEVEL_ERROR));
    Session_SetPower(155);
    CHECK_EQ_INT(Bomb_Start(), BOMB_STARTED);
    M_StopVm();
    CHECK_EQ_INT(g_Session->player.power, 160);
    const ANM_VM *const banner = Anm_Find(g_Gui->status);
    CHECK(banner != nullptr);
    CHECK_EQ_INT(banner->script_index, 38);
    CHECK_EQ_INT(banner->script_file, GUI_SLOT);
    CHECK(M_WasDrawn(banner));
    Gui_EndStage(false);
    CHECK_EQ_INT(g_Gui->status, 0);
    Session_SetPower(150);
    CHECK_EQ_INT(Bomb_Start(), BOMB_STARTED);
    M_StopVm();
    CHECK_EQ_INT(g_Session->player.power, 160);
    CHECK_EQ_INT(g_Gui->status, 0);
    M_End();
}

TEST(nitori_active_destructor_uses_the_same_real_full_power_boundary)
{
    M_Begin(5);
    CHECK(Result_Log(Anm_Load(GUI_SLOT, "player.anm"), LOG_LEVEL_ERROR));
    Session_SetPower(155);
    CHECK_EQ_INT(Bomb_Start(), BOMB_STARTED);
    Bomb_Remove();
    CHECK_EQ_INT(g_Session->player.power, 160);
    const ANM_VM *const banner = Anm_Find(g_Gui->status);
    CHECK(banner != nullptr);
    CHECK_EQ_INT(banner->script_index, 38);
    M_End();
}
