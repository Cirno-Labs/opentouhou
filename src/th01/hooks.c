#include "th01/hooks.h"

static HOOKS m_Hooks;

void Hooks_Set(const HOOKS hooks)
{
    m_Hooks = hooks;
}

void Hooks_CallOnStart(void)
{
    if (m_Hooks.on_start != nullptr) {
        m_Hooks.on_start(m_Hooks.arg);
    }
}

void Hooks_CallOnVSync(void)
{
    if (m_Hooks.on_vsync != nullptr) {
        m_Hooks.on_vsync(m_Hooks.arg);
    }
}

void Hooks_CallOnBoss(int16_t *const hp)
{
    if (m_Hooks.on_boss != nullptr) {
        m_Hooks.on_boss(m_Hooks.arg, hp);
    }
}

void Hooks_CallOnStageTime(uint16_t *const time)
{
    if (m_Hooks.on_stage_time != nullptr) {
        m_Hooks.on_stage_time(m_Hooks.arg, time);
    }
}
