#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/th11/fakes/fake.h"
#include "tests/th11/th11_data.h"
#include "tests/th11/th11_enemy_setup.h"
#include "th11/anm.h"
#include "th11/chain.h"
#include "th11/enemy/ecl/host.h"
#include "th11/enemy/pool.h"
#include "th11/random.h"
#include "th11/render.h"

#include "core/math/x87.h"

static PLAYER_MOVEMENT *const m_Movement = &fake_PlayerState.movement;
static PLAYER_SHOTS *const m_Shots = &fake_PlayerState.shots;

TEST(reset_retires_both_animation_lists_drops_targets_and_resumes_callbacks)
{
    EnemySetup_Begin();
    ENEMY *const enemy = EnemySetup_Spawn();
    ECL_ARG sprite[] = { { .i = 0 }, { .i = 0 } };
    EnemySetup_Int(enemy, ECL_OP_SELECT_ANM, 1);
    EnemySetup_Exec(enemy, ECL_OP_SET_SPRITE, sprite, 2, 0);
    const ANM_ID primary = enemy->sprites[0];
    const ANM_ID secondary =
        Anm_Spawn(ANM_SPAWN_SECONDARY_BACK, EnemyEcl_GetAnmSlot(1), 0, 0);
    m_Shots->bullets[0].target = &enemy->target;
    m_Shots->tracked = &enemy->target;
    m_Shots->tracking_locked = true;
    EnemyPool_SetEnabled(false);
    EnemyPool_Reset();
    CHECK_EQ_INT(g_EnemyPool->count, 0);
    CHECK_EQ_INT(g_EnemyPool->spawned, 0);
    CHECK(m_Shots->tracked == nullptr && m_Shots->bullets[0].target == nullptr);
    CHECK(!m_Shots->tracking_locked);
    CHECK(Anm_Find(primary)->removing);
    CHECK(Anm_Find(secondary)->removing);
    CHECK(Anm_GetFile(EnemyEcl_GetAnmSlot(1)) != nullptr);
    Chain_RunCalc();
    CHECK_EQ_INT(g_EnemyPool->frames.current, 1);
    EnemyPool_Remove();
    CHECK_EQ_INT(EnemyEcl_GetSubCount(), 0);
    EnemySetup_End();
}

TEST(position_aliases_read_alike_and_sprite_script_reads_only_as_int)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    ENEMY *const boss = EnemySetup_Spawn();
    EnemyPool_AssignBoss(0, boss);
    actor->final.pos = (VEC3) { 1.25f, 2.5f, 3 };
    actor->abs.pos = (VEC3) { 4.25f, 5.5f, 6 };
    actor->rel.pos = (VEC3) { 7.25f, 8.5f, 9 };
    actor->abs.angle = 0.25f;
    actor->rel.angle = 0.5f;
    actor->abs.speed = 1.25f;
    actor->rel.speed = 1.5f;
    actor->abs.radius = 2.25f;
    actor->rel.radius = 2.5f;
    boss->final.pos = (VEC3) { 11.25f, 12.5f, 0 };
    Player_SetMovementPosition(m_Movement, (PLAYER_POINT) { 1280, 2560 });
    const int32_t refs[] = {
        -9997, -9996, -9995, -9994, -9993, -9992, -9977, -9976,
        -9975, -9974, -9973, -9972, -9991, -9990, -9965, -9964,
        -9971, -9970, -9969, -9968, -9967, -9966, -9963, -9962,
    };
    const float values[] = {
        1.25f, 2.5f, 4.25f, 5.5f, 7.25f, 8.5f, 1.25f,  2.5f,
        4.25f, 5.5f, 7.25f, 8.5f, 10,    20,   10,     20,
        0.25f, 0.5f, 1.25f, 1.5f, 2.25f, 2.5f, 11.25f, 12.5f,
    };
    for (int32_t i = 0; i < 24; i++) {
        EnemySetup_CheckFloat(
            actor->host.read_float(actor, refs[i]), values[i]);
        CHECK_EQ_INT(actor->host.read_int(actor, refs[i]), X87_Ftol(values[i]));
    }
    EnemySetup_Int(actor, ECL_OP_SELECT_ANM, 1);
    ECL_ARG sprite[] = { { .i = 0 }, { .i = 5 } };
    EnemySetup_Exec(actor, ECL_OP_SET_SPRITE, sprite, 2, 0);
    CHECK_EQ_INT(actor->host.read_int(actor, -9961), 5);
    EnemySetup_CheckFloat(actor->host.read_float(actor, -9961), 0);
    EnemySetup_CheckFloat(actor->host.read_float(actor, -9957), 1);
    CHECK_EQ_INT(actor->host.read_int(actor, -9998), 0);
    CHECK_EQ_INT(actor->host.read_int(actor, -9989), 0);
    CHECK_EQ_INT(actor->host.read_int(actor, -9956), 0);
    CHECK_EQ_INT(actor->host.read_int(actor, -9955), 0);
    CHECK_EQ_INT(actor->host.read_int(actor, -1234), 0);
    EnemySetup_End();
}

TEST(animation_handlers_preserve_dimensions_turning_base_layer_and_slot_rules)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    EnemySetup_Int(actor, ECL_OP_SELECT_ANM, 1);
    EnemySetup_Int(actor, ECL_OP_SET_ANM_LAYER_BASE, 4);
    ECL_ARG sprite[] = { { .i = 0 }, { .i = 5 } };
    EnemySetup_Exec(actor, ECL_OP_SET_SPRITE, sprite, 2, 0);
    ANM_VM *vm = Anm_Find(actor->sprites[0]);
    CHECK_EQ_INT(vm->layer, 10);
    CHECK_EQ_INT(actor->main_file, 1);
    CHECK_EQ_INT(actor->main_script, 5);
    EnemySetup_CheckFloat(actor->visible_size.x, 20);
    EnemySetup_CheckFloat(actor->visible_size.y, 12);
    EnemySetup_Exec(actor, ECL_OP_SET_MAIN_SPRITE, sprite, 2, 0);
    CHECK((actor->flags & ENEMY_FLAG_FACES) != 0);
    CHECK_EQ_INT(actor->facing_script, 5);
    CHECK_EQ_INT(Anm_Find(actor->sprites[0])->layer, 7);
    EnemySetup_Int(actor, ECL_OP_SET_SPRITE_ALT, 1);
    CHECK_EQ_INT(Anm_Find(actor->sprites[1])->script_index, 10);
    ECL_ARG alternate[] = { { .i = 2 }, { .i = 3 } };
    EnemySetup_Exec(actor, ECL_OP_SET_SPRITE_ALT_OFFSET, alternate, 2, 0);
    CHECK_EQ_INT(Anm_Find(actor->sprites[2])->script_index, 13);
    EnemySetup_Int(actor, ECL_OP_RESET_MAIN_SPRITE, 0);
    CHECK((actor->flags & ENEMY_FLAG_FACES) == 0);
    CHECK_EQ_INT(Anm_Find(actor->sprites[0])->script_index, 5);
    ECL_ARG rotation[] = { { .i = 0 }, { .f = 0.75f } };
    EnemySetup_Exec(actor, ECL_OP_SET_SPRITE_ANGLE, rotation, 2, 0);
    vm = Anm_Find(actor->sprites[0]);
    EnemySetup_CheckFloat(vm->rotation.z, 0.75f);
    CHECK(vm->rotation_changed);
    ECL_ARG event[] = { { .i = 0 }, { .i = 7 } };
    EnemySetup_Exec(actor, ECL_OP_INTERRUPT_SPRITE, event, 2, 0);
    CHECK_EQ_INT(vm->pending_interrupt, 7);
    sprite[1].i = -1;
    EnemySetup_Exec(actor, ECL_OP_SET_SPRITE, sprite, 2, 0);
    CHECK_EQ_INT(actor->sprites[0], 0);
    EnemySetup_End();
}

TEST(positioned_effects_bind_at_their_position_use_game_rng_and_list_end)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    const ANM_ID anchor =
        Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, ECL_ANM_SLOT_BULLET, 0, 8);
    ECL_ARG effect[] = { { .i = 1 }, { .i = 0x70 }, { .f = 0.75f } };
    const uint32_t game = g_Random->generated;
    const uint32_t cosmetic = g_EffectRandom->generated;
    EnemySetup_Exec(actor, ECL_OP_EFFECT_AT, effect, 3, 0);
    ANM_VM *const first = Anm_Find(anchor)->prev;
    CHECK(first != nullptr);
    CHECK_EQ_INT(first->script_index, 0x70);
    EnemySetup_CheckFloat(first->pos_offset.x, 224);
    EnemySetup_CheckFloat(first->pos_offset.y, 116);
    CHECK_EQ_INT(g_Random->generated, game + 2);
    CHECK_EQ_INT(g_EffectRandom->generated, cosmetic);
    EnemySetup_Exec(actor, ECL_OP_EFFECT_BACK_AT, effect, 3, 0);
    ANM_VM *const back = Anm_Find(anchor)->next;
    CHECK(back != nullptr);
    CHECK_EQ_INT(back->script_index, 0x70);
    EnemySetup_Exec(actor, ECL_OP_EFFECT_ROTATED, effect, 3, 0);
    ANM_VM *const front = first->prev;
    CHECK(front != nullptr);
    EnemySetup_CheckFloat(front->rotation.z, 0.75f);
    actor->flags |= ENEMY_FLAG_UNSCROLLED;
    EnemySetup_Exec(actor, ECL_OP_EFFECT_AT, effect, 3, 0);
    EnemySetup_CheckFloat(front->prev->pos_offset.y, 100);
    EnemySetup_Exec(actor, ECL_OP_EFFECT, effect, 3, 0);
    ANM_VM *const origin = front->prev->prev;
    EnemySetup_CheckFloat(origin->pos_offset.x, 0);
    EnemySetup_CheckFloat(origin->pos_offset.y, 0);
    CHECK_EQ_INT(g_EffectRandom->generated, cosmetic + 2);
    EnemySetup_End();
}

TEST(sprite_hiding_fading_and_placement_propagate_only_from_parent_vms)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    EnemySetup_Int(actor, ECL_OP_SELECT_ANM, 1);
    ECL_ARG sprite[] = { { .i = 0 }, { .i = 0x8b } };
    EnemySetup_Exec(actor, ECL_OP_SET_SPRITE, sprite, 2, 0);
    ANM_VM *const parent = Anm_Find(actor->sprites[0]);
    ANM_VM *const child = parent->next_child;
    CHECK(child != nullptr);
    Enemy_ShowSprites(actor, false);
    CHECK(!parent->shown && !child->shown);
    Enemy_ShowSprite(actor, 0, true);
    CHECK(parent->shown && child->shown);
    actor->flags |= ENEMY_FLAG_INTANGIBLE;
    sprite[0].i = 1;
    EnemySetup_Exec(actor, ECL_OP_SET_SPRITE, sprite, 2, 0);
    CHECK(!Anm_Find(actor->sprites[1])->shown);
    actor->flags &= ~(uint32_t)ENEMY_FLAG_INTANGIBLE;
    EnemySetup_Run(2);
    EnemySetup_CheckFloat(parent->pos_offset.y, 116);
    EnemySetup_CheckFloat(child->pos_offset.y, 116);
    const ANM_ID parent_id = parent->id;
    const ANM_ID child_id = child->id;
    EnemyPool_Reset();
    CHECK(Anm_Find(parent_id)->removing);
    CHECK(Anm_Find(child_id)->removing);
    EnemySetup_End();
}

TEST(missing_animation_scripts_leave_empty_sprites)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    EnemySetup_Int(actor, ECL_OP_SELECT_ANM, 1);
    ECL_ARG sprite[] = { { .i = 0 }, { .i = 9999 } };
    EnemySetup_Exec(actor, ECL_OP_SET_SPRITE, sprite, 2, 0);
    const ANM_VM *const vm = Anm_Find(actor->sprites[0]);
    CHECK(vm != nullptr);
    CHECK(vm->script == nullptr);
    EnemySetup_CheckFloat(actor->visible_size.x, 0);
    EnemySetup_CheckFloat(actor->visible_size.y, 0);
    EnemySetup_End();
}

TEST(facing_replaces_primary_sprite_and_cover_switches_back_to_saved_base)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    EnemySetup_Int(actor, ECL_OP_SELECT_ANM, 1);
    ECL_ARG sprite[] = { { .i = 0 }, { .i = 0 } };
    EnemySetup_Exec(actor, ECL_OP_SET_MAIN_SPRITE, sprite, 2, 0);
    const ANM_ID previous = actor->sprites[0];
    ECL_ARG heading[] = { { .f = 0 }, { .f = 1 } };
    EnemySetup_Exec(actor, ECL_OP_MOVE_VEL_ABS, heading, 2, 0);
    EnemySetup_Run(2);
    CHECK_EQ_INT(actor->facing, 1);
    CHECK(actor->sprites[0] != previous);
    CHECK(Anm_Find(previous)->removing);
    CHECK_EQ_INT(Anm_Find(actor->sprites[0])->script_index, 2);
    ECL_ARG cover[] = { { .i = 1 }, { .i = 5 } };
    EnemySetup_Exec(actor, ECL_OP_SET_COVERED_SCRIPT, cover, 2, 0);
    fake_BombState.running = true;
    EnemySetup_Run(1);
    CHECK(
        (actor->flags & (ENEMY_FLAG_COVERED | ENEMY_FLAG_NO_HIT))
        == (ENEMY_FLAG_COVERED | ENEMY_FLAG_NO_HIT));
    CHECK_EQ_INT(actor->facing_script, 5);
    fake_BombState.running = false;
    EnemySetup_Run(1);
    CHECK((actor->flags & (ENEMY_FLAG_COVERED | ENEMY_FLAG_NO_HIT)) == 0);
    CHECK_EQ_INT(actor->facing_script, 0);
    EnemySetup_End();
}

TEST(retail_stage_one_fairy_runs_its_script_animation_and_lifetime)
{
    READER probe;
    CHECK(Result_Log(Th11Data_OpenRetailArchive(&probe), LOG_LEVEL_ERROR));
    Reader_Close(&probe);
    EnemySetup_BeginRetail();
    const int32_t sub = EnemyEcl_FindSub("BGirl00");
    CHECK(sub >= 0);
    if (sub < 0) {
        EnemySetup_End();
        return;
    }
    const ENEMY_SPAWN spawn = { .pos = { 0, 100, 0 }, .life = 100 };
    ENEMY *const actor = EnemyPool_Spawn(&spawn, sub);
    CHECK(g_EnemyPool->first == actor && g_EnemyPool->last == actor);
    CHECK_EQ_INT(g_EnemyPool->count, 1);
    CHECK((actor->flags & ENEMY_FLAG_TICKED) != 0);
    const ANM_ID sprite = actor->sprites[0];
    const ANM_VM *const vm = Anm_Find(sprite);
    CHECK(vm != nullptr);
    if (vm != nullptr) {
        CHECK(vm->script != nullptr);
        CHECK(vm->sprite_data != nullptr);
        CHECK_EQ_INT(vm->script_file, EnemyEcl_GetAnmSlot(actor->main_file));
        CHECK_EQ_INT(vm->script_index, actor->main_script);
    }
    m_Shots->tracked = &actor->target;
    m_Shots->tracking_locked = true;
    EnemySetup_Run(1);
    CHECK_EQ_INT(g_EnemyPool->count, 1);
    CHECK((actor->flags & ENEMY_FLAG_TICKED) == 0);
    bool drew = false;
    int32_t frames = 0;
    while (g_EnemyPool->count != 0 && frames < 7000) {
        const ANM_ID current = g_EnemyPool->first->sprites[0];
        EnemySetup_Run(1);
        Anm_UpdatePrimary();
        ANM_VM *const drawing = Anm_Find(current);
        if (drawing != nullptr && !drew) {
            Render_Select(RENDER_STAGE_PLAY_AREA);
            Gfx_BeginTick((GFX_COLOR) {});
            Anm_DrawSprite(drawing, Render_GetDraw());
            Gfx_EndTick();
            drew = GfxRecorder_QuadCount() > 0;
        }
        frames++;
    }
    printf(
        "    retail actor stage01.ecl:BGirl00 lifetime=%d frames drawn=%d\n",
        frames, drew);
    CHECK(drew);
    CHECK(frames > 0 && frames < 7000);
    CHECK_EQ_INT(g_EnemyPool->count, 0);
    CHECK(g_EnemyPool->first == nullptr && g_EnemyPool->last == nullptr);
    CHECK(m_Shots->tracked == nullptr && !m_Shots->tracking_locked);
    EnemySetup_End();
    CHECK_EQ_INT(EnemyEcl_GetSubCount(), 0);
}
