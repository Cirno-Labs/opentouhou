#include "th02/hooks.h"

static HOOKS m_Hooks;

void Hooks_Set(const HOOKS hooks)
{
    m_Hooks = hooks;
}

void Hooks_CallOnVSync(void)
{
    if (m_Hooks.on_vsync != nullptr) {
        m_Hooks.on_vsync(m_Hooks.arg);
    }
}

void Hooks_CallOnStart(SESSION *const session)
{
    if (m_Hooks.on_start != nullptr) {
        m_Hooks.on_start(m_Hooks.arg, session);
    }
}

void Hooks_CallOnBoss(int16_t *const damage, const int16_t threshold)
{
    if (m_Hooks.on_boss != nullptr) {
        m_Hooks.on_boss(m_Hooks.arg, damage, threshold);
    }
}
