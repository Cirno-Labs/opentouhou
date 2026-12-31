#include "tests/test.h"
#include "tests/th11/th11_enemy_setup.h"
#include "th11/d3dx.h"
#include "th11/enemy/ecl/host.h"
#include "th11/enemy/pool.h"
#include "th11/playfield.h"
#include "th11/render.h"

#include "core/math/common.h"

TEST(all_spawn_forms_inherit_globals_and_obey_boss_gate)
{
    EnemySetup_Begin();
    ENEMY *const parent = EnemySetup_Spawn();
    parent->final.pos = (VEC3) { 10, 50, 20 };
    parent->int_vars[3] = 77;
    parent->float_vars[7] = 88.5f;
    const int16_t opcodes[] = {
        ECL_OP_SPAWN,
        ECL_OP_SPAWN_ABS,
        ECL_OP_SPAWN_MIRRORED,
        ECL_OP_SPAWN_ABS_MIRRORED,
        ECL_OP_SPAWN_NO_BOSS,
        ECL_OP_SPAWN_ABS_NO_BOSS,
        ECL_OP_SPAWN_MIRRORED_NO_BOSS,
        ECL_OP_SPAWN_ABS_MIRRORED_NO_BOSS,
        ECL_OP_SPAWN_3D,
        ECL_OP_SPAWN_3D_NO_BOSS,
    };
    for (int32_t i = 0; i < 10; i++) {
        ECL_ARG args[24] = {};
        const int32_t words = Th11Ecl_PutName(args, "other");
        args[words].f = 2;
        args[words + 1].f = 3;
        const bool scene = opcodes[i] == ECL_OP_SPAWN_3D
            || opcodes[i] == ECL_OP_SPAWN_3D_NO_BOSS;
        const int32_t at = words + (scene ? 3 : 2);
        if (scene) {
            args[words + 2].f = 7;
        }
        args[at].i = 200;
        args[at + 1].i = 300;
        args[at + 2].i = 4;
        const int32_t count = g_EnemyPool->count;
        EnemySetup_Exec(parent, opcodes[i], args, at + 3, 0);
        ENEMY *const spawned = g_EnemyPool->last;
        CHECK_EQ_INT(g_EnemyPool->count, count + 1);
        CHECK_EQ_INT(spawned->int_vars[3], 77);
        EnemySetup_CheckFloat(spawned->float_vars[7], 88.5f);
        CHECK_EQ_INT(spawned->life, 200);
        CHECK_EQ_INT(spawned->score, 300);
        CHECK_EQ_INT(spawned->drops.main, 4);
        const bool absolute = opcodes[i] == ECL_OP_SPAWN_ABS
            || opcodes[i] == ECL_OP_SPAWN_ABS_MIRRORED
            || opcodes[i] == ECL_OP_SPAWN_ABS_NO_BOSS
            || opcodes[i] == ECL_OP_SPAWN_ABS_MIRRORED_NO_BOSS;
        if (!scene) {
            EnemySetup_CheckFloat(spawned->abs.pos.x, absolute ? 2 : 12);
            EnemySetup_CheckFloat(spawned->abs.pos.y, absolute ? 3 : 53);
        }
        const bool mirrored = opcodes[i] == ECL_OP_SPAWN_MIRRORED
            || opcodes[i] == ECL_OP_SPAWN_ABS_MIRRORED
            || opcodes[i] == ECL_OP_SPAWN_MIRRORED_NO_BOSS
            || opcodes[i] == ECL_OP_SPAWN_ABS_MIRRORED_NO_BOSS;
        CHECK_EQ_INT((spawned->flags & ENEMY_FLAG_MIRRORED) != 0, mirrored);
        CHECK_EQ_INT((spawned->flags & ENEMY_FLAG_UNSCROLLED) != 0, scene);
        if (opcodes[i] >= ECL_OP_SPAWN_NO_BOSS
            && opcodes[i] != ECL_OP_SPAWN_3D) {
            EnemyPool_AssignBoss(0, parent);
            EnemySetup_Exec(parent, opcodes[i], args, at + 3, 0);
            CHECK_EQ_INT(g_EnemyPool->count, count + 1);
            EnemyPool_AssignBoss(0, nullptr);
        }
    }
    EnemySetup_End();
}

TEST(scene_spawn_uses_camera_zero_origin_and_motion_uses_its_distinct_delta)
{
    EnemySetup_Begin();
    RENDER_CAMERA camera = *Render_GetCamera(RENDER_STAGE_PLAY_AREA);
    camera.position = (VEC3) { 20, 30, -500 };
    camera.scroll_step = (VEC3) { 1, 2, 3 };
    Render_SetCamera(RENDER_STAGE_PLAY_AREA, &camera);
    RENDER_CAMERA background = *Render_GetCamera(RENDER_STAGE_BACKGROUND);
    background.position = (VEC3) { 100, 200, -900 };
    background.scroll_step = (VEC3) { 50, 60, 70 };
    Render_SetCamera(RENDER_STAGE_BACKGROUND, &background);
    ENEMY *const parent = EnemySetup_Spawn();
    ECL_ARG args[24] = {};
    const int32_t words = Th11Ecl_PutName(args, "other");
    args[words].f = 2;
    args[words + 1].f = 3;
    args[words + 2].f = 4;
    args[words + 3].i = 200;
    EnemySetup_Exec(parent, ECL_OP_SPAWN_3D, args, words + 6, 0);
    ENEMY *const actor = g_EnemyPool->last;
    EnemySetup_CheckFloat(actor->abs.pos.x, 22);
    EnemySetup_CheckFloat(actor->abs.pos.y, 33);
    EnemySetup_CheckFloat(actor->rel.pos.x, 1);
    EnemySetup_CheckFloat(actor->rel.pos.y, 2);
    EnemySetup_CheckFloat(actor->rel.pos.z, 3);
    EnemySetup_CheckFloat(actor->final.pos.z, 7);
    EnemySetup_Run(2);
    EnemySetup_CheckFloat(actor->rel.pos.x, 2);
    EnemySetup_CheckFloat(actor->rel.pos.y, 4);
    EnemySetup_End();
}

TEST(unscrolled_plain_spawn_projects_through_the_real_play_camera)
{
    EnemySetup_Begin();
    ENEMY *const parent = EnemySetup_Spawn();
    parent->flags |= ENEMY_FLAG_UNSCROLLED;
    parent->final.pos = (VEC3) { 10, 20, 0 };
    ECL_ARG args[24] = {};
    const int32_t words = Th11Ecl_PutName(args, "other");
    args[words].f = 2;
    args[words + 1].f = 3;
    args[words + 2].i = 200;
    Render_SelectPerspective(RENDER_STAGE_PLAY_AREA);
    const MAT4 identity = Mat4_Identity();
    VEC3 expected = D3dx_Vec3Project(
        (VEC3) { 12, 23, 0 }, Render_GetWorldView(), &identity);
    expected = Playfield_FromScreen(expected);
    EnemySetup_Exec(parent, ECL_OP_SPAWN, args, words + 5, 0);
    EnemySetup_CheckFloat(
        g_EnemyPool->last->abs.pos.x,
        (float)((float)Math_FloorDouble((float)(expected.x * 100.0)) / 100.0));
    EnemySetup_CheckFloat(
        g_EnemyPool->last->abs.pos.y,
        (float)((float)Math_FloorDouble((float)(100.0 * expected.y)) / 100.0));
    EnemySetup_CheckFloat(g_EnemyPool->last->abs.pos.z, 0);
    EnemySetup_End();
}

TEST(spawn_during_iteration_keeps_snapshot_order_and_child_tick_skip)
{
    TH11_ECL_INSTR initial[2] = {};
    initial[0].time = 1;
    initial[0].opcode = ECL_OP_SPAWN;
    const int32_t words = Th11Ecl_PutName(initial[0].words, "other");
    initial[0].words[words + 2].i = 100;
    initial[0].arg_count = 6;
    initial[0].word_count = words + 5;
    initial[1].time = 1;
    initial[1].opcode = ECL_OP_DELETE;
    EnemySetup_BeginWith(initial, 2);
    EnemySetup_Spawn();
    EnemySetup_Run(2);
    CHECK_EQ_INT(g_EnemyPool->count, 1);
    ENEMY *const child = g_EnemyPool->first;
    CHECK_EQ_INT(child->int_vars[0], 123);
    CHECK_EQ_INT(child->timer.current, 1);
    CHECK((child->flags & ENEMY_FLAG_TICKED) != 0);
    EnemySetup_Run(1);
    CHECK_EQ_INT(child->timer.current, 1);
    CHECK((child->flags & ENEMY_FLAG_TICKED) == 0);
    EnemySetup_End();
}

TEST(spawn_operands_use_logical_masks_across_the_embedded_name)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    actor->float_vars[0] = 5;
    actor->int_vars[0] = 200;
    ECL_ARG args[24] = {};
    const int32_t words = Th11Ecl_PutName(args, "other");
    args[words].f = -9981;
    args[words + 1].f = 2;
    args[words + 2].i = -9985;
    EnemySetup_Exec(actor, ECL_OP_SPAWN, args, words + 5, (1 << 1) | (1 << 3));
    EnemySetup_CheckFloat(g_EnemyPool->last->abs.pos.x, 5);
    EnemySetup_CheckFloat(g_EnemyPool->last->abs.pos.y, 102);
    CHECK_EQ_INT(g_EnemyPool->last->life, 200);
    const ECL_INSTR masked = { .param_mask = 1 };
    EnemySetup_CheckFloat(
        EnemyEcl_GetFloatOperand(&actor->script, &masked, -9981, 32), 5);
    EnemySetup_End();
}
