#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th09/th09_anm_builder.h"
#include "tests/th09/th09_data.h"
#include "tests/th09/th09_ecl_setup.h"
#include "th09/anm.h"
#include "th09/bullet_pool.h"
#include "th09/effect_pool.h"
#include "th09/enemy/pool.h"
#include "th09/ex_attack.h"
#include "th09/game_time.h"
#include "th09/player.h"
#include "th09/playfield.h"
#include "th09/session.h"

#include "core/base/hook.h"
#include "core/base/memory.h"
#include "core/math/common.h"
#include "stg/chain.h"
#include "stg/random.h"

#include <math.h>

#define I(x) { .i = (x) }
#define INSTR(op_, time_, ...)                                                 \
    {                                                                          \
        .opcode = (op_),                                                       \
        .time = (time_),                                                       \
        .args = { __VA_ARGS__ },                                               \
    }
#define M_SPRITE 3
#define M_SPRITE_OP 3
#define M_END_OP -1

static char *m_Directory;
// Where the attacks start in the sender's play area.
static const VEC3 m_From = { 0.0f, 200.0f, 0.0f };

// Runs until frame 1000.
static ANM_INSTR m_LongInstrs[] = {
    INSTR(M_SPRITE_OP, 0, I(M_SPRITE)),
    INSTR(M_END_OP, 1000),
};

static ANM_SCRIPT m_Long = { m_LongInstrs, 2, 0 };

static void M_Reset([[maybe_unused]] const SIDE_ID side)
{
}

static PLAYER_INPUT M_Control([[maybe_unused]] const SIDE_ID side)
{
    return (PLAYER_INPUT) {};
}

static void M_StartRound(
    [[maybe_unused]] const SIDE_ID side, [[maybe_unused]] const float release)
{
}

static const PLAYER_STRATEGY m_Idle = {
    .init = M_Reset,
    .start = M_StartRound,
    .reset = M_Reset,
    .control = M_Control,
};

// Sets the players' state that their updates and the rounds set.
static PLAYER *M_Player(const SIDE_ID side)
{
    return (PLAYER *)&g_Players[side];
}

// Writes etama.anm and Reimu's files, registers both players as Reimu and
// removes them again, so that they keep their state without updating, and
// registers both bullet pools. Every script of etama.anm and of the
// players' sprites runs for 1000 frames.
static void M_Setup(const char *const case_name)
{
    Playfield_Reset();
    GfxRecorder_Start();
    GameTime_Resume();
    Session_Reset();
    m_Directory = TestDir_Prepare(case_name);
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 64, 64, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 8.0f, 8.0f);
    AnmBuilder_WriteFile(&builder, m_Directory, "etama.anm");
    AnmBuilder_WriteFile(&builder, m_Directory, "pl00.anm");
    Th09Data_WriteSht(m_Directory, "pl00.sht");
    Th09Data_OpenFiles(m_Directory);
    Random_Seed(99);
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    CHECK(Result_Log(
        Anm_CreateTexture(0, 256, 256, ANM_TEXTURE_RGBA8), LOG_LEVEL_ERROR));
    const ANM_SPRITE sprite = {
        .slot = 0,
        .x1 = 16.0f,
        .y1 = 16.0f,
        .texture_width = 256.0f,
        .texture_height = 256.0f,
        .u1 = 0.0625f,
        .v1 = 0.0625f,
        .width = 16.0f,
        .height = 16.0f,
        .scale_x = 1.0f,
        .scale_y = 1.0f,
    };
    Anm_SetSpriteEntry(M_SPRITE, &sprite);
    for (int32_t i = 0; i <= 107; i++) {
        Anm_SetScriptEntry(EFFECT_FIRST_SCRIPT + i, &m_Long);
    }
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        Session_SetCharacter(side, CHARACTER_REIMU);
        CHECK(Result_Log(Player_Register(side, &m_Idle), LOG_LEVEL_ERROR));
        Player_Remove(side);
        CHECK(Result_Log(BulletPool_Register(side), LOG_LEVEL_ERROR));
        for (int32_t i = 0; i < 0x20; i++) {
            Anm_SetScriptEntry(PLAYER_FIRST_SPRITE(side) + i, &m_Long);
        }
        M_Player(side)->pos = (VEC3) { 0.0f, 384.0f, 0.0f };
    }
}

static void M_Teardown(void)
{
    Hook_Clear();
    Chain_Shutdown();
    Anm_Shutdown();
    Th09Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

// Starts an attack of type as ExAttack_Send would from P1 at pos in P1's
// play area, or with origin and aim from an enemy there, outside the pool.
static EX_ATTACK M_StartAimed(
    const EX_ATTACK_TYPE *const type, const SIDE_ID camera, const VEC3 pos,
    const EX_ATTACK_AIM aim)
{
    EX_ATTACK attack = {
        .type = type,
        .active = true,
        .side = SIDE_P1,
        .target_side = SIDE_P2,
        .pos = pos,
        .aim = aim,
    };
    Playfield_SetCamera(camera);
    CHECK(type->init(&attack));
    return attack;
}

static EX_ATTACK M_Start(
    const EX_ATTACK_TYPE *const type, const SIDE_ID camera, const VEC3 pos)
{
    return M_StartAimed(type, camera, pos, (EX_ATTACK_AIM) {});
}

// Runs one frame of attack as the pool does, and returns whether it goes
// on.
static bool M_Step(EX_ATTACK *const attack)
{
    if (!attack->type->update(attack)) {
        return false;
    }
    for (int32_t i = 0; i < attack->vm_count; i++) {
        Anm_Step(&attack->vms[i]);
    }
    Timer_Tick(&attack->timer);
    return true;
}

// Runs attack until it lands on P2's play area, and returns how many
// frames it flew.
static int32_t M_Land(EX_ATTACK *const attack)
{
    int32_t frames = 0;
    while (frames < 200 && attack->layer != SIDE_P2) {
        CHECK(M_Step(attack));
        frames++;
    }
    CHECK_EQ_INT(attack->layer, SIDE_P2);
    return frames;
}

// Runs attack until it ends, and returns how many frames that took, the
// last included.
static int32_t M_Run(EX_ATTACK *const attack)
{
    int32_t frames = 1;
    while (frames < 2000 && M_Step(attack)) {
        frames++;
    }
    CHECK(frames < 2000);
    return frames;
}

static void M_End(EX_ATTACK *const attack)
{
    Mem_Free(attack->vms);
    Mem_Free(attack->data);
}

// Drops the threats that P2's player holds, and returns how many it held.
static int32_t M_TakeThreats(void)
{
    const int32_t count = g_Players[SIDE_P2].threats.count;
    M_Player(SIDE_P2)->threats.count = 0;
    return count;
}

static int32_t M_CountBullets(const SIDE_ID side)
{
    int32_t count = 0;
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        count += g_BulletPools[side].bullets[i].state != BULLET_FREE;
    }
    return count;
}

static bool M_Near(const float a, const float b)
{
    return fabsf(a - b) < 0.0001f;
}

// The pool

TEST(a_side_starts_no_more_attacks_than_its_limit)
{
    M_Setup("limit");
    Session_SetDifficulty(0);
    CHECK(Result_Log(ExAttack_Register(), LOG_LEVEL_ERROR));
    for (int32_t i = 0; i < 12; i++) {
        ExAttack_Send(0, SIDE_P1, m_From);
    }
    for (int32_t i = 0; i < 112; i++) {
        Chain_RunCalc();
    }
    M_TakeThreats();
    Chain_RunCalc();
    // Reimu's limit is 9, and 1 more each difficulty.
    CHECK_EQ_INT(M_TakeThreats(), 9);
    ExAttack_Reset();
    Chain_RunCalc();
    CHECK_EQ_INT(M_TakeThreats(), 0);
    ExAttack_Remove();
    M_Teardown();
}

TEST(the_view_counts_each_sides_attacks_until_a_reset_ends_them)
{
    M_Setup("view");
    Session_SetDifficulty(0);
    CHECK(Result_Log(ExAttack_Register(), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(g_ExAttacks->limits[SIDE_P1], 9);
    CHECK_EQ_INT(g_ExAttacks->limits[SIDE_P2], 9);
    for (int32_t i = 0; i < 3; i++) {
        ExAttack_Send(0, SIDE_P1, m_From);
    }
    ExAttack_Send(0, SIDE_P2, m_From);
    Chain_RunCalc();
    CHECK_EQ_INT(g_ExAttacks->counts[SIDE_P1], 3);
    CHECK_EQ_INT(g_ExAttacks->counts[SIDE_P2], 1);
    // They all fly across the screen.
    CHECK_EQ_INT(g_ExAttacks->drawn_counts[SIDE_SHARED], 4);
    const EX_ATTACK *const last = &g_ExAttacks->attacks[3];
    CHECK(last->active);
    CHECK_EQ_INT(last->side, SIDE_P2);
    CHECK_EQ_INT(last->target_side, SIDE_P1);
    // Each send leaves its sender's view the camera.
    CHECK_EQ_INT(g_Playfield->camera, SIDE_P2);
    ExAttack_Reset();
    for (int32_t i = 0; i < EX_ATTACK_COUNT; i++) {
        CHECK(!g_ExAttacks->attacks[i].active);
        CHECK(g_ExAttacks->attacks[i].vms == nullptr);
    }
    CHECK_EQ_INT(g_ExAttacks->drawn_counts[SIDE_SHARED], 0);
    Chain_RunCalc();
    CHECK_EQ_INT(g_ExAttacks->counts[SIDE_P1], 0);
    ExAttack_Send(0, SIDE_P1, m_From);
    Chain_RunCalc();
    CHECK_EQ_INT(g_ExAttacks->counts[SIDE_P1], 1);
    ExAttack_Remove();
    CHECK(!g_ExAttacks->attacks[0].active);
    // Removed, it updates no more.
    Chain_RunCalc();
    CHECK_EQ_INT(g_ExAttacks->counts[SIDE_P1], 1);
    M_Teardown();
}

// Runs frames of the pool, draws a tick and returns the index of the
// quad of attack's sprite.
static int32_t M_DrawTick(const EX_ATTACK *const attack, const int32_t frames)
{
    for (int32_t i = 0; i < frames; i++) {
        Chain_RunCalc();
    }
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    const uint64_t id = (uint64_t)attack->vms[0].presentation_generation << 32;
    int32_t index = -1;
    for (int32_t i = 0; i < GfxRecorder_QuadCount(); i++) {
        if (GfxRecorder_QuadId(i) == id) {
            CHECK(index < 0);
            index = i;
        }
    }
    CHECK(index >= 0);
    return index;
}

TEST(an_attack_flying_across_the_screen_blends_between_ticks)
{
    M_Setup("flight_blend");
    CHECK(Result_Log(ExAttack_Register(), LOG_LEVEL_ERROR));
    ExAttack_Send(0, SIDE_P1, m_From);
    const EX_ATTACK *const attack = &g_ExAttacks->attacks[0];
    int32_t index = M_DrawTick(attack, 10);
    CHECK_EQ_INT(attack->layer, SIDE_SHARED);
    const VEC3 old = GfxRecorder_Quad(index)->vertices[0].position;
    // Moves a few pixels: the sprite snaps to whole ones.
    index = M_DrawTick(attack, 10);
    CHECK_EQ_INT(attack->layer, SIDE_SHARED);
    const VEC3 now = GfxRecorder_Quad(index)->vertices[0].position;
    CHECK(fabsf(now.x - old.x) + fabsf(now.y - old.y) >= 2.0f);
    const VEC3 half = GfxRecorder_Blend(0.5f, index)[0].position;
    CHECK(M_Near(half.x, (old.x + now.x) * 0.5f));
    CHECK(M_Near(half.y, (old.y + now.y) * 0.5f));
    ExAttack_Remove();
    M_Teardown();
}

TEST(the_types_an_enemy_starts_land_where_it_is_on_their_second_frame)
{
    M_Setup("from_enemy");
    CHECK(Result_Log(ExAttack_Register(), LOG_LEVEL_ERROR));
    const VEC3 pos = { 32.0f, 100.0f, 0.0f };
    // Cirno's icicle and Tewi's hop, from an enemy on P2's side, whose
    // update makes P2's view the camera.
    Playfield_SetCamera(SIDE_P2);
    ExAttack_SendFromEnemy(10, SIDE_P2, pos, (EX_ATTACK_AIM) {});
    CHECK_EQ_INT(g_Playfield->camera, SIDE_P1);
    Playfield_SetCamera(SIDE_P2);
    ExAttack_SendFromEnemy(23, SIDE_P2, pos, (EX_ATTACK_AIM) {});
    for (int32_t i = 0; i < 2; i++) {
        const EX_ATTACK *const attack = &g_ExAttacks->attacks[i];
        CHECK(attack->active);
        CHECK_EQ_INT(attack->side, SIDE_P1);
        CHECK_EQ_INT(attack->target_side, SIDE_P2);
    }
    Chain_RunCalc();
    CHECK_EQ_INT(g_ExAttacks->drawn_counts[SIDE_SHARED], 2);
    Chain_RunCalc();
    CHECK_EQ_INT(g_ExAttacks->drawn_counts[SIDE_P2], 2);
    for (int32_t i = 0; i < 2; i++) {
        const EX_ATTACK *const attack = &g_ExAttacks->attacks[i];
        CHECK(attack->pos.x == pos.x && attack->pos.y == pos.y);
    }
    ExAttack_Remove();
    M_Teardown();
}

// The falling attacks

TEST(reimus_drop_lands_on_the_top_and_falls_as_a_circle_after_20_frames)
{
    M_Setup("reimu_drop");
    const EX_ATTACK_TYPE *const type = g_PlayerCharacterReimu.ex_attacks[0];
    EX_ATTACK attack = M_Start(type, SIDE_P1, m_From);
    CHECK_EQ_INT(attack.layer, SIDE_SHARED);
    int32_t frames = 0;
    while (attack.layer != SIDE_P2 && frames < 200) {
        CHECK(M_Step(&attack));
        frames++;
    }
    CHECK_EQ_INT(frames, 92);
    CHECK(attack.pos.y >= 0.0f && attack.pos.y < 128.0f);
    CHECK(fabsf(attack.pos.x) <= g_Playfield->area.width * 0.5f - 8.0f);
    for (int32_t i = 0; i < 20; i++) {
        CHECK(M_Step(&attack));
    }
    CHECK_EQ_INT(M_TakeThreats(), 0);
    const VEC3 landed = attack.pos;
    CHECK(M_Step(&attack));
    CHECK_EQ_INT(M_TakeThreats(), 1);
    const PLAYER_THREAT *const threat = &g_Players[SIDE_P2].threats.items[0];
    CHECK(threat->radius == 18.0f);
    CHECK(threat->pos.x == attack.pos.x && threat->pos.y == attack.pos.y);
    // It heads up at first, then gravity takes it down.
    for (int32_t i = 0; i < 150; i++) {
        CHECK(M_Step(&attack));
    }
    CHECK(attack.pos.y > landed.y);
    CHECK(fabsf(attack.pos.x) < 147.0f);
    M_End(&attack);
    M_Teardown();
}

TEST(cirnos_icicle_lands_near_the_player_and_falls_as_a_box_after_12)
{
    M_Setup("cirno_icicle");
    M_Player(SIDE_P2)->pos = (VEC3) { 40.0f, 384.0f, 0.0f };
    const EX_ATTACK_TYPE *const type = g_PlayerCharacterCirno.ex_attacks[0];
    EX_ATTACK attack = M_Start(type, SIDE_P1, m_From);
    CHECK_EQ_INT(M_Land(&attack), 42);
    CHECK(attack.pos.y == 16.0f);
    CHECK(fabsf(attack.pos.x - 40.0f) <= 32.0f);
    for (int32_t i = 0; i < 12; i++) {
        CHECK(M_Step(&attack));
    }
    CHECK_EQ_INT(M_TakeThreats(), 0);
    CHECK(M_Step(&attack));
    CHECK_EQ_INT(M_TakeThreats(), 1);
    const PLAYER_THREAT *const threat = &g_Players[SIDE_P2].threats.items[0];
    CHECK(threat->size.x == 3.0f && threat->size.y == 16.0f);
    CHECK(threat->radius == 0.0f);
    CHECK(M_Run(&attack) < 300);
    CHECK(attack.pos.y >= 480.0f);
    M_End(&attack);
    M_Teardown();
}

TEST(tewis_hop_falls_as_a_circle_drifting_away_from_the_middle)
{
    M_Setup("tewi_hop");
    const EX_ATTACK_TYPE *const type = g_PlayerCharacterTewi.ex_attacks[0];
    EX_ATTACK attack = M_Start(type, SIDE_P1, m_From);
    CHECK_EQ_INT(M_Land(&attack), 92);
    CHECK(attack.pos.y >= 0.0f && attack.pos.y < 128.0f);
    CHECK(fabsf(attack.pos.x) <= g_Playfield->area.width * 0.5f - 64.0f);
    const VEC3 landed = attack.pos;
    for (int32_t i = 0; i < 20; i++) {
        CHECK(M_Step(&attack));
    }
    CHECK_EQ_INT(M_TakeThreats(), 0);
    CHECK(M_Step(&attack));
    CHECK_EQ_INT(M_TakeThreats(), 1);
    const PLAYER_THREAT *const threat = &g_Players[SIDE_P2].threats.items[0];
    CHECK(threat->radius == 13.0f);
    CHECK(attack.pos.x == landed.x && attack.pos.y == landed.y + 2.0f);
    for (int32_t i = 0; i < 10; i++) {
        CHECK(M_Step(&attack));
    }
    CHECK(landed.x < 0.0f ? attack.pos.x < landed.x : attack.pos.x > landed.x);
    M_Run(&attack);
    CHECK(attack.pos.y >= 464.0f);
    M_End(&attack);
    M_Teardown();
}

TEST(yuukas_flower_falls_as_a_circle_of_28_or_18)
{
    M_Setup("yuuka_flower");
    const EX_ATTACK_TYPE *const type = g_PlayerCharacterYuuka.ex_attacks[0];
    EX_ATTACK attack = M_Start(type, SIDE_P1, m_From);
    CHECK_EQ_INT(M_Land(&attack), 92);
    CHECK(attack.pos.y >= 0.0f && attack.pos.y < 128.0f);
    for (int32_t i = 0; i < 20; i++) {
        CHECK(M_Step(&attack));
    }
    CHECK_EQ_INT(M_TakeThreats(), 0);
    float y = attack.pos.y;
    CHECK(M_Step(&attack));
    CHECK_EQ_INT(M_TakeThreats(), 1);
    const float radius = g_Players[SIDE_P2].threats.items[0].radius;
    CHECK(radius == 28.0f || radius == 18.0f);
    const float speed = attack.pos.y - y;
    CHECK(speed >= 0.5f && speed < 2.5f);
    y = attack.pos.y;
    CHECK(M_Step(&attack));
    CHECK_EQ_INT(M_TakeThreats(), 1);
    CHECK(g_Players[SIDE_P2].threats.items[0].radius == radius);
    CHECK(M_Near(attack.pos.y - y, speed));
    M_Run(&attack);
    CHECK(attack.pos.y >= 512.0f);
    M_End(&attack);
    M_Teardown();
}

TEST(youmus_mine_sits_near_the_player_as_a_circle_of_14_for_280_frames)
{
    M_Setup("youmu_mine");
    CHECK(Result_Log(EffectPool_Register(SIDE_P2), LOG_LEVEL_ERROR));
    const EX_ATTACK_TYPE *const type = g_PlayerCharacterYoumu.ex_attacks[0];
    EX_ATTACK attack = M_Start(type, SIDE_P1, m_From);
    CHECK_EQ_INT(M_Land(&attack), 182);
    CHECK(fabsf(attack.pos.x) <= 128.0f);
    CHECK(attack.pos.y >= 384.0f - 128.0f && attack.pos.y <= 432.0f);
    for (int32_t i = 0; i < 20; i++) {
        CHECK(M_Step(&attack));
    }
    CHECK_EQ_INT(M_TakeThreats(), 0);
    int32_t hits = 0;
    while (M_Step(&attack)) {
        if (M_TakeThreats() != 0) {
            const PLAYER_THREAT *const threat =
                &g_Players[SIDE_P2].threats.items[0];
            CHECK(threat->radius == 14.0f);
            CHECK(threat->pos.x == attack.pos.x);
            hits++;
        }
    }
    CHECK_EQ_INT(hits, 281);
    M_End(&attack);
    EffectPool_Remove(SIDE_P2);
    M_Teardown();
}

TEST(marisas_drop_spawns_her_sub_8_on_the_bottom_as_it_lands)
{
    EclSetup_Prepare("marisa_drop");
    EclBuilder_BeginSub(&g_EclSetupEnemy);
    int32_t sub = 0;
    for (int32_t i = 0; i <= 8; i++) {
        sub = EclBuilder_BeginSub(&g_EclSetupCharacter);
    }
    ECL_NOARGS(&g_EclSetupCharacter, sub, 1000, ECL_OP_NOP);
    EclSetup_Register();
    const EX_ATTACK_TYPE *const type = g_PlayerCharacterMarisa.ex_attacks[0];
    EX_ATTACK attack = M_Start(type, SIDE_P1, m_From);
    CHECK_EQ_INT(M_Run(&attack), 92);
    const ENEMY *spawned = nullptr;
    for (int32_t i = 0; i < ENEMY_COUNT; i++) {
        const ENEMY *const enemy = &g_EnemyPools[SIDE_P2].enemies[i];
        if (enemy->flags.active) {
            CHECK(spawned == nullptr);
            spawned = enemy;
        }
    }
    CHECK(spawned != nullptr);
    CHECK(spawned->move.pos.x == attack.pos.x);
    CHECK(spawned->move.pos.y == 448.0f);
    CHECK_EQ_INT(spawned->life, 20);
    CHECK(spawned->script.state.vars.floats[0] == -MATH_HALF_PI);
    M_End(&attack);
    EclSetup_Teardown();
}

// The attacks that fire

TEST(lyricas_burst_fires_two_rings_of_8_20_frames_after_it_lands)
{
    M_Setup("lyrica_burst");
    const EX_ATTACK_TYPE *const type = g_PlayerCharacterLyrica.ex_attacks[0];
    EX_ATTACK attack = M_Start(type, SIDE_P1, m_From);
    CHECK_EQ_INT(M_Land(&attack), 92);
    CHECK_EQ_INT(M_Run(&attack), 21);
    CHECK_EQ_INT(M_CountBullets(SIDE_P2), 16);
    CHECK_EQ_INT(M_CountBullets(SIDE_P1), 0);
    M_End(&attack);
    M_Teardown();
}

TEST(komachis_spiral_fires_a_ring_of_8_every_other_frame_for_30)
{
    M_Setup("komachi_spiral");
    const EX_ATTACK_TYPE *const type = g_PlayerCharacterKomachi.ex_attacks[0];
    EX_ATTACK attack = M_Start(type, SIDE_P1, m_From);
    CHECK_EQ_INT(M_Land(&attack), 92);
    CHECK(!attack.vms[0].visible);
    CHECK(M_Step(&attack));
    CHECK_EQ_INT(M_CountBullets(SIDE_P2), 0);
    CHECK(M_Step(&attack));
    CHECK_EQ_INT(M_CountBullets(SIDE_P2), 8);
    CHECK_EQ_INT(M_Run(&attack), 28);
    CHECK_EQ_INT(M_CountBullets(SIDE_P2), 8 * 14);
    M_End(&attack);
    M_Teardown();
}

TEST(merlins_horn_fires_one_bullet_every_3_frames_until_frame_60)
{
    M_Setup("merlin_horn");
    const EX_ATTACK_TYPE *const type = g_PlayerCharacterMerlin.ex_attacks[0];
    EX_ATTACK attack = M_Start(type, SIDE_P1, m_From);
    CHECK_EQ_INT(M_Land(&attack), 92);
    for (int32_t i = 0; i < 20; i++) {
        CHECK(M_Step(&attack));
    }
    CHECK_EQ_INT(M_CountBullets(SIDE_P2), 0);
    CHECK_EQ_INT(M_Run(&attack), 41);
    // On frames 21, 24 and so on to 60.
    CHECK_EQ_INT(M_CountBullets(SIDE_P2), 14);
    M_End(&attack);
    M_Teardown();
}

TEST(lunasas_violin_fires_one_bullet_every_3_frames_until_frame_50)
{
    M_Setup("lunasa_violin");
    const EX_ATTACK_TYPE *const type = g_PlayerCharacterLunasa.ex_attacks[0];
    EX_ATTACK attack = M_Start(type, SIDE_P1, m_From);
    CHECK_EQ_INT(M_Land(&attack), 92);
    CHECK(attack.pos.y >= 200.0f && attack.pos.y < 328.0f);
    CHECK_EQ_INT(M_Run(&attack), 51);
    // On frames 21, 24 and so on to 51, the frame that ends it.
    CHECK_EQ_INT(M_CountBullets(SIDE_P2), 11);
    M_End(&attack);
    M_Teardown();
}

// The attacks that cross a side

TEST(sakuyas_knives_send_a_twin_that_hits_as_five_circles_from_frame_30)
{
    M_Setup("sakuya_knives");
    Session_SetCharacter(SIDE_P1, CHARACTER_SAKUYA);
    CHECK(Result_Log(ExAttack_Register(), LOG_LEVEL_ERROR));
    ExAttack_Send(3, SIDE_P1, m_From);
    for (int32_t i = 0; i < 30; i++) {
        Chain_RunCalc();
        CHECK_EQ_INT(M_TakeThreats(), 0);
    }
    Chain_RunCalc();
    CHECK_EQ_INT(g_Players[SIDE_P2].threats.count, 5);
    for (int32_t i = 0; i < 5; i++) {
        CHECK(g_Players[SIDE_P2].threats.items[i].radius == 12.0f);
    }
    M_TakeThreats();
    int32_t frames = 0;
    while (frames < 1000) {
        Chain_RunCalc();
        frames++;
        if (M_TakeThreats() == 0) {
            break;
        }
    }
    CHECK(frames > 1 && frames < 1000);
    ExAttack_Remove();
    M_Teardown();
}

TEST(mystias_rings_have_columns_by_the_senders_shot_level)
{
    M_Setup("mystia_rings");
    Session_SetDifficulty(0);
    M_Player(SIDE_P1)->state.level = 10;
    M_Player(SIDE_P1)->state.base_level = 1;
    // Type 8, from an enemy on P2's side, lands on the right.
    const EX_ATTACK_TYPE *const type = g_PlayerCharacterMystia.ex_attacks[2];
    const VEC3 pos = { 0.0f, 100.0f, 0.0f };
    EX_ATTACK attack = M_Start(type, SIDE_P2, pos);
    M_Land(&attack);
    CHECK(attack.pos.x == 144.0f && attack.pos.y == 192.0f);
    int32_t frames = 0;
    while (M_CountBullets(SIDE_P2) == 0 && frames < 100) {
        CHECK(M_Step(&attack));
        frames++;
    }
    // It fires once its timer, from 0 as it lands, reaches 30.
    CHECK_EQ_INT(frames, 30);
    CHECK_EQ_INT(M_CountBullets(SIDE_P2), 10 / 5 + 2);
    M_Player(SIDE_P1)->state.level = 15;
    for (int32_t i = 0; i < 10; i++) {
        CHECK(M_Step(&attack));
    }
    CHECK_EQ_INT(M_CountBullets(SIDE_P2), 4 + 15 / 5 + 2);
    M_End(&attack);
    M_Teardown();
}

TEST(mystias_swoop_crosses_from_the_edge_firing_pairs)
{
    M_Setup("mystia_swoop");
    const EX_ATTACK_TYPE *const type = g_PlayerCharacterMystia.ex_attacks[0];
    EX_ATTACK attack = M_Start(type, SIDE_P1, m_From);
    CHECK_EQ_INT(M_Land(&attack), 92);
    CHECK(fabsf(attack.pos.x) == 144.0f);
    CHECK(attack.pos.y >= 0.0f && attack.pos.y < 320.0f);
    const VEC3 landed = attack.pos;
    for (int32_t i = 0; i < 21; i++) {
        CHECK(M_Step(&attack));
    }
    // It heads across, within 30 degrees, at 1.5.
    const float dx = attack.pos.x - landed.x;
    CHECK(landed.x < 0.0f ? dx > 1.29f : dx < -1.29f);
    CHECK(M_Near(Vec3_Length(Vec3_Sub(attack.pos, landed)), 1.5f));
    M_Run(&attack);
    const int32_t bullets = M_CountBullets(SIDE_P2);
    CHECK(bullets > 0 && bullets % 2 == 0);
    M_End(&attack);
    M_Teardown();
}

TEST(mystias_stream_from_an_enemy_heads_at_the_sends_heading)
{
    M_Setup("mystia_stream");
    CHECK(Result_Log(ExAttack_Register(), LOG_LEVEL_ERROR));
    const VEC3 pos = { 32.0f, 100.0f, 0.0f };
    const EX_ATTACK_AIM aim = { .heading = MATH_HALF_PI };
    ExAttack_SendFromEnemy(12, SIDE_P2, pos, aim);
    const EX_ATTACK *const attack = &g_ExAttacks->attacks[0];
    CHECK(attack->aim.heading == MATH_HALF_PI);
    for (int32_t i = 0; i < 22; i++) {
        Chain_RunCalc();
    }
    CHECK(attack->pos.x == pos.x && attack->pos.y == pos.y);
    Chain_RunCalc();
    CHECK(M_Near(attack->pos.x, pos.x));
    CHECK(M_Near(attack->pos.y, pos.y + 1.5f));
    // One bullet every 10 frames, from frame 30.
    for (int32_t i = 0; i < 8; i++) {
        Chain_RunCalc();
    }
    CHECK_EQ_INT(M_CountBullets(SIDE_P2), 0);
    Chain_RunCalc();
    CHECK_EQ_INT(M_CountBullets(SIDE_P2), 1);
    for (int32_t i = 0; i < 10; i++) {
        Chain_RunCalc();
    }
    CHECK_EQ_INT(M_CountBullets(SIDE_P2), 2);
    ExAttack_Remove();
    M_Teardown();
}

TEST(ayas_gust_dives_at_the_player_trailing_three_sprites)
{
    M_Setup("aya_gust");
    const EX_ATTACK_TYPE *const type = g_PlayerCharacterAya.ex_attacks[0];
    EX_ATTACK attack = M_Start(type, SIDE_P1, m_From);
    CHECK_EQ_INT(attack.vm_count, 4);
    CHECK_EQ_INT(M_Land(&attack), 92);
    CHECK(attack.pos.y >= 0.0f && attack.pos.y < 128.0f);
    for (int32_t i = 0; i < 20; i++) {
        CHECK(M_Step(&attack));
    }
    CHECK_EQ_INT(M_TakeThreats(), 0);
    const VEC3 player = g_Players[SIDE_P2].pos;
    const float distance = Vec3_Length(Vec3_Sub(player, attack.pos));
    CHECK(M_Step(&attack));
    CHECK_EQ_INT(M_TakeThreats(), 1);
    CHECK(g_Players[SIDE_P2].threats.items[0].radius == 12.0f);
    for (int32_t i = 0; i < 8; i++) {
        CHECK(M_Step(&attack));
    }
    CHECK(Vec3_Length(Vec3_Sub(player, attack.pos)) < distance);
    // The trail lies behind, the further sprites further back.
    const float near = attack.vms[1].pos_offset.y;
    CHECK(near < 0.0f && attack.vms[3].pos_offset.y < near);
    M_Run(&attack);
    CHECK(attack.pos.y >= 480.0f);
    M_End(&attack);
    M_Teardown();
}

// The bursts and the discs

TEST(reisens_burst_opens_near_the_player_and_hits_for_29_frames)
{
    M_Setup("reisen_burst");
    const EX_ATTACK_TYPE *const type = g_PlayerCharacterReisen.ex_attacks[1];
    const EX_ATTACK_AIM aim = {
        .landing = { 0.0f, 320.0f, 0.0f },
        .heading = MATH_HALF_PI,
    };
    EX_ATTACK attack = M_StartAimed(type, SIDE_P2, m_From, aim);
    M_Land(&attack);
    CHECK(attack.pos.x == 0.0f && attack.pos.y == 320.0f);
    // Lands 64 above the player, then bursts on its first fall.
    CHECK(M_Step(&attack));
    CHECK(!attack.vms[0].shown);
    CHECK(M_Step(&attack));
    CHECK_EQ_INT(M_TakeThreats(), 0);
    float radius = 0.0f;
    int32_t hits = 0;
    for (int32_t i = 0; i < 40 && M_Step(&attack); i++) {
        if (M_TakeThreats() == 0) {
            continue;
        }
        const float hit = g_Players[SIDE_P2].threats.items[0].radius;
        CHECK(hit > radius);
        if (hits == 0) {
            const float t = 1.0f - 2.0f * 0.020833334f;
            CHECK(M_Near(hit, (1.0f - t * t) * 64.0f * 0.8f));
        }
        radius = hit;
        hits++;
    }
    CHECK_EQ_INT(hits, 29);
    M_End(&attack);
    M_Teardown();
}

TEST(medicines_poison_slows_the_player_within_64_from_frame_21)
{
    M_Setup("medicine_poison");
    const EX_ATTACK_TYPE *const type = g_PlayerCharacterMedicine.ex_attacks[0];
    EX_ATTACK attack = M_Start(type, SIDE_P1, m_From);
    M_Land(&attack);
    CHECK(!attack.vms[0].visible);
    PLAYER *const player = M_Player(SIDE_P2);
    player->pos = Vec3_Add(attack.pos, (VEC3) { 60.0f, 0.0f, 0.0f });
    player->move.frame_scale_x = 1.0f;
    player->move.frame_scale_y = 1.0f;
    for (int32_t i = 0; i < 20; i++) {
        CHECK(M_Step(&attack));
    }
    CHECK(player->move.frame_scale_x == 1.0f);
    CHECK(M_Step(&attack));
    CHECK(M_Near(player->move.frame_scale_x, 0.4f));
    CHECK(M_Near(player->move.frame_scale_y, 0.4f));
    player->move.frame_scale_x = 1.0f;
    player->pos = Vec3_Add(attack.pos, (VEC3) { 65.0f, 0.0f, 0.0f });
    CHECK(M_Step(&attack));
    CHECK(player->move.frame_scale_x == 1.0f);
    player->move.frame_scale_y = 1.0f;
    M_End(&attack);
    M_Teardown();
}

TEST(eikis_mirror_doubles_the_bullets_within_32_but_type_0x14a)
{
    M_Setup("eiki_mirror");
    const EX_ATTACK_TYPE *const type = g_PlayerCharacterEiki.ex_attacks[0];
    EX_ATTACK attack = M_Start(type, SIDE_P1, m_From);
    M_Land(&attack);
    BULLET_SHOOTER shooter;
    BulletPool_ResetShooter(&shooter);
    shooter.pos = attack.pos;
    shooter.columns = 1;
    shooter.rows = 1;
    BULLET *const near =
        BulletPool_FirePattern(SIDE_P2, BULLET_SET_ATTACK, &shooter);
    shooter.pos = Vec3_Add(attack.pos, (VEC3) { 0.0f, 31.0f, 0.0f });
    BULLET *const skipped =
        BulletPool_FirePattern(SIDE_P2, BULLET_SET_ATTACK, &shooter);
    skipped->sprites.first_sprite = EFFECT_FIRST_SCRIPT + 0x14a;
    shooter.pos = Vec3_Add(attack.pos, (VEC3) { 0.0f, 33.0f, 0.0f });
    BulletPool_FirePattern(SIDE_P2, BULLET_SET_ATTACK, &shooter);
    CHECK_EQ_INT(M_CountBullets(SIDE_P2), 3);
    CHECK(M_Step(&attack));
    CHECK_EQ_INT(M_CountBullets(SIDE_P2), 4);
    CHECK(near->doubled);
    CHECK(!skipped->doubled);
    CHECK(M_Step(&attack));
    CHECK_EQ_INT(M_CountBullets(SIDE_P2), 4);
    M_End(&attack);
    M_Teardown();
}

TEST(reisens_aimed_burst_from_an_enemy_lands_where_the_send_aims)
{
    M_Setup("reisen_aimed");
    CHECK(Result_Log(ExAttack_Register(), LOG_LEVEL_ERROR));
    const EX_ATTACK_AIM aim = {
        .landing = { 40.0f, 300.0f, 0.0f },
        .heading = MATH_HALF_PI,
    };
    Playfield_SetCamera(SIDE_P2);
    ExAttack_SendFromEnemy(22, SIDE_P2, m_From, aim);
    const EX_ATTACK *const attack = &g_ExAttacks->attacks[0];
    CHECK(attack->active);
    // It leaves the target's view the camera.
    CHECK_EQ_INT(g_Playfield->camera, SIDE_P2);
    CHECK(attack->aim.landing.x == 40.0f && attack->aim.landing.y == 300.0f);
    for (int32_t i = 0; i < 91; i++) {
        Chain_RunCalc();
    }
    CHECK_EQ_INT(attack->layer, SIDE_SHARED);
    Chain_RunCalc();
    CHECK_EQ_INT(attack->layer, SIDE_P2);
    CHECK(attack->pos.x == 40.0f && attack->pos.y == 300.0f);
    ExAttack_Remove();
    M_Teardown();
}
