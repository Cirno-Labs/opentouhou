#include "tests/test.h"
#include "tests/th09/th09_ecl_builder.h"
#include "tests/th09/th09_ecl_setup.h"
#include "th09/bullet_pool.h"
#include "th09/buttons.h"
#include "th09/enemy.h"
#include "th09/gui.h"
#include "th09/player.h"
#include "th09/session.h"
#include "th09/spell_card.h"
#include "th09/stage.h"

#include "core/base/log.h"
#include "stg/chain.h"

// Writes enemy.ecl's subroutine 0, which runs for 1000 frames, and the
// character ECL's subroutines 0 to 2, whose enemies take the
// attack levels 1 to 3 and run for 1000 frames, the boss asking for its
// name on its second frame, and registers the spell cards.
static void M_Setup(const char *const case_name)
{
    EclSetup_Prepare(case_name);
    const int32_t enemy = EclBuilder_BeginSub(&g_EclSetupEnemy);
    ECL_NOARGS(&g_EclSetupEnemy, enemy, 1000, ECL_OP_NOP);
    for (int32_t i = 0; i < SPELL_CARD_LEVEL_COUNT; i++) {
        ECL_BUILDER *const b = &g_EclSetupCharacter;
        const int32_t sub = EclBuilder_BeginSub(b);
        ECL_INSTR(b, sub, 0, ECL_OP_SET_ATTACK_LEVEL, 0, (uint32_t)(i + 1));
        if (i == SPELL_CARD_BOSS) {
            ECL_NOARGS(b, sub, 1, ECL_OP_START_BOSS_ATTACK);
        }
        ECL_NOARGS(b, sub, 1000, ECL_OP_NOP);
    }
    EclSetup_Register();
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        CHECK(Result_Log(SpellCard_Register(side), LOG_LEVEL_ERROR));
        Player_SetLevel(side, 5);
    }
}

// Has the player state that a round in play gives it.
static PLAYER *M_Player(const SIDE_ID side)
{
    return (PLAYER *)&g_Players[side];
}

static PLAYER_INPUT M_HoldBomb([[maybe_unused]] const SIDE_ID side)
{
    return (PLAYER_INPUT) { .held = BUTTONS_MASK_bomb };
}

static void M_Nothing([[maybe_unused]] const SIDE_ID side)
{
}

static void M_StartNothing(
    [[maybe_unused]] const SIDE_ID side, [[maybe_unused]] const float release)
{
}

static const PLAYER_STRATEGY m_Bomber = {
    .init = M_Nothing,
    .start = M_StartNothing,
    .reset = M_Nothing,
    .control = M_HoldBomb,
};

static void M_Teardown(void)
{
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        SpellCard_Remove(side);
    }
    EclSetup_Teardown();
}

static void M_Run(const int32_t ticks)
{
    for (int32_t i = 0; i < ticks; i++) {
        CHECK_EQ_INT((int32_t)Chain_RunCalc(), (int32_t)CHAIN_RUN_CONTINUE);
    }
}

TEST(an_attack_spawns_its_enemy_and_holds_both_sides_for_31_updates)
{
    M_Setup("attack_hold");
    SpellCard_Start(SIDE_P2, SPELL_CARD_LEVEL_2);
    CHECK(EnemyPool_FindAttack(SIDE_P2, 1) != nullptr);
    CHECK(g_SpellCards[SIDE_P2].attack.active);
    CHECK_EQ_INT(g_SpellCards[SIDE_P2].attack.name, SPELL_CARD_NAME_WAITING);
    CHECK_EQ_INT(g_SpellCards[SIDE_P1].sent.attacks, 1);
    // The sender's shot level rises after the shown one.
    CHECK_EQ_INT(g_Players[SIDE_P1].state.level, 6);
    CHECK_EQ_INT(g_Players[SIDE_P1].state.base_level, 5);
    CHECK(g_Session->match.held[SIDE_P2]);
    CHECK(!g_Session->match.held[SIDE_P1]);
    M_Run(31);
    CHECK(g_Session->match.held[SIDE_P2]);
    M_Run(1);
    CHECK(!g_Session->match.held[SIDE_P2]);
    // It runs out after 192 frames.
    M_Run(161);
    CHECK(g_SpellCards[SIDE_P2].attack.active);
    M_Run(1);
    CHECK(!g_SpellCards[SIDE_P2].attack.active);
    M_Teardown();
}

TEST(a_boss_ends_the_senders_boss_and_starts_none_over_its_own)
{
    M_Setup("boss_counter");
    SpellCard_Start(SIDE_P1, SPELL_CARD_BOSS);
    CHECK(EnemyPool_FindAttack(SIDE_P1, 3) != nullptr);
    CHECK_EQ_INT(g_SpellCards[SIDE_P2].sent.bosses, 1);
    SpellCard_Start(SIDE_P2, SPELL_CARD_BOSS);
    CHECK(EnemyPool_FindAttack(SIDE_P1, 3)->flags.cancelled);
    CHECK(EnemyPool_FindAttack(SIDE_P2, 3) != nullptr);
    CHECK_EQ_INT(g_SpellCards[SIDE_P1].sent.bosses, 1);
    CHECK_EQ_INT(g_SpellCards[SIDE_P1].sent.counters, 1);
    SpellCard_Start(SIDE_P2, SPELL_CARD_BOSS);
    CHECK_EQ_INT(g_SpellCards[SIDE_P1].sent.bosses, 1);
    // Each boss raised both sides' base levels.
    CHECK_EQ_INT(g_Players[SIDE_P1].state.base_level, 7);
    CHECK_EQ_INT(g_Players[SIDE_P2].state.base_level, 7);
    CHECK_EQ_INT(g_Players[SIDE_P1].state.level, 5);
    M_Teardown();
}

TEST(a_boss_shows_its_name_once_its_enemy_runs_and_ends_with_it)
{
    M_Setup("boss_name");
    CHECK(!SpellCard_ShowName(SIDE_P2, true));
    SpellCard_Start(SIDE_P2, SPELL_CARD_BOSS);
    CHECK(g_SpellCards[SIDE_P2].boss.active);
    // The hold keeps the enemy from its second frame.
    M_Run(31);
    CHECK_EQ_INT(g_SpellCards[SIDE_P2].boss.name, SPELL_CARD_NAME_WAITING);
    M_Run(3);
    CHECK_EQ_INT(g_SpellCards[SIDE_P2].boss.name, SPELL_CARD_NAME_NONE);
    CHECK_EQ_INT(g_Stages[SIDE_P2].spell_card.state, 1);
    ENEMY *const boss = EnemyPool_FindAttack(SIDE_P2, 3);
    boss->flags.active = false;
    M_Run(1);
    CHECK(!g_SpellCards[SIDE_P2].boss.active);
    CHECK_EQ_INT(g_Stages[SIDE_P2].spell_card.state, 0);
    M_Teardown();
}

TEST(a_hold_holds_its_side_alone)
{
    M_Setup("hold");
    SpellCard_Start(SIDE_P2, SPELL_CARD_LEVEL_3);
    SpellCard_Hold(SIDE_P1);
    CHECK(g_Session->match.held[SIDE_P1]);
    CHECK(!g_Session->match.held[SIDE_P2]);
    M_Run(32);
    CHECK(!g_Session->match.held[SIDE_P1]);
    M_Teardown();
}

TEST(the_banner_shows_the_senders_level_and_the_kind)
{
    M_Setup("banner");
    const ANM_SPRITE sprite = {
        .slot = ANM_SLOT_FRONT,
        .width = 8.0f,
        .height = 8.0f,
        .texture_width = 256.0f,
        .texture_height = 256.0f,
    };
    for (int32_t i = 0x15; i < 0x23; i++) {
        Anm_SetSpriteEntry(GUI_FRONT_SPRITE + i, &sprite);
    }
    Player_SetLevel(SIDE_P1, 12);
    SpellCard_Start(SIDE_P2, SPELL_CARD_LEVEL_3);
    const ANM_VM *const levels = g_SpellCards[SIDE_P2].levels;
    CHECK_EQ_INT(levels[2].sprite, GUI_FRONT_SPRITE + 0x15 + 1);
    CHECK_EQ_INT(levels[3].sprite, GUI_FRONT_SPRITE + 0x19 + 1);
    CHECK_EQ_INT(levels[4].sprite, GUI_FRONT_SPRITE + 0x19 + 2);
    M_Teardown();
}

// Has P1 hold bomb from now on, with a full gauge.
static void M_Bomb(void)
{
    Player_Remove(SIDE_P1);
    CHECK(Result_Log(Player_Register(SIDE_P1, &m_Bomber), LOG_LEVEL_ERROR));
    Player_SetState(SIDE_P1, PLAYER_ALIVE);
    Player_AddGauge(SIDE_P1, PLAYER_GAUGE_MAX);
}

TEST(a_bomb_press_spends_a_full_gauge_on_the_boss)
{
    M_Setup("gauge_boss");
    M_Bomb();
    M_Run(1);
    CHECK(g_SpellCards[SIDE_P2].boss.active);
    CHECK_EQ_INT(g_SpellCards[SIDE_P1].sent.bosses, 1);
    CHECK(g_Players[SIDE_P1].shots.gauge < 200.0f);
    M_Teardown();
}

TEST(a_bomb_press_over_a_boss_starts_level_3_and_keeps_100)
{
    M_Setup("gauge_level_3");
    SpellCard_Start(SIDE_P2, SPELL_CARD_BOSS);
    M_Run(33); // past the hold
    M_Bomb();
    M_Run(1);
    CHECK(g_SpellCards[SIDE_P2].attack.active);
    CHECK_EQ_INT(g_SpellCards[SIDE_P2].attack.level, SPELL_CARD_LEVEL_3);
    CHECK(g_Players[SIDE_P1].shots.gauge >= 100.0f);
    CHECK(g_Players[SIDE_P1].shots.gauge < 200.0f);
    M_Teardown();
}

TEST(a_combo_sends_the_boss_past_100000_and_300000_and_level_3_past_500000)
{
    M_Setup("combo");
    CHECK_EQ_INT(g_Session->rank.value, 0); // the combo takes values as given
    const VEC3 pos = { 0.0f, 100.0f, 0.0f };
    Player_AddCombo(SIDE_P1, pos, 0, 0, 0, 100000);
    CHECK(g_SpellCards[SIDE_P2].boss.active);
    CHECK_EQ_INT(g_SpellCards[SIDE_P1].sent.bosses, 1);
    // Past 300000, no boss starts over the one that runs.
    Player_AddCombo(SIDE_P1, pos, 0, 0, 0, 200000);
    CHECK_EQ_INT(g_SpellCards[SIDE_P1].sent.bosses, 1);
    Player_AddCombo(SIDE_P1, pos, 0, 0, 0, 200000);
    CHECK(g_SpellCards[SIDE_P2].attack.active);
    CHECK_EQ_INT(g_SpellCards[SIDE_P2].attack.level, SPELL_CARD_LEVEL_3);
    CHECK_EQ_INT(g_SpellCards[SIDE_P1].sent.attacks, 1);
    CHECK_EQ_INT(g_SpellCards[SIDE_P1].sent.bosses, 1);
    M_Teardown();
}

TEST(tewi_spends_her_gauge_in_place_of_her_last_life)
{
    M_Setup("tewi");
    Session_SetCharacter(SIDE_P1, CHARACTER_TEWI);
    M_Player(SIDE_P1)->state.lives = 1;
    Player_AddGauge(SIDE_P1, PLAYER_GAUGE_MAX);
    Player_SubGauge(SIDE_P1, 100.0f);
    Player_Die(SIDE_P1);
    CHECK_EQ_INT(g_Players[SIDE_P1].state.lives, 1);
    CHECK(!g_Gui->round.decided);
    CHECK(g_SpellCards[SIDE_P2].attack.active);
    CHECK_EQ_INT(g_SpellCards[SIDE_P2].attack.level, SPELL_CARD_LEVEL_3);
    M_Teardown();
}

TEST(the_round_bonus_counts_what_the_winner_sent)
{
    M_Setup("bonus");
    SpellCard_Start(SIDE_P2, SPELL_CARD_LEVEL_2);
    SpellCard_Start(SIDE_P2, SPELL_CARD_LEVEL_3);
    SpellCard_Start(SIDE_P1, SPELL_CARD_BOSS);
    SpellCard_Start(SIDE_P2, SPELL_CARD_BOSS);
    CHECK_EQ_INT(g_SpellCards[SIDE_P1].sent.attacks, 2);
    CHECK_EQ_INT(g_SpellCards[SIDE_P1].sent.bosses, 1);
    CHECK_EQ_INT(g_SpellCards[SIDE_P1].sent.counters, 1);
    CHECK_EQ_INT(g_Gui->round.winner, SIDE_P1);
    Gui_ScoreRoundBonus();
    CHECK_EQ_INT(g_Gui->round.bonus.level_1_attacks, 2 * 150000);
    CHECK_EQ_INT(g_Gui->round.bonus.level_2_attacks, 300000);
    CHECK_EQ_INT(g_Gui->round.bonus.level_3_attacks, 300000);
    // A scored round stops the bomb presses of the tests that follow.
    ((GUI *)g_Gui)->round.state = GUI_ROUND_PLAYING;
    M_Teardown();
}

TEST(a_hold_stops_the_players_bullets_and_enemies)
{
    M_Setup("held");
    Player_SetState(SIDE_P1, PLAYER_ALIVE);
    BULLET_SHOOTER shooter;
    BulletPool_ResetShooter(&shooter);
    shooter.type = 1;
    shooter.pos = (VEC3) { 0.0f, 100.0f, 0.0f };
    shooter.rows = 1;
    shooter.columns = 1;
    const BULLET *const bullet =
        BulletPool_FirePattern(SIDE_P1, BULLET_SET_ATTACK, &shooter);
    const VEC3 pos = { 0.0f, 100.0f, 0.0f };
    const ENEMY *const enemy = EclSetup_Spawn(ECL_FILE_ENEMY, 0, pos, false);
    M_Run(1);
    const int32_t idle = g_Players[SIDE_P1].combo.idle_frames;
    const int32_t age = bullet->timer.current;
    const int32_t time = enemy->script.state.timer.current;
    SpellCard_Start(SIDE_P2, SPELL_CARD_LEVEL_2);
    CHECK(Session_IsHeld());
    M_Run(31);
    CHECK_EQ_INT(g_Players[SIDE_P1].combo.idle_frames, idle);
    CHECK_EQ_INT(bullet->timer.current, age);
    CHECK_EQ_INT(enemy->script.state.timer.current, time);
    M_Run(2);
    CHECK(!Session_IsHeld());
    CHECK(g_Players[SIDE_P1].combo.idle_frames > idle);
    CHECK(bullet->timer.current > age);
    CHECK(enemy->script.state.timer.current > time);
    M_Teardown();
}
