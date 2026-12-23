#include "th10/bomb.h"

#include "th10/anm.h"
#include "th10/effect_pool.h"
#include "th10/enemy/pool.h"
#include "th10/frame_timer.h"
#include "th10/game_time.h"
#include "th10/session.h"
#include "th10/sound.h"

#include "stg/chain.h"

#include <string.h>

#define M_CALC_PRIORITY 17
#define M_SCREEN_X 224.0f
#define M_SCREEN_Y 16.0f
#define M_START_RADIUS 32.0f
#define M_SOUND 38
#define M_RANK (-128)
#define M_NEAR_DAMAGE 5
#define M_NEAR_BOSS_DAMAGE 38

static BOMB m_Bomb;
static CHAIN_ELEM m_CalcElem;

const BOMB *const g_Bomb = &m_Bomb;

static const BOMB_STRATEGY *const m_Strategies[CHARACTER_COUNT] = {
    [CHARACTER_REIMU] = &g_BombReimu,
    [CHARACTER_MARISA] = &g_BombMarisa,
};

static VEC3 M_ToScreen(const VEC3 pos)
{
    return (VEC3) { pos.x + M_SCREEN_X, pos.y + M_SCREEN_Y, pos.z };
}

const BOMB_STRATEGY g_BombReimu = {
    .script = 0x190,
    .rise = 1.0f,
    .far_boss_damage = 20,
};

const BOMB_STRATEGY g_BombMarisa = {
    .script = 0x197,
    .rise = 1.3f,
    .far_boss_damage = 16,
};

static void M_Start(BOMB *const bomb)
{
    bomb->vm = Anm_SpawnAt(
        ANM_SPAWN_PRIMARY_BACK, EFFECT_POOL_SLOT, bomb->strategy->script, 0,
        M_ToScreen(bomb->pos));
    Sound_PlayEffectAt(M_SOUND, bomb->pos.x);
}

// Returns false once the sprite is gone.
static bool M_Update(BOMB *const bomb)
{
    ANM_VM *const vm = Anm_Find(bomb->vm);
    if (vm == nullptr) {
        bomb->vm = 0;
        return false;
    }
    bomb->pos.y -= bomb->strategy->rise;
    vm->pos = M_ToScreen(bomb->pos);
    bomb->radius = vm->scale_y;
    return true;
}

// Deals 5 within the radius, 38 there while a boss is there, and the
// strategy's own damage to a boss outside it.
static int32_t M_CalcDamage(const BOMB *const bomb, const VEC3 pos)
{
    const bool boss = g_EnemyPool->bosses[0] != nullptr;
    const float dy = pos.y - bomb->pos.y;
    const float dx = pos.x - bomb->pos.x;
    if (dx * dx + dy * dy < bomb->radius * bomb->radius) {
        return boss ? M_NEAR_BOSS_DAMAGE : M_NEAR_DAMAGE;
    }
    return boss ? bomb->strategy->far_boss_damage : 0;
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
    Session_AddRank(M_RANK);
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
