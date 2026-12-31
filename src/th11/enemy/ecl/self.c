#include "th11/enemy/callbacks.h"
#include "th11/enemy/ecl/host.h"
#include "th11/enemy/ripple.h"
#include "th11/game_time.h"
#include "th11/gui.h"
#include "th11/player/character.h"
#include "th11/popup_pool.h"
#include "th11/session.h"
#include "th11/sound.h"
#include "th11/spell_card.h"

#include "core/base/assert.h"
#include "core/math/x87.h"

#include <string.h>

static int32_t M_Integer(
    ENEMY *const enemy, const ECL_INSTR *const instr, const int32_t n)
{
    return EnemyEcl_GetIntArg(&enemy->script, instr, n);
}

static float M_Real(
    ENEMY *const enemy, const ECL_INSTR *const instr, const int32_t n)
{
    return EnemyEcl_GetFloatArg(&enemy->script, instr, n);
}

static void M_Flag(ENEMY *const enemy, const int32_t value, const uint32_t mask)
{
    enemy->flags = (enemy->flags & ~mask) | ((value & 1) != 0 ? mask : 0u);
}

static int32_t M_Drop(const ENEMY *const enemy, const int32_t type)
{
    if ((enemy->flags & ENEMY_FLAG_BOSS) != 0) {
        if (type == 1) {
            return 10;
        }
        if (type == 4) {
            return 11;
        }
    }
    return type;
}

static int32_t M_Difficulty(void)
{
    const int32_t difficulty = g_Session->run.difficulty;
    return difficulty < 3 ? difficulty : 3;
}

static int32_t M_Target(const ECL_INSTR *const instr, const int32_t word)
{
    if (instr->target >= 0) {
        return instr->target;
    }
    ASSERT(instr->payload != nullptr && (word + 1) * 4 < instr->word_count * 4);
    return instr->payload[(word + 1) * 4] != 0 ? -2 : -1;
}

static void M_Rank(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    const int32_t rank = g_Session->rank;
    const bool real = instr->opcode == ECL_OP_SELECT_BY_RANK_FLOAT_3
        || instr->opcode == ECL_OP_SELECT_BY_RANK_FLOAT_5
        || instr->opcode == ECL_OP_LERP_BY_RANK_FLOAT;
    const bool linear = instr->opcode == ECL_OP_LERP_BY_RANK_FLOAT
        || instr->opcode == ECL_OP_LERP_BY_RANK_INT;
    const bool five = instr->opcode == ECL_OP_SELECT_BY_RANK_FLOAT_5
        || instr->opcode == ECL_OP_SELECT_BY_RANK_INT_5;
    int32_t n = 0;
    if (five) {
        if (rank >= 600) {
            n = 4;
        } else if (rank >= 200) {
            n = 3;
        } else if (rank >= -200) {
            n = 2;
        } else if (rank >= -400) {
            n = 1;
        }
    } else if (rank >= 512) {
        n = 2;
    }
    if (real) {
        if (linear) {
            const float lower = M_Real(enemy, instr, 1);
            const float upper = M_Real(enemy, instr, 2);
            const float value =
                (float)(((double)upper - lower) * ((double)rank + 1024.0)
                            * (1.0 / 2048.0)
                        + lower);
            void *const destination =
                EnemyEcl_GetFloatVar(&enemy->script, instr, 0);
            memcpy(destination, &value, sizeof(value));
        } else {
            void *const destination =
                EnemyEcl_GetFloatVar(&enemy->script, instr, 0);
            const float value = M_Real(enemy, instr, n);
            memcpy(destination, &value, sizeof(value));
        }
    } else if (linear) {
        const int32_t lower = M_Integer(enemy, instr, 1);
        const int32_t upper = M_Integer(enemy, instr, 2);
        const int32_t product = (int32_t)(((uint32_t)upper - (uint32_t)lower)
                                          * ((uint32_t)rank + 1024u));
        const int32_t value =
            (int32_t)((uint32_t)(product / 2048) + (uint32_t)lower);
        void *const destination = EnemyEcl_GetIntVar(&enemy->script, instr, 0);
        memcpy(destination, &value, sizeof(value));
    } else {
        void *const destination = EnemyEcl_GetIntVar(&enemy->script, instr, 0);
        const int32_t value = M_Integer(enemy, instr, n);
        memcpy(destination, &value, sizeof(value));
    }
}

static void M_StartSpell(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    ASSERT(instr->word_count >= 4);
    const int32_t length = instr->args[3].i;
    ASSERT(length >= 0 && length <= SPELL_CARD_NAME_SIZE);
    ASSERT(instr->word_count * 4 >= 16 + length);
    char name[SPELL_CARD_NAME_SIZE] = {};
    uint8_t key = 0x77;
    uint8_t step = 7;
    for (int32_t i = 0; i < length; i++) {
        name[i] = (char)(instr->payload[16 + i] ^ key);
        key = (uint8_t)(key + step);
        step = (uint8_t)(step + 0x10);
    }
    ASSERT(memchr(name, 0, sizeof(name)) != nullptr);
    const int32_t base = M_Integer(enemy, instr, 0);
    int32_t card = base;
    if (instr->opcode >= ECL_OP_SPELL_START_DIFFICULTY
        && instr->opcode <= ECL_OP_SPELL_START_DIFFICULTY_2) {
        card = (int32_t)((uint32_t)card + (uint32_t)g_Session->run.difficulty
                         - (uint32_t)(instr->opcode
                                      - ECL_OP_SPELL_START_DIFFICULTY));
    }
    M_Integer(enemy, instr, 2);
    const int32_t duration = M_Integer(enemy, instr, 1);
    const ENEMY *const boss = enemy->pool->bosses[0];
    ASSERT(boss != nullptr);
    SpellCard_Start(card, base, name, duration, &boss->final.pos);
    enemy->scaled_damage = true;
    enemy->scaled_life = (int32_t)((uint32_t)enemy->life * 7u);
    FrameTimer_Set(&enemy->timer, 0);
}

// Runs the update hook at index on enemy once. The script goes on whatever
// the hook returns. Index 0 names no hook and is fatal.
static void M_CallUpdateHook(ENEMY *const enemy, const int32_t index)
{
    const ENEMY_UPDATE_HOOK hook = EnemyCallbacks_GetUpdate(index);
    if (hook == nullptr) {
        LOG_FATAL("TH11 enemy update hook %d cannot be called", index);
    }
    hook(enemy);
}

ECL_STEP EnemyEcl_ExecuteSelf(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    switch (instr->opcode) {
    case ECL_OP_SET_MIRRORED:
        M_Flag(enemy, M_Integer(enemy, instr, 0), ENEMY_FLAG_MIRRORED);
        break;
    case ECL_OP_SET_HITBOX:
    case ECL_OP_SET_CONTACT_BOX: {
        VEC2 *const size = instr->opcode == ECL_OP_SET_HITBOX
            ? &enemy->hit_size
            : &enemy->contact_size;
        size->x = M_Real(enemy, instr, 0);
        size->y = M_Real(enemy, instr, 1);
        break;
    }
    case ECL_OP_SET_FLAGS:
        enemy->flags |= (uint32_t)M_Integer(enemy, instr, 0);
        if ((enemy->flags & ENEMY_FLAG_INTANGIBLE) != 0) {
            Enemy_ShowSprites(enemy, false);
        }
        break;
    case ECL_OP_CLEAR_FLAGS:
        enemy->flags &= ~(uint32_t)M_Integer(enemy, instr, 0);
        if ((enemy->flags & ENEMY_FLAG_INTANGIBLE) == 0) {
            Enemy_ShowSprites(enemy, true);
        }
        break;
    case ECL_OP_CLEAR_EXTRA_DROPS:
        memset(enemy->drops.counts, 0, sizeof(enemy->drops.counts));
        break;
    case ECL_OP_SET_EXTRA_DROP_COUNT: {
        const int32_t index = M_Drop(enemy, M_Integer(enemy, instr, 0));
        const int32_t value = M_Integer(enemy, instr, 1);
        ASSERT(index >= 0 && index <= ENEMY_DROP_COUNT);
        if (index == 0) {
            enemy->drops.main = value;
        } else {
            enemy->drops.counts[index - 1] = value;
        }
        break;
    }
    case ECL_OP_SET_DROP_SPREAD: {
        const float height = M_Real(enemy, instr, 1);
        enemy->drops.spread.x = M_Real(enemy, instr, 0);
        enemy->drops.spread.y = height;
        break;
    }
    case ECL_OP_DROP_ITEMS:
        Enemy_DropItems(enemy);
        break;
    case ECL_OP_SET_MAIN_DROP:
        enemy->drops.main = M_Drop(enemy, M_Integer(enemy, instr, 0));
        break;
    case ECL_OP_SET_LIFE:
        enemy->life = M_Integer(enemy, instr, 0);
        enemy->max_life = enemy->life;
        if ((enemy->flags & ENEMY_FLAG_BOSS) != 0) {
            Gui_ClearBossSections();
        }
        enemy->life_to_interrupt = enemy->life;
        if ((enemy->flags & ENEMY_FLAG_BOSS) != 0) {
            enemy->flags |= ENEMY_FLAG_STRONG;
        }
        enemy->scaled_life = (int32_t)((uint32_t)enemy->life * 7u);
        break;
    case ECL_OP_SET_BOSS: {
        const int32_t slot = M_Integer(enemy, instr, 0);
        enemy->pool->player_enabled = false;
        if (slot < 0) {
            if ((enemy->flags & ENEMY_FLAG_BOSS) != 0) {
                EnemyPool_AssignBoss(enemy->boss_index, nullptr);
            }
            enemy->flags &= ~(uint32_t)ENEMY_FLAG_BOSS;
        } else {
            enemy->flags |= ENEMY_FLAG_BOSS;
            EnemyPool_AssignBoss(slot, enemy);
            enemy->boss_index = slot;
        }
        break;
    }
    case ECL_OP_RESET_TIMER:
        FrameTimer_Set(&enemy->timer, 0);
        break;
    case ECL_OP_SET_INTERRUPT: {
        const int32_t limit = M_Integer(enemy, instr, 2);
        const int32_t life = M_Integer(enemy, instr, 1);
        const int32_t slot = M_Integer(enemy, instr, 0);
        ASSERT(slot >= 0 && slot < ENEMY_INTERRUPT_COUNT);
        ENEMY_INTERRUPT *const interrupt = &enemy->interrupts[slot];
        interrupt->life = life;
        if (life >= 0) {
            interrupt->time = limit;
            interrupt->life_sub = M_Target(instr, 3);
            interrupt->time_sub = interrupt->life_sub;
        }
        break;
    }
    case ECL_OP_SET_TIME_CALLBACK: {
        const int32_t slot = M_Integer(enemy, instr, 0);
        ASSERT(slot >= 0 && slot < ENEMY_INTERRUPT_COUNT);
        enemy->interrupts[slot].time_sub = M_Target(instr, 1);
        break;
    }
    case ECL_OP_SET_INVULNERABLE_TIMER:
    case ECL_OP_SET_CONTACT_TIMER: {
        FRAME_TIMER *const timer =
            instr->opcode == ECL_OP_SET_INVULNERABLE_TIMER
            ? &enemy->invulnerable_timer
            : &enemy->contact_timer;
        FrameTimer_Set(timer, M_Integer(enemy, instr, 0));
        break;
    }
    case ECL_OP_PLAY_SOUND:
        Sound_PlayEffectAt(M_Integer(enemy, instr, 0), enemy->final.pos.x);
        break;
    case ECL_OP_WAIT_BOSS_CLEAR:
        if (enemy->pool->bosses[0] != nullptr) {
            return ECL_STEP_WAIT;
        }
        break;
    case ECL_OP_SPELL_START:
    case ECL_OP_SPELL_START_ALT:
    case ECL_OP_SPELL_START_DIFFICULTY:
    case ECL_OP_SPELL_START_DIFFICULTY_1:
    case ECL_OP_SPELL_START_DIFFICULTY_2:
        M_StartSpell(enemy, instr);
        break;
    case ECL_OP_SPELL_END:
        SpellCard_End();
        enemy->scaled_damage = false;
        break;
    case ECL_OP_KILL_ALL_ENEMIES:
        EnemyPool_KillAll();
        break;
    case ECL_OP_SET_SHOOT_RANGE: {
        const double value = M_Real(enemy, instr, 0);
        enemy->shot_range_squared = (float)(value * value);
        break;
    }
    case ECL_OP_SET_BOSS_SECTION: {
        const int32_t color = M_Integer(enemy, instr, 2);
        const float value = M_Real(enemy, instr, 1);
        const int32_t total = enemy->max_life;
        const int32_t slot = M_Integer(enemy, instr, 0);
        Gui_ShowBossSection(slot, (float)((double)value / total), color);
        break;
    }
    case ECL_OP_SELECT_BY_RANK_FLOAT_3:
    case ECL_OP_SELECT_BY_RANK_FLOAT_5:
    case ECL_OP_LERP_BY_RANK_FLOAT:
    case ECL_OP_SELECT_BY_RANK_INT_3:
    case ECL_OP_SELECT_BY_RANK_INT_5:
    case ECL_OP_LERP_BY_RANK_INT:
        M_Rank(enemy, instr);
        break;
    case ECL_OP_SELECT_BY_DIFFICULTY_INT: {
        const int32_t value = M_Integer(enemy, instr, 1 + M_Difficulty());
        void *const destination = EnemyEcl_GetIntVar(&enemy->script, instr, 0);
        memcpy(destination, &value, sizeof(value));
        break;
    }
    case ECL_OP_SELECT_BY_DIFFICULTY_FLOAT: {
        const float value = M_Real(enemy, instr, 1 + M_Difficulty());
        void *const destination =
            EnemyEcl_GetFloatVar(&enemy->script, instr, 0);
        memcpy(destination, &value, sizeof(value));
        break;
    }
    case ECL_OP_SET_BOSS_LIVES:
        Gui_ShowBossLives(M_Integer(enemy, instr, 0));
        break;
    case ECL_OP_FREEZE_SPELL_BONUS:
        SpellCard_FreezeBonus(true);
        break;
    case ECL_OP_STOP_SPELL_RING:
        SpellCard_StopRing();
        break;
    case ECL_OP_SET_UNTARGETED:
        M_Flag(enemy, M_Integer(enemy, instr, 0), ENEMY_FLAG_UNTARGETED);
        break;
    case ECL_OP_SET_COVERED_SCRIPT:
        M_Flag(enemy, M_Integer(enemy, instr, 0), ENEMY_FLAG_COVERABLE);
        enemy->covered_script = M_Integer(enemy, instr, 1);
        enemy->flags &= ~(uint32_t)ENEMY_FLAG_COVERED;
        enemy->uncovered_script = enemy->facing_script;
        break;
    case ECL_OP_SET_GAME_SPEED:
        GameTime_SlowDown(M_Real(enemy, instr, 0));
        break;
    case ECL_OP_WAIT_BY_DIFFICULTY: {
        const float amount = (float)M_Integer(enemy, instr, M_Difficulty());
        enemy->script.active->time -= amount;
        break;
    }
    case ECL_OP_SET_PURPLE_FLASH:
        M_Flag(enemy, M_Integer(enemy, instr, 0), ENEMY_FLAG_PURPLE_FLASH);
        break;
    case ECL_OP_SET_GROUP:
        enemy->group = M_Integer(enemy, instr, 0);
        break;
    case ECL_OP_KILL_ENEMY_GROUP:
        EnemyPool_KillGroup(M_Integer(enemy, instr, 0));
        break;
    case ECL_OP_SET_ANM_LAYER_BASE:
        enemy->layer_base = M_Integer(enemy, instr, 0);
        break;
    case ECL_OP_ANGLE_TO_PLAYER_FROM: {
        const double x = g_Player->movement.pos.x;
        const double y = g_Player->movement.pos.y;
        const float dx = (float)(x - M_Real(enemy, instr, 1));
        const float angle = X87_Atan2((float)(y - M_Real(enemy, instr, 2)), dx);
        void *const destination =
            EnemyEcl_GetFloatVar(&enemy->script, instr, 0);
        memcpy(destination, &angle, sizeof(angle));
        break;
    }
    case ECL_OP_SET_RIPPLE:
        EnemyRipple_Start(
            &enemy->ripple, M_Real(enemy, instr, 0),
            (uint32_t)M_Integer(enemy, instr, 1));
        break;
    case ECL_OP_SET_PLAYER_ENABLED: {
        const uint32_t value = (uint32_t)M_Integer(enemy, instr, 0);
        enemy->pool->player_enabled = (value & 1u) != 0;
        break;
    }
    case ECL_OP_SET_UPDATE_HOOK:
        enemy->update_hook =
            EnemyCallbacks_GetUpdate(M_Integer(enemy, instr, 0));
        break;
    case ECL_OP_SET_DAMAGE_HOOK:
        enemy->damage_hook =
            EnemyCallbacks_GetDamage(M_Integer(enemy, instr, 0));
        break;
    case ECL_OP_SET_CONTACT_HOOK:
        enemy->contact_hook =
            EnemyCallbacks_GetContact(M_Integer(enemy, instr, 0));
        break;
    case ECL_OP_CALL_UPDATE_HOOK:
        M_CallUpdateHook(enemy, M_Integer(enemy, instr, 0));
        break;
    case ECL_OP_ADD_SCORE_POPUP: {
        const int32_t score = M_Integer(enemy, instr, 0);
        Session_AddPoints(score);
        PopupPool_Show(score, enemy->final.pos, 0xffffffff);
        break;
    }
    }
    return ECL_STEP_NEXT;
}
