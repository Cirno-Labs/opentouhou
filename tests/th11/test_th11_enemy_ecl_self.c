#include "tests/test.h"
#include "tests/th11/fakes/fake.h"
#include "tests/th11/th11_enemy_setup.h"
#include "th11/anm.h"
#include "th11/chain.h"
#include "th11/enemy/ecl/host.h"
#include "th11/enemy/pool.h"
#include "th11/enemy/ripple.h"
#include "th11/gui/state.h"
#include "th11/item_pool.h"
#include "th11/popup_pool.h"
#include "th11/session.h"
#include "th11/spell_card.h"

#include "core/math/common.h"

#include <limits.h>

static PLAYER *const m_Player = &fake_PlayerState;

TEST(life_interrupt_precedes_timeout_restarts_root_and_clears_children)
{
    TH11_ECL_INSTR initial = { .opcode = ECL_OP_SPAWN_CHILD };
    initial.word_count = Th11Ecl_PutName(initial.words, "child");
    initial.arg_count = 1;
    EnemySetup_BeginWith(&initial, 1);
    const ECL_SUB *const main = EnemyEcl_GetSub(EnemyEcl_FindSub("main"));
    const ECL_INSTR *const spawn_child = EnemyEcl_GetInstr(main->first);
    CHECK(spawn_child->target >= 0);
    CHECK_EQ_INT(spawn_child->target, EnemyEcl_FindSub("child"));
    ENEMY *const actor = EnemySetup_Spawn();
    CHECK(actor->script.active == &actor->script.root);
    actor->invulnerable_timer.current = 0;
    ECL_ARG interrupt[] = { { .i = 0 }, { .i = 90 }, { .i = 1 } };
    EnemySetup_Exec(actor, ECL_OP_SET_INTERRUPT, interrupt, 3, 0);
    CHECK(actor->script.root.next != nullptr);
    actor->script.root.stack.sp = 16;
    actor->script.root.stack.base = 8;
    actor->script.root.stack.data[3] = 0x5a;
    actor->script.root.id = 42;
    actor->script.root.state = 9;
    actor->script.root.flag = true;
    fake_BombState.running = true;
    fake_Bomb.damage = 14;
    EnemySetup_Run(2);
    CHECK_EQ_INT(actor->life, 90);
    CHECK_EQ_INT(actor->interrupts[0].life, -1);
    CHECK((actor->flags & ENEMY_FLAG_TIMED_OUT) == 0);
    CHECK(actor->script.root.next == nullptr);
    CHECK_EQ_INT(actor->int_vars[0], 123);
    CHECK_EQ_INT(actor->timer.current, 1);
    CHECK_EQ_INT(actor->script.root.stack.sp, 16);
    CHECK_EQ_INT(actor->script.root.stack.base, 8);
    CHECK_EQ_INT(actor->script.root.stack.data[3], 0x5a);
    CHECK_EQ_INT(actor->script.root.id, -1);
    CHECK_EQ_INT(actor->script.root.state, 0);
    CHECK(!actor->script.root.flag);
    EnemySetup_End();
}

TEST(timeout_ends_the_spell_and_resets_only_pool_variable_two)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    ECL_ARG interrupt[] = { { .i = 0 }, { .i = 50 }, { .i = 1 } };
    EnemySetup_Exec(actor, ECL_OP_SET_INTERRUPT, interrupt, 3, 0);
    *actor->host.int_pointer(actor, -9949) = 11;
    *actor->host.int_pointer(actor, -9948) = 22;
    *actor->host.int_pointer(actor, -9947) = 33;
    EnemySetup_Run(2);
    CHECK((actor->flags & ENEMY_FLAG_TIMED_OUT) != 0);
    CHECK_EQ_INT(actor->life, 50);
    CHECK_EQ_INT(actor->int_vars[0], 0);
    CHECK_EQ_INT(g_Gui->boss.seconds, 0);
    CHECK_EQ_INT(g_Gui->boss.hundredths, 0);
    CHECK_EQ_INT(g_EnemyPool->int_vars[0], 11);
    CHECK_EQ_INT(g_EnemyPool->int_vars[1], 22);
    CHECK_EQ_INT(g_EnemyPool->int_vars[2], 0);
    EnemySetup_Run(1);
    CHECK_EQ_INT(actor->int_vars[0], 123);
    EnemySetup_End();
}

TEST(frozen_timeout_keeps_the_pool_variable_and_spell_bonus)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    EnemySetup_SpawnBoss();
    SpellCard_Start(0, 0, "Frozen", 120, &g_EnemyPool->bosses[0]->final.pos);
    SpellCard_FreezeBonus(true);
    ECL_ARG interrupt[] = { { .i = 0 }, { .i = 50 }, { .i = 1 } };
    EnemySetup_Exec(actor, ECL_OP_SET_INTERRUPT, interrupt, 3, 0);
    *actor->host.int_pointer(actor, -9947) = 33;
    EnemySetup_Run(2);
    CHECK_EQ_INT(g_EnemyPool->int_vars[2], 33);
    CHECK(g_SpellCard->capture);
    CHECK((actor->flags & ENEMY_FLAG_TIMED_OUT) != 0);
    EnemySetup_End();
}

TEST(hiding_the_boss_gauge_blocks_it_until_a_boss_is_set)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    EnemySetup_Int(actor, ECL_OP_SET_BOSS, 0);
    EnemySetup_Run(1);
    CHECK(g_Gui->boss.present);
    CHECK(!g_Gui->boss.blocked);
    EnemySetup_Int(actor, ECL_OP_HIDE_BOSS_GAUGE, 1);
    EnemySetup_Run(1);
    CHECK(g_Gui->boss.blocked);
    EnemySetup_Int(actor, ECL_OP_SET_BOSS, 0);
    EnemySetup_Run(1);
    CHECK(!g_Gui->boss.blocked);
    EnemySetup_End();
}

TEST(boss_guard_follows_the_spell_card_and_player_special)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    EnemySetup_Int(actor, ECL_OP_SET_BOSS, 0);
    SpellCard_Start(0xa5, 0xa5, "Protection", 120, &actor->final.pos);
    fake_BombState.running = true;
    actor->invulnerable_timer.current = 0;
    fake_Bomb.damage = 14;
    EnemySetup_Run(2);
    CHECK_EQ_INT(actor->life, 100);
    EnemySetup_CheckFloat(actor->hit_size.x, 192);
    CHECK(actor->sprites[9] != 0);
    const ANM_ID protection = actor->sprites[9];
    CHECK_EQ_INT(Anm_Find(protection)->file, EnemyEcl_GetAnmSlot(2));
    CHECK(g_Gui->boss.present);
    CHECK_EQ_INT(g_Gui->boss.life, 100);
    m_Player->flags |= PLAYER_FLAG_ARMED;
    EnemySetup_Run(1);
    CHECK_EQ_INT(actor->life, 86);
    CHECK_EQ_INT(actor->sprites[9], 0);
    CHECK_EQ_INT(Anm_Find(protection)->pending_interrupt, 1);
    EnemySetup_CheckFloat(actor->hit_size.x, 48);
    EnemySetup_End();
}

TEST(spell_commands_accept_full_padded_names_and_toggle_scaled_life)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    EnemySetup_SpawnBoss();
    ECL_ARG words[20] = {};
    uint8_t payload[80] = {};
    words[0].i = 0;
    words[1].i = 120;
    words[3].i = 64;
    uint8_t key = 0x77;
    uint8_t step = 7;
    for (int32_t i = 0; i < 64; i++) {
        const uint8_t decoded = i < 3 ? (uint8_t)"Pad"[i] : 0;
        payload[16 + i] = decoded ^ key;
        key = (uint8_t)(key + step);
        step = (uint8_t)(step + 0x10);
    }
    const int16_t opcodes[] = {
        ECL_OP_SPELL_START,
        ECL_OP_SPELL_START_ALT,
        ECL_OP_SPELL_START_DIFFICULTY,
        ECL_OP_SPELL_START_DIFFICULTY_1,
        ECL_OP_SPELL_START_DIFFICULTY_2,
    };
    for (int32_t i = 0; i < 5; i++) {
        Session_SetDifficulty(DIFFICULTY_HARD);
        const ECL_INSTR instruction = {
            .opcode = opcodes[i],
            .args = words,
            .payload = payload,
            .word_count = 20,
            .arg_count = 4,
        };
        actor->host.execute(actor, &actor->script, &instruction);
        CHECK_EQ_STR(g_SpellCard->name, "Pad");
        CHECK_EQ_INT(g_SpellCard->card, i < 2 ? 0 : 4 - i);
        CHECK(actor->scaled_damage);
        CHECK_EQ_INT(actor->scaled_life, actor->life * 7);
        EnemySetup_Int(actor, ECL_OP_FREEZE_SPELL_BONUS, 0);
        CHECK(g_SpellCard->bonus_frozen);
        EnemySetup_Int(actor, ECL_OP_STOP_SPELL_RING, 0);
        CHECK(g_SpellCard->ring_stopped);
        EnemySetup_Int(actor, ECL_OP_SPELL_END, 0);
        CHECK(!actor->scaled_damage);
    }
    EnemySetup_End();
}

TEST(rank_selectors_keep_masks_thresholds_and_wrapped_integer_interpolation)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    const int32_t ranks[] = {
        -1024, -401, -400, -201, -200, 199, 200, 599, 600, 1024,
    };
    const int32_t selections[] = { 0, 0, 1, 1, 2, 2, 3, 3, 4, 4 };
    for (int32_t i = 0; i < 10; i++) {
        Session_AddRank(ranks[i] - g_Session->rank);
        actor->int_vars[0] = 100;
        ECL_ARG integer[] = {
            { .i = -9985 }, { .i = 20 }, { .i = 30 }, { .i = 40 }, { .i = 50 },
        };
        EnemySetup_Exec(actor, ECL_OP_SELECT_BY_RANK_INT_5, integer, 5, 1);
        CHECK_EQ_INT(
            actor->int_vars[0],
            selections[i] == 0 ? 100 : integer[selections[i]].i);
        actor->float_vars[0] = 100;
        ECL_ARG real[] = {
            { .f = -9981 }, { .f = 20 }, { .f = 30 }, { .f = 40 }, { .f = 50 },
        };
        EnemySetup_Exec(actor, ECL_OP_SELECT_BY_RANK_FLOAT_5, real, 5, 1);
        EnemySetup_CheckFloat(
            actor->float_vars[0],
            selections[i] == 0 ? 100 : real[selections[i]].f);
    }
    Session_AddRank(-g_Session->rank);
    ECL_ARG interpolate[] = {
        { .i = -9985 },
        { .i = INT32_MIN },
        {
            .i = INT32_MAX,
        },
    };
    EnemySetup_Exec(actor, ECL_OP_LERP_BY_RANK_INT, interpolate, 3, 1);
    CHECK_EQ_INT(actor->int_vars[0], INT32_MIN);
    ECL_ARG real[] = { { .f = -9981 }, { .f = 10 }, { .f = 30 } };
    EnemySetup_Exec(actor, ECL_OP_LERP_BY_RANK_FLOAT, real, 3, 1);
    EnemySetup_CheckFloat(actor->float_vars[0], 20);
    for (int32_t difficulty = 0; difficulty < 5; difficulty++) {
        Session_SetDifficulty(difficulty);
        ECL_ARG args[] = {
            { .i = -9985 }, { .i = 11 }, { .i = 22 }, { .i = 33 }, { .i = 44 },
        };
        EnemySetup_Exec(actor, ECL_OP_SELECT_BY_DIFFICULTY_INT, args, 5, 1);
        CHECK_EQ_INT(
            actor->int_vars[0], difficulty < 3 ? 11 * (difficulty + 1) : 44);
    }
    EnemySetup_End();
}

TEST(self_flags_score_boss_gauge_and_unknown_opcodes_do_not_alias_pause)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    EnemySetup_Int(actor, ECL_OP_HIDE_BOSS_GAUGE, 1);
    CHECK(g_EnemyPool->boss_gauge_hidden);
    Chain_RunCalc();
    CHECK_EQ_INT(g_EnemyPool->frames.current, 0);
    EnemySetup_Int(actor, ECL_OP_SET_PURPLE_FLASH, 1);
    EnemySetup_Int(actor, ECL_OP_SET_UNTARGETED, 1);
    CHECK(
        (actor->flags & (ENEMY_FLAG_PURPLE_FLASH | ENEMY_FLAG_UNTARGETED))
        == (ENEMY_FLAG_PURPLE_FLASH | ENEMY_FLAG_UNTARGETED));
    EnemySetup_Int(actor, ECL_OP_SET_FLAGS, ENEMY_FLAG_INTANGIBLE);
    CHECK((actor->flags & ENEMY_FLAG_INTANGIBLE) != 0);
    EnemySetup_Int(actor, ECL_OP_CLEAR_FLAGS, ENEMY_FLAG_INTANGIBLE);
    CHECK((actor->flags & ENEMY_FLAG_INTANGIBLE) == 0);
    CHECK_EQ_INT(EnemySetup_Exec(actor, 0x116, nullptr, 0, 0), ECL_STEP_NEXT);
    const int32_t score = g_Session->score.value;
    EnemySetup_Int(actor, ECL_OP_ADD_SCORE_POPUP, 1230);
    CHECK_EQ_INT(g_Session->score.value, score + 123);
    CHECK_EQ_INT(g_PopupPool->popups[0].length, 4);
    EnemySetup_End();
}

TEST(three_way_rank_selectors_keep_the_low_and_middle_operand_zero)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    const int32_t ranks[] = { -1024, -512, 0, 511, 512, 1024 };
    for (int32_t i = 0; i < 6; i++) {
        Session_AddRank(ranks[i] - g_Session->rank);
        actor->int_vars[0] = 90;
        actor->float_vars[0] = 90;
        ECL_ARG integers[] = { { .i = -9985 }, { .i = 20 }, { .i = 30 } };
        ECL_ARG reals[] = { { .f = -9981 }, { .f = 20 }, { .f = 30 } };
        EnemySetup_Exec(actor, ECL_OP_SELECT_BY_RANK_INT_3, integers, 3, 1);
        EnemySetup_Exec(actor, ECL_OP_SELECT_BY_RANK_FLOAT_3, reals, 3, 1);
        CHECK_EQ_INT(actor->int_vars[0], ranks[i] >= 512 ? 30 : 90);
        EnemySetup_CheckFloat(actor->float_vars[0], ranks[i] >= 512 ? 30 : 90);
    }
    for (int32_t difficulty = 0; difficulty < 5; difficulty++) {
        Session_SetDifficulty(difficulty);
        ECL_ARG reals[] = {
            { .f = -9981 }, { .f = 11 }, { .f = 22 }, { .f = 33 }, { .f = 44 },
        };
        EnemySetup_Exec(actor, ECL_OP_SELECT_BY_DIFFICULTY_FLOAT, reals, 5, 1);
        EnemySetup_CheckFloat(
            actor->float_vars[0],
            difficulty < 3 ? (float)(11 * (difficulty + 1)) : 44);
    }
    EnemySetup_End();
}

TEST(drop_commands_remap_boss_categories_and_clear_the_full_counter_array)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    EnemySetup_Int(actor, ECL_OP_SET_BOSS, 0);
    EnemySetup_Int(actor, ECL_OP_SET_MAIN_DROP, 1);
    CHECK_EQ_INT(actor->drops.main, 10);
    ECL_ARG drop[] = { { .i = 4 }, { .i = 3 } };
    EnemySetup_Exec(actor, ECL_OP_SET_EXTRA_DROP_COUNT, drop, 2, 0);
    CHECK_EQ_INT(actor->drops.counts[10], 3);
    EnemySetup_Int(actor, ECL_OP_CLEAR_EXTRA_DROPS, 0);
    CHECK_EQ_INT(actor->drops.counts[10], 0);
    EnemySetup_Int(actor, ECL_OP_DROP_ITEMS, 0);
    CHECK_EQ_INT(actor->drops.main, 0);
    CHECK_EQ_INT(g_ItemPool->active_count, 0);
    CHECK_EQ_INT(g_ItemPool->items[0].state, ITEM_FALLING);
    CHECK_EQ_INT(g_ItemPool->items[1].state, ITEM_FREE);
    CHECK_EQ_INT(g_ItemPool->items[0].type, ITEM_BOSS_POWER);
    ItemPool_SetEnabled(true);
    Chain_RunCalc();
    CHECK_EQ_INT(g_ItemPool->active_count, 1);
    EnemySetup_End();
}

TEST(ripple_grows_tints_its_middle_and_ends_at_limit_zero)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    actor->final.pos = (VEC3) { 0.0f, 100.0f, 0.0f };
    ECL_ARG ripple[] = { { .f = 20.0f }, { .i = (int32_t)0xff0000ffu } };
    EnemySetup_Exec(actor, ECL_OP_SET_RIPPLE, ripple, 2, 0);
    CHECK_EQ_INT(actor->ripple.mesh.rows, 17);
    CHECK_EQ_INT(actor->ripple.mesh.columns, 17);
    EnemySetup_CheckFloat(actor->ripple.radius, 16.0f);
    // A new enemy skips its first frame.
    EnemySetup_Run(2);
    EnemySetup_CheckFloat(actor->ripple.radius, 18.0f);
    EnemySetup_CheckFloat(actor->ripple.phase.x, MATH_PI_RATIO(1, 16));
    EnemySetup_CheckFloat(actor->ripple.phase.y, MATH_PI_RATIO(1, 32));
    const ANM_VERTEX *const vertices = actor->ripple.mesh.vertices;
    CHECK_EQ_INT(vertices[8 * 17 + 8].color, 0xff0000ff);
    CHECK_EQ_INT(vertices[0].color, 0x00ffffff);
    ECL_ARG none[] = { { .f = 0.0f }, { .i = 0 } };
    EnemySetup_Exec(actor, ECL_OP_SET_RIPPLE, none, 2, 0);
    CHECK_EQ_INT(actor->ripple.mesh.rows, 0);
    EnemySetup_Run(1);
    EnemySetup_End();
}

TEST(ripple_compares_against_the_float_squared_radius)
{
    EnemySetup_Begin();
    ENEMY_RIPPLE ripple = {};
    EnemyRipple_Start(&ripple, 100.0f, 0xff0000ffu);
    // This radius squares up in float, onto the float distance of point
    // 231, which only the float compare keeps inside the ripple.
    const float radius = 0x1.498358p+5f;
    CHECK(radius * radius > (double)radius * radius);
    ripple.radius = radius;
    EnemyRipple_Update(&ripple, (VEC3) { 0.0f, 100.0f, 0.0f });
    CHECK_EQ_INT(ripple.mesh.vertices[13 * 17 + 10].color, 0xffffffff);
    EnemyRipple_Destroy(&ripple);
    EnemySetup_End();
}

TEST(faint_ripple_fades_in_its_middle_as_it_grows)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    actor->final.pos = (VEC3) { 0.0f, 100.0f, 0.0f };
    SpellCard_Start(0xad, 0xad, "Faint", 120, &actor->final.pos);
    ECL_ARG ripple[] = { { .f = 100.0f }, { .i = (int32_t)0xff0000ffu } };
    EnemySetup_Exec(actor, ECL_OP_SET_RIPPLE, ripple, 2, 0);
    const ANM_VERTEX *const middle = &actor->ripple.mesh.vertices[8 * 17 + 8];
    // A new enemy skips its first frame.
    EnemySetup_Run(2);
    EnemySetup_CheckFloat(actor->ripple.radius, 18.0f);
    CHECK_EQ_INT(middle->color, 0x000000ff);
    EnemySetup_Run(15);
    EnemySetup_CheckFloat(actor->ripple.radius, 48.0f);
    CHECK_EQ_INT(middle->color, 0x7f0000ff);
    EnemySetup_Run(8);
    EnemySetup_CheckFloat(actor->ripple.radius, 64.0f);
    CHECK_EQ_INT(middle->color, 0xff0000ff);
    EnemySetup_End();
}
