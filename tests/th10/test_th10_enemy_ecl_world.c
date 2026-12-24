#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th10/fakes/fake.h"
#include "tests/th10/th10_anm_builder.h"
#include "tests/th10/th10_data.h"
#include "tests/th10/th10_ecl_builder.h"
#include "th10/anm.h"
#include "th10/bullet_pool.h"
#include "th10/data.h"
#include "th10/enemy/ecl/file.h"
#include "th10/enemy/ecl/vars.h"
#include "th10/enemy/pool.h"
#include "th10/game_time.h"
#include "th10/gui.h"
#include "th10/render.h"
#include "th10/session.h"
#include "th10/sound.h"

#include "core/base/memory.h"
#include "stg/chain.h"

#include <math.h>

#define M_SPRITE 3
#define M_STOP 63

static const TH10_DATA_FILE m_Version = { "th10_0100a.ver", "0100a" };
static uint8_t m_Bytes[4096] = {};
static char *m_Directory;

// Registers the bullet and enemy pools with a bullet.anm whose script 0
// stops on an 8 by 8 sprite, and an ECL file of main and a sub "next" that
// waits, and spawns an enemy at (0, 100) running main.
static ENEMY *M_SpawnWith(
    const char *const case_name, const TH10_ECL_INSTR *const main,
    const int32_t count, const ENEMY_SPAWN *const spawn)
{
    static ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 64, 64, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 8.0f, 8.0f);
    const int32_t script = AnmBuilder_BeginScript(anm, 0);
    const uint32_t sprite = 0;
    AnmBuilder_Instr(anm, script, M_SPRITE, 0, 0, &sprite, 1);
    AnmBuilder_Instr(anm, script, M_STOP, 0, 0, nullptr, 0);
    AnmBuilder_End(anm, script);
    m_Directory = TestDir_Prepare(case_name);
    Th10Data_WriteArchive(m_Directory, &m_Version, 1);
    AnmBuilder_WriteFile(&builder, m_Directory, "bullet.anm");
    static const TH10_ECL_INSTR next[] = {
        {
            .opcode = ECL_OP_WAIT,
            .arg_count = 1,
            .word_count = 1,
            .words = { { 1000 } },
        },
        { .opcode = ECL_OP_DELETE },
    };
    const TH10_ECL_SUB subs[] = {
        { "main", main, count },
        { "next", next, 2 },
    };
    Th10Data_WriteFile(
        m_Directory, "stage01.ecl", m_Bytes,
        Th10Ecl_Build(m_Bytes, sizeof(m_Bytes), nullptr, 0, subs, 2));
    GfxRecorder_Start();
    CHECK(Result_Log(Th10Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    CHECK(Result_Log(BulletPool_Register(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(EnemyPool_Register(1), LOG_LEVEL_ERROR));
    return EnemyPool_Spawn(spawn, EnemyEcl_FindSub("main"));
}

static ENEMY *M_Spawn(
    const char *const case_name, const TH10_ECL_INSTR *const main,
    const int32_t count)
{
    const ENEMY_SPAWN spawn = { .pos = { 0.0f, 100.0f, 0.0f } };
    return M_SpawnWith(case_name, main, count, &spawn);
}

static void M_Teardown(void)
{
    EnemyPool_Remove();
    BulletPool_Remove();
    Chain_Shutdown();
    Anm_Shutdown();
    Th10Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

static TH10_ECL_INSTR M_Int3(
    const int16_t opcode, const int32_t a, const int32_t b, const int32_t c)
{
    return (TH10_ECL_INSTR) {
        .opcode = opcode,
        .arg_count = 3,
        .word_count = 3,
        .words = { { a }, { b }, { c } },
    };
}

static const TH10_ECL_INSTR m_Wait = {
    .opcode = ECL_OP_WAIT,
    .arg_count = 1,
    .word_count = 1,
    .words = { { 1000 } },
};

// Ends a sub after m_Wait, so the VM never runs past its last instruction.
static const TH10_ECL_INSTR m_Delete = { .opcode = ECL_OP_DELETE };

static TH10_ECL_INSTR M_At(const int32_t time, TH10_ECL_INSTR instr)
{
    instr.time = time;
    return instr;
}

TEST(effect_at_starts_offset_to_the_enemy)
{
    const TH10_ECL_INSTR main[] = {
        M_Int3(ECL_OP_EFFECT_AT, 0, 0, 0),
        m_Wait,
        m_Delete,
    };
    M_Spawn("th10/enemy/ecl/world/effect_at", main, 3);
    Anm_UpdatePrimary();
    const ANM_VM *const effect = Anm_GetLayer(6);
    CHECK(effect != nullptr);
    CHECK(effect->pos_offset.x == 224.0f && effect->pos_offset.y == 116.0f);
    M_Teardown();
}

TEST(sprites_follow_the_enemy_in_screen_pixels_unless_unscrolled)
{
    const TH10_ECL_INSTR main[] = {
        M_Int3(ECL_OP_SELECT_ANM, 0, 0, 0),
        M_Int3(ECL_OP_SET_SPRITE, 0, 0, 0),
        m_Wait,
        m_Delete,
    };
    const ENEMY *const enemy =
        M_Spawn("th10/enemy/ecl/world/sprite_pos", main, 4);
    Chain_RunCalc();
    const ANM_VM *const vm = Anm_Find(enemy->sprites[0]);
    CHECK(vm->pos_offset.x == 224.0f && vm->pos_offset.y == 116.0f);
    M_Teardown();

    const TH10_ECL_INSTR unscrolled_main[] = {
        M_Int3(ECL_OP_SET_FLAGS, ENEMY_FLAG_UNSCROLLED, 0, 0),
        M_Int3(ECL_OP_SELECT_ANM, 0, 0, 0),
        M_Int3(ECL_OP_SET_SPRITE, 0, 0, 0),
        m_Wait,
        m_Delete,
    };
    const ENEMY *const unscrolled =
        M_Spawn("th10/enemy/ecl/world/sprite_pos_3d", unscrolled_main, 5);
    Chain_RunCalc();
    const ANM_VM *const unscrolled_vm = Anm_Find(unscrolled->sprites[0]);
    CHECK(
        unscrolled_vm->pos_offset.x == 0.0f
        && unscrolled_vm->pos_offset.y == 100.0f);
    M_Teardown();
}

TEST(a_hit_flashes_sprite_0_blue_for_a_frame)
{
    const TH10_ECL_INSTR main[] = {
        M_Int3(ECL_OP_SELECT_ANM, 0, 0, 0),
        M_Int3(ECL_OP_SET_SPRITE, 0, 0, 0),
        m_Wait,
        m_Delete,
    };
    const ENEMY_SPAWN spawn = { .pos = { 0.0f, 100.0f, 0.0f }, .life = 100 };
    const ENEMY *const enemy =
        M_SpawnWith("th10/enemy/ecl/world/hit_flash", main, 4, &spawn);
    Chain_RunCalc();
    const ANM_VM *const vm = Anm_Find(enemy->sprites[0]);
    CHECK(!vm->use_color2);
    fake_PlayerState.state = PLAYER_ALIVE;
    fake_Player.damage = 1;
    Chain_RunCalc();
    CHECK(vm->use_color2);
    CHECK_EQ_INT((int32_t)vm->color2, (int32_t)0xff0000ffu);
    Chain_RunCalc();
    CHECK(!vm->use_color2);
    fake_Player.damage = 0;
    fake_PlayerState.state = PLAYER_RESPAWNING;
    M_Teardown();
}

TEST(effect_back_at_starts_offset_to_the_enemy)
{
    const TH10_ECL_INSTR main[] = {
        M_Int3(ECL_OP_EFFECT_BACK_AT, 0, 0, 0),
        m_Wait,
        m_Delete,
    };
    M_Spawn("th10/enemy/ecl/world/effect_back_at", main, 3);
    Anm_UpdatePrimary();
    const ANM_VM *const effect = Anm_GetLayer(6);
    CHECK(effect != nullptr);
    CHECK(effect->pos_offset.x == 224.0f && effect->pos_offset.y == 116.0f);
    M_Teardown();
}

TEST(effect_rotated_starts_offset_and_turned)
{
    TH10_ECL_INSTR rotated = M_Int3(ECL_OP_EFFECT_ROTATED, 0, 0, 0);
    rotated.words[2].f = 1.5f;
    const TH10_ECL_INSTR main[] = { rotated, m_Wait, m_Delete };
    M_Spawn("th10/enemy/ecl/world/effect_rotated", main, 3);
    Anm_UpdatePrimary();
    const ANM_VM *const effect = Anm_GetLayer(6);
    CHECK(effect != nullptr);
    CHECK(effect->pos_offset.x == 224.0f && effect->pos_offset.y == 116.0f);
    CHECK(effect->rotation.z == 1.5f);
    M_Teardown();
}

TEST(a_3d_enemy_spawns_where_its_position_projects_to)
{
    TH10_ECL_INSTR diver = { .opcode = ECL_OP_SPAWN_3D, .arg_count = 7 };
    diver.word_count = Th10Ecl_PutName(diver.words, "next");
    diver.words[diver.word_count++].f = 0.0f;
    diver.words[diver.word_count++].f = 0.0f;
    diver.words[diver.word_count++].f = 0.0f;
    diver.words[diver.word_count++].i = 10;
    diver.words[diver.word_count++].i = 0;
    diver.words[diver.word_count++].i = -1;
    TH10_ECL_INSTR child = { .opcode = ECL_OP_SPAWN, .arg_count = 6 };
    child.word_count = Th10Ecl_PutName(child.words, "next");
    child.words[child.word_count++].f = 0.0f;
    child.words[child.word_count++].f = -100.0f;
    child.words[child.word_count++].i = 5;
    child.words[child.word_count++].i = 0;
    child.words[child.word_count++].i = -1;
    // The enemy at (0, 100), made 3D, spawns one at the stage's origin,
    // which projects to the middle of the play area, and a 3D one there.
    const TH10_ECL_INSTR main[] = {
        M_Int3(ECL_OP_SET_FLAGS, ENEMY_FLAG_UNSCROLLED, 0, 0),
        child,
        diver,
        m_Wait,
        m_Delete,
    };
    Render_Reset();
    RENDER_CAMERA *const camera = Render_GetCamera(RENDER_STAGE_PLAY_AREA);
    camera->position = (VEC3) { 0.0f, 0.0f, -100.0f };
    camera->direction = (VEC3) { 0.0f, 0.0f, 1.0f };
    M_Spawn("th10/enemy/ecl/world/spawn_3d", main, 5);
    CHECK_EQ_INT(g_EnemyPool->count, 3);
    const ENEMY *const spawned = g_EnemyPool->first;
    CHECK_EQ_INT(spawned->life, 5);
    CHECK(!(spawned->flags & ENEMY_FLAG_UNSCROLLED));
    CHECK(fabsf(spawned->final.pos.x) < 0.01f);
    CHECK(fabsf(spawned->final.pos.y - 224.0f) < 0.01f);
    const ENEMY *const diving = spawned->next;
    CHECK(diving != nullptr && (diving->flags & ENEMY_FLAG_UNSCROLLED));
    CHECK(diving->final.pos.z == 0.0f);
    M_Teardown();
}

TEST(intangible_hides_the_sprites_until_cleared)
{
    const TH10_ECL_INSTR main[] = {
        M_Int3(ECL_OP_SELECT_ANM, 0, 0, 0),
        M_Int3(ECL_OP_SET_SPRITE, 0, 0, 0),
        M_Int3(ECL_OP_SET_FLAGS, ENEMY_FLAG_INTANGIBLE, 0, 0),
        M_Int3(ECL_OP_SET_SPRITE, 1, 0, 0),
        M_At(2, M_Int3(ECL_OP_CLEAR_FLAGS, ENEMY_FLAG_INTANGIBLE, 0, 0)),
        m_Wait,
        m_Delete,
    };
    const ENEMY *const enemy =
        M_Spawn("th10/enemy/ecl/world/intangible", main, 7);
    CHECK(enemy->flags & ENEMY_FLAG_INTANGIBLE);
    CHECK(!Anm_Find(enemy->sprites[0])->shown);
    CHECK(!Anm_Find(enemy->sprites[1])->shown);
    Chain_RunCalc();
    Chain_RunCalc();
    Chain_RunCalc();
    CHECK(!(enemy->flags & ENEMY_FLAG_INTANGIBLE));
    CHECK(Anm_Find(enemy->sprites[0])->shown);
    CHECK(Anm_Find(enemy->sprites[1])->shown);
    M_Teardown();
}

TEST(select_by_difficulty_picks_the_operand_of_the_difficulty)
{
    TH10_ECL_INSTR select_int =
        M_Int3(ECL_OP_SELECT_BY_DIFFICULTY_INT, 0, 0, 0);
    select_int.param_mask = 1;
    select_int.arg_count = 5;
    select_int.word_count = 5;
    select_int.words[0].i = ECL_VAR_I0;
    for (int32_t i = 1; i < 5; i++) {
        select_int.words[i].i = i * 10;
    }
    TH10_ECL_INSTR select_float = select_int;
    select_float.opcode = ECL_OP_SELECT_BY_DIFFICULTY_FLOAT;
    select_float.words[0].f = (float)ECL_VAR_F2;
    for (int32_t i = 1; i < 5; i++) {
        select_float.words[i].f = (float)i * 0.5f;
    }
    const TH10_ECL_INSTR main[] = {
        select_int,
        select_float,
        m_Wait,
        m_Delete,
    };
    Session_Reset();
    Session_SetDifficulty(DIFFICULTY_EXTRA);
    const ENEMY *const enemy =
        M_Spawn("th10/enemy/ecl/world/difficulty", main, 4);
    CHECK_EQ_INT(enemy->int_vars[0], 40);
    CHECK(enemy->float_vars[2] == 2.0f);
    M_Teardown();
    Session_SetDifficulty(DIFFICULTY_HARD);
    M_Spawn("th10/enemy/ecl/world/difficulty_hard", main, 4);
    CHECK_EQ_INT(g_EnemyPool->first->int_vars[0], 30);
    CHECK(g_EnemyPool->first->float_vars[2] == 1.5f);
    Session_Reset();
    M_Teardown();
}

// Returns an instruction of opcode that sets variable var, with the
// operands after it given.
static TH10_ECL_INSTR M_RankOp(
    const int16_t opcode, const ECL_ARG var, const ECL_ARG *const values,
    const int32_t count)
{
    TH10_ECL_INSTR instr = { .opcode = opcode, .param_mask = 1 };
    instr.words[0] = var;
    for (int32_t i = 0; i < count; i++) {
        instr.words[i + 1] = values[i];
    }
    instr.arg_count = (uint8_t)(count + 1);
    instr.word_count = count + 1;
    return instr;
}

// Spawns an enemy that runs the rank opcodes at rank, with I0 and F0 at 7
// and I1 and F1 at 9 before they run.
static const ENEMY *M_SpawnAtRank(const char *const name, const int32_t rank)
{
    const ECL_ARG ints[] = { { 10 }, { 20 }, { 30 }, { 40 } };
    const ECL_ARG floats[] = {
        { .f = 1.0f },
        { .f = 2.0f },
        { .f = 3.0f },
        { .f = 4.0f },
    };
    const ECL_ARG int_span[] = { { 0 }, { 100 } };
    const ECL_ARG float_span[] = { { .f = 1.0f }, { .f = 3.0f } };
    const ECL_ARG i0 = { ECL_VAR_I0 };
    const ECL_ARG i1 = { ECL_VAR_I1 };
    const ECL_ARG i2 = { ECL_VAR_I2 };
    const ECL_ARG f0 = { .f = (float)ECL_VAR_F0 };
    const ECL_ARG f1 = { .f = (float)ECL_VAR_F1 };
    const ECL_ARG f2 = { .f = (float)ECL_VAR_F2 };
    const TH10_ECL_INSTR main[] = {
        M_RankOp(ECL_OP_SELECT_BY_RANK_INT_3, i0, ints, 2),
        M_RankOp(ECL_OP_SELECT_BY_RANK_INT_5, i1, ints, 4),
        M_RankOp(ECL_OP_LERP_BY_RANK_INT, i2, int_span, 2),
        M_RankOp(ECL_OP_SELECT_BY_RANK_FLOAT_3, f0, floats, 2),
        M_RankOp(ECL_OP_SELECT_BY_RANK_FLOAT_5, f1, floats, 4),
        M_RankOp(ECL_OP_LERP_BY_RANK_FLOAT, f2, float_span, 2),
        m_Wait,
        m_Delete,
    };
    Session_Reset();
    Session_AddRank(rank);
    const ENEMY_SPAWN spawn = {
        .pos = { 0.0f, 100.0f, 0.0f },
        .int_vars = { 7, 9 },
        .float_vars = { 7.0f, 9.0f },
    };
    return M_SpawnWith(name, main, 8, &spawn);
}

TEST(rank_opcodes_pick_or_blend_operands_by_the_rank)
{
    const ENEMY *enemy = M_SpawnAtRank("th10/enemy/ecl/world/rank_high", 600);
    CHECK_EQ_INT(enemy->int_vars[0], 20);
    CHECK_EQ_INT(enemy->int_vars[1], 40);
    CHECK_EQ_INT(enemy->int_vars[2], 79);
    CHECK(enemy->float_vars[0] == 2.0f);
    CHECK(enemy->float_vars[1] == 4.0f);
    CHECK(enemy->float_vars[2] == 2.5859375f);
    M_Teardown();
    // Below their thresholds the opcodes read operand 0, the variable itself.
    enemy = M_SpawnAtRank("th10/enemy/ecl/world/rank_low", -1024);
    CHECK_EQ_INT(enemy->int_vars[0], 7);
    CHECK_EQ_INT(enemy->int_vars[1], 9);
    CHECK_EQ_INT(enemy->int_vars[2], 0);
    CHECK(enemy->float_vars[0] == 7.0f);
    CHECK(enemy->float_vars[1] == 9.0f);
    CHECK(enemy->float_vars[2] == 1.0f);
    M_Teardown();
    enemy = M_SpawnAtRank("th10/enemy/ecl/world/rank_middle", -300);
    CHECK_EQ_INT(enemy->int_vars[1], 10);
    CHECK_EQ_INT(enemy->int_vars[2], 35);
    CHECK(enemy->float_vars[1] == 1.0f);
    M_Teardown();
    Session_Reset();
}

TEST(play_sound_queues_the_sound_panned_to_the_enemy)
{
    Sound_Reset();
    const TH10_ECL_INSTR main[] = {
        M_Int3(ECL_OP_PLAY_SOUND, 7, 0, 0),
        m_Wait,
        m_Delete,
    };
    M_Spawn("th10/enemy/ecl/world/sound", main, 3);
    CHECK_EQ_INT(g_SoundEvents->queue[0], 7);
    CHECK_EQ_INT(g_SoundEvents->pan_counts[0], 1);
    Sound_Reset();
    M_Teardown();
}

TEST(screen_effect_shakes_the_screen)
{
    Render_SetShake((VEC2) {});
    const TH10_ECL_INSTR main[] = {
        M_Int3(ECL_OP_SCREEN_EFFECT, 30, 8, 8),
        m_Wait,
        m_Delete,
    };
    M_Spawn("th10/enemy/ecl/world/shake", main, 3);
    bool shook = false;
    for (int32_t i = 0; i < 10; i++) {
        Chain_RunCalc();
        const VEC2 shake = Render_GetShake();
        shook = shook || shake.x != 0.0f || shake.y != 0.0f;
    }
    CHECK(shook);
    Render_SetShake((VEC2) {});
    M_Teardown();
}

TEST(boss_opcodes_mark_the_gauge_and_show_the_lives)
{
    TH10_ECL_INSTR section = M_Int3(ECL_OP_SET_BOSS_SECTION, 1, 0, 5);
    section.words[1].f = 30.0f;
    const TH10_ECL_INSTR main[] = {
        M_Int3(ECL_OP_SET_LIFE, 120, 0, 0),
        section,
        M_Int3(ECL_OP_SET_BOSS_LIVES, 2, 0, 0),
        M_At(1, M_Int3(ECL_OP_SET_LIFE, 60, 0, 0)),
        m_Wait,
        m_Delete,
    };
    M_Spawn("th10/enemy/ecl/world/boss_gauge", main, 6);
    CHECK(g_Gui->boss.sections[1].ratio == 0.25f);
    CHECK_EQ_INT(g_Gui->boss.sections[1].color, 5);
    CHECK_EQ_INT(g_Gui->boss.lives, 2);
    Chain_RunCalc();
    Chain_RunCalc();
    CHECK(g_Gui->boss.sections[1].ratio == 0.0f);
    CHECK_EQ_INT(g_Gui->boss.sections[1].color, 0);
    M_Teardown();
}

TEST(set_life_puts_the_whole_life_above_the_next_interrupt)
{
    const TH10_ECL_INSTR main[] = {
        M_Int3(ECL_OP_SET_LIFE, 120, 0, 0),
        m_Wait,
        m_Delete,
    };
    const ENEMY *const enemy =
        M_Spawn("th10/enemy/ecl/world/life_to_interrupt", main, 3);
    CHECK_EQ_INT(enemy->life_to_interrupt, 120);
    M_Teardown();
}

TEST(interrupt_opcodes_bind_the_subs_and_reset_the_timer)
{
    TH10_ECL_INSTR bind = M_Int3(ECL_OP_SET_INTERRUPT, 2, 40, 600);
    bind.arg_count = 4;
    bind.word_count = 3 + Th10Ecl_PutName(&bind.words[3], "main");
    TH10_ECL_INSTR callback = M_Int3(ECL_OP_SET_TIME_CALLBACK, 2, 0, 0);
    callback.arg_count = 2;
    callback.word_count = 1 + Th10Ecl_PutName(&callback.words[1], "next");
    const TH10_ECL_INSTR life = M_Int3(ECL_OP_SET_LIFE, 100, 0, 0);
    const TH10_ECL_INSTR reset = M_At(3, M_Int3(ECL_OP_RESET_TIMER, 0, 0, 0));
    const TH10_ECL_INSTR main[] = {
        life, bind, callback, reset, m_Wait, m_Delete,
    };
    const ENEMY *const enemy =
        M_Spawn("th10/enemy/ecl/world/interrupt", main, 6);
    const ENEMY_INTERRUPT *const interrupt = &enemy->interrupts[2];
    CHECK_EQ_INT(interrupt->life, 40);
    CHECK_EQ_INT(interrupt->time, 600);
    CHECK_EQ_INT(interrupt->life_sub, EnemyEcl_FindSub("main"));
    CHECK_EQ_INT(interrupt->time_sub, EnemyEcl_FindSub("next"));
    for (int32_t i = 0; i < 4; i++) {
        Chain_RunCalc();
    }
    CHECK_EQ_INT(enemy->timer.current, 1);
    M_Teardown();
}

TEST(wait_boss_clear_waits_while_boss_0_is_set)
{
    const TH10_ECL_INSTR main[] = {
        M_Int3(ECL_OP_SET_BOSS, 0, 0, 0),
        M_Int3(ECL_OP_WAIT_BOSS_CLEAR, 0, 0, 0),
        M_Int3(ECL_OP_SET_PROGRESS, 3, 0, 0),
        m_Wait,
        m_Delete,
    };
    Session_Reset();
    Gui_SetProgress(0);
    const ENEMY *const enemy =
        M_Spawn("th10/enemy/ecl/world/wait_boss", main, 5);
    Chain_RunCalc();
    const int32_t wait = EnemyEcl_GetSub(EnemyEcl_FindSub("main"))->first + 1;
    CHECK_EQ_INT(enemy->script.root.pc, wait);
    CHECK_EQ_INT(g_Gui->msg.progress, 0);
    EnemyPool_AssignBoss(0, nullptr);
    Chain_RunCalc();
    CHECK_EQ_INT(g_Gui->msg.progress, 3);
    M_Teardown();
}

TEST(covered_script_holds_the_scripts_to_swap)
{
    const TH10_ECL_INSTR main[] = {
        M_At(1, M_Int3(ECL_OP_SET_COVERED_SCRIPT, 3, 9, 0)),
        M_At(6, M_Int3(ECL_OP_SET_COVERED_SCRIPT, 2, 4, 0)),
        m_Wait,
        m_Delete,
    };
    ENEMY *const enemy = M_Spawn("th10/enemy/ecl/world/covered", main, 4);
    enemy->facing_script = 7;
    enemy->flags |= ENEMY_FLAG_COVERED;
    for (int32_t i = 0; i < 3; i++) {
        Chain_RunCalc();
    }
    CHECK(enemy->flags & ENEMY_FLAG_COVERABLE);
    CHECK(!(enemy->flags & ENEMY_FLAG_COVERED));
    CHECK_EQ_INT(enemy->covered_script, 9);
    CHECK_EQ_INT(enemy->uncovered_script, 7);
    for (int32_t i = 0; i < 5; i++) {
        Chain_RunCalc();
    }
    CHECK(!(enemy->flags & ENEMY_FLAG_COVERABLE));
    CHECK_EQ_INT(enemy->covered_script, 4);
    M_Teardown();
}

TEST(set_game_speed_slows_the_game)
{
    TH10_ECL_INSTR speed = M_Int3(ECL_OP_SET_GAME_SPEED, 0, 0, 0);
    speed.arg_count = 1;
    speed.word_count = 1;
    speed.words[0].f = 0.25f;
    const TH10_ECL_INSTR main[] = { speed, m_Wait, m_Delete };
    M_Spawn("th10/enemy/ecl/world/game_speed", main, 3);
    CHECK(GameTime_GetSpeed() == 0.25f);
    GameTime_Resume();
    M_Teardown();
}

TEST(kill_all_enemies_removes_all_but_the_kept_ones)
{
    const TH10_ECL_INSTR main[] = {
        M_At(1, M_Int3(ECL_OP_KILL_ALL_ENEMIES, 0, 0, 0)),
        M_At(1, m_Wait),
        m_Delete,
    };
    Session_Reset();
    ENEMY *const killer = M_Spawn("th10/enemy/ecl/world/kill_all", main, 3);
    const ENEMY_SPAWN spawn = { .pos = { 0.0f, 100.0f, 0.0f } };
    const int32_t next = EnemyEcl_FindSub("next");
    ENEMY *const invincible = EnemyPool_Spawn(&spawn, next);
    invincible->flags |= ENEMY_FLAG_INVINCIBLE;
    ENEMY *const spared = EnemyPool_Spawn(&spawn, next);
    spared->flags |= ENEMY_FLAG_SPARED;
    ENEMY *const boss = EnemyPool_Spawn(&spawn, next);
    boss->flags |= ENEMY_FLAG_BOSS | ENEMY_FLAG_SWEPT;
    Chain_RunCalc();
    const int32_t frames = g_EnemyPool->frames.current;
    // The boss leaves in the update of the kill, which comes to it after
    // the killer; the killer leaves in the next.
    Chain_RunCalc();
    CHECK(killer->flags & ENEMY_FLAG_REMOVED);
    CHECK(!(invincible->flags & ENEMY_FLAG_REMOVED));
    CHECK(!(spared->flags & ENEMY_FLAG_REMOVED));
    CHECK(spared->next == nullptr);
    // The opcode counts a frame of the pool's besides the update's.
    CHECK_EQ_INT(g_EnemyPool->frames.current, frames + 2);
    CHECK_EQ_INT(g_EnemyPool->count, 3);
    Chain_RunCalc();
    CHECK_EQ_INT(g_EnemyPool->count, 2);
    CHECK(g_EnemyPool->first == invincible);
    CHECK(invincible->next == spared);
    M_Teardown();
}

TEST(kill_all_counts_a_frame_of_the_pool)
{
    Session_Reset();
    M_Spawn("th10/enemy/ecl/world/kill_all_frames", &m_Wait, 1);
    const FRAME_TIMER before = g_EnemyPool->frames;
    EnemyPool_KillAll();
    CHECK_EQ_INT(g_EnemyPool->frames.previous, before.current);
    CHECK_EQ_INT(g_EnemyPool->frames.current, before.current + 1);
    CHECK(g_EnemyPool->frames.elapsed == before.elapsed + 1.0f);
    M_Teardown();
}

TEST(wait_msg_goes_on_while_no_dialogue_runs)
{
    const TH10_ECL_INSTR main[] = {
        M_Int3(ECL_OP_WAIT_MSG, 0, 0, 0),
        M_Int3(ECL_OP_SET_PROGRESS, 3, 0, 0),
        m_Wait,
        m_Delete,
    };
    Session_Reset();
    M_Spawn("th10/enemy/ecl/world/wait_msg", main, 4);
    CHECK_EQ_INT(g_Gui->msg.progress, 3);
    M_Teardown();
}

TEST(start_msg_cancels_every_bullet)
{
    const TH10_ECL_INSTR main[] = {
        M_At(1, M_Int3(ECL_OP_START_MSG, 0, 0, 0)),
        m_Wait,
        m_Delete,
    };
    Session_Reset();
    M_Spawn("th10/enemy/ecl/world/start_msg", main, 3);
    BULLET_SHOOTER shooter;
    BulletPool_ResetShooter(&shooter);
    shooter.flags = 0;
    shooter.aim = BULLET_AIM_FAN;
    shooter.columns = 1;
    shooter.pos = (VEC3) { 50.0f, 200.0f, 0.0f };
    BulletPool_FirePattern(&shooter);
    CHECK(g_BulletPool->bullets[0].state != BULLET_CANCELLED);
    // The bullet is far from the clear rectangle, which is empty.
    Chain_RunCalc();
    Chain_RunCalc();
    CHECK_EQ_INT(g_BulletPool->bullets[0].state, BULLET_CANCELLED);
    M_Teardown();
}
