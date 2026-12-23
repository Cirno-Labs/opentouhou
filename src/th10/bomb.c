#include "th10/bomb.h"

#include "th10/anm.h"
#include "th10/bullet_pool.h"
#include "th10/effect_pool.h"
#include "th10/enemy/pool.h"
#include "th10/frame_timer.h"
#include "th10/game_time.h"
#include "th10/laser_pool.h"
#include "th10/playfield.h"
#include "th10/session.h"
#include "th10/sound.h"
#include "th10/spell_card.h"

#include "stg/chain.h"

#include <string.h>

#define M_CALC_PRIORITY 17
#define M_START_RADIUS 32.0f
#define M_SOUND 38
#define M_RANK (-128)
#define M_NEAR_DAMAGE 5
#define M_NEAR_BOSS_DAMAGE 38
#define M_NEAR_CARD_DAMAGE 3 // from a bomb that started early in the card
#define M_NEAR_LATE_CARD_DAMAGE 38
#define M_LATE_CARD_FRAME 60
// The cards from M_FIRST_SLOW_CARD to M_LAST_SLOW_CARD and M_SLOW_CARD
// slow the bomb down, and it cancels every bullet in its radius.
#define M_FIRST_SLOW_CARD 93
#define M_LAST_SLOW_CARD 96
#define M_SLOW_CARD 109
#define M_SLOW_SCRIPT 0x1b9
#define M_SLOW_RISE 0.5f

static BOMB m_Bomb;
static CHAIN_ELEM m_CalcElem;

const BOMB *const g_Bomb = &m_Bomb;

static const BOMB_STRATEGY *const m_Strategies[CHARACTER_COUNT] = {
    [CHARACTER_REIMU] = &g_BombReimu,
    [CHARACTER_MARISA] = &g_BombMarisa,
};

const BOMB_STRATEGY g_BombReimu = {
    .script = 0x190,
    .rise = 1.0f,
    .far_boss_damage = 20,
    .far_card_damage = 26,
};

const BOMB_STRATEGY g_BombMarisa = {
    .script = 0x197,
    .rise = 1.3f,
    .far_boss_damage = 16,
    .far_card_damage = 23,
};

static bool M_IsSlowCardRange(void)
{
    const int32_t card = g_SpellCard->card;
    return card >= M_FIRST_SLOW_CARD && card <= M_LAST_SLOW_CARD;
}

// Returns whether a slow card runs; the last of them counts while no card
// runs as well, as the original tests it at the start and in the cancels.
// The rise tests it differently (M_IsSlowCardRising).
static bool M_IsSlowCard(void)
{
    return (g_SpellCard->active && M_IsSlowCardRange())
        || g_SpellCard->card == M_SLOW_CARD;
}

// Returns whether a slow card runs, the last of them only in a card too:
// the original's rise tests the card this way, unlike M_IsSlowCard.
static bool M_IsSlowCardRising(void)
{
    return g_SpellCard->active
        && (M_IsSlowCardRange() || g_SpellCard->card == M_SLOW_CARD);
}

static void M_Start(BOMB *const bomb)
{
    const int32_t script =
        M_IsSlowCard() ? M_SLOW_SCRIPT : bomb->strategy->script;
    bomb->vm = Anm_SpawnAt(
        ANM_SPAWN_PRIMARY_BACK, EFFECT_POOL_SLOT, script, 0,
        Playfield_ToScreen(bomb->pos));
    Sound_PlayEffectAt(M_SOUND, bomb->pos.x);
}

// Cancels the bullets and cuts the lasers within the radius, into items
// outside a spell card. Outside the slow cards, bullets whose countdown
// runs stay.
static void M_Cancel(const BOMB *const bomb)
{
    const bool items = !g_SpellCard->active;
    if (M_IsSlowCard()) {
        if (items) {
            BulletPool_ClearCircleToItems(bomb->pos, bomb->radius);
        } else {
            BulletPool_ClearCircle(bomb->pos, bomb->radius);
        }
    } else {
        BulletPool_ClearCircleButCountdown(bomb->pos, bomb->radius, items);
    }
    if (items) {
        LaserPool_CutCircleToItems(bomb->pos, bomb->radius);
    } else {
        LaserPool_CutCircle(bomb->pos, bomb->radius);
    }
}

// Returns false once the sprite is gone.
static bool M_Update(BOMB *const bomb)
{
    ANM_VM *const vm = Anm_Find(bomb->vm);
    if (vm == nullptr) {
        bomb->vm = 0;
        return false;
    }
    const bool slow = M_IsSlowCardRising();
    bomb->pos.y -= slow ? M_SLOW_RISE : bomb->strategy->rise;
    Anm_PlaceAt(vm, Playfield_ToScreen(bomb->pos));
    bomb->radius = vm->scale_y;
    M_Cancel(bomb);
    return true;
}

// Deals 5 within the radius, 38 there while a boss is there, and the
// strategy's own damage to a boss outside it. In a spell card it deals 3
// within, or 38 within and the strategy's card damage outside from a bomb
// that started late in the card.
static int32_t M_CalcDamage(const BOMB *const bomb, const VEC3 pos)
{
    const bool boss = g_EnemyPool->bosses[0] != nullptr;
    const bool card = g_SpellCard->active;
    const float dy = pos.y - bomb->pos.y;
    const float dx = pos.x - bomb->pos.x;
    if (dx * dx + dy * dy < bomb->radius * bomb->radius) {
        if (card && bomb->late_in_card) {
            return M_NEAR_LATE_CARD_DAMAGE;
        }
        if (card) {
            return M_NEAR_CARD_DAMAGE;
        }
        return boss ? M_NEAR_BOSS_DAMAGE : M_NEAR_DAMAGE;
    }
    if (card) {
        return bomb->late_in_card ? bomb->strategy->far_card_damage : 0;
    }
    return boss && !bomb->late_in_card ? bomb->strategy->far_boss_damage : 0;
}

static CHAIN_STATUS M_Calc(void *const arg)
{
    Bomb_Update();
    return CHAIN_CONTINUE;
}

void Bomb_Reset(void)
{
    memset(&m_Bomb, 0, sizeof(m_Bomb));
}

RESULT Bomb_Register(void)
{
    Bomb_Reset();
    Chain_InitElem(&m_CalcElem, M_Calc, nullptr);
    return Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY);
}

void Bomb_Remove(void)
{
    Chain_Remove(&m_CalcElem);
    Bomb_Reset();
}

BOMB_RESULT Bomb_Start(const VEC3 player_pos)
{
    BOMB *const bomb = &m_Bomb;
    if (bomb->running) {
        return (BOMB_RESULT) {};
    }
    bomb->running = true;
    bomb->strategy = m_Strategies[g_Session->run.character];
    FrameTimer_Reset(&bomb->timer);
    bomb->radius = M_START_RADIUS;
    bomb->pos = player_pos;
    M_Start(bomb);
    SpellCard_LoseCapture();
    Session_AddRank(M_RANK);
    bomb->late_in_card =
        g_SpellCard->active && g_SpellCard->timer.current >= M_LATE_CARD_FRAME;
    return (BOMB_RESULT) { .started = true };
}

BOMB_RESULT Bomb_Update(void)
{
    BOMB *const bomb = &m_Bomb;
    if (!bomb->running) {
        return (BOMB_RESULT) {};
    }
    if (!M_Update(bomb)) {
        bomb->running = false;
        return (BOMB_RESULT) { .stopped = true };
    }
    FrameTimer_Tick(&bomb->timer, GameTime_GetSpeed());
    return (BOMB_RESULT) {};
}

int32_t Bomb_CalcDamage(const VEC3 pos)
{
    const BOMB *const bomb = &m_Bomb;
    if (!bomb->running) {
        return 0;
    }
    return M_CalcDamage(bomb, pos);
}
