#include "th03/target.h"

#include "th03/enemies.h"

static uint8_t m_Formation;

void Target_Init(void)
{
    m_Formation = 0;
}

MATH16_VECTOR Target_Select(
    const uint8_t player, const MATH16_VECTOR *const boss)
{
    if (boss != nullptr) {
        m_Formation = 254;
        return *boss;
    }
    const ENEMY_TARGET target = Enemies_FindTarget(player);
    m_Formation = target.formation_index;
    return target.center;
}

uint8_t Target_TakeFormation(void)
{
    const uint8_t formation = m_Formation;
    m_Formation = 0;
    return formation;
}
