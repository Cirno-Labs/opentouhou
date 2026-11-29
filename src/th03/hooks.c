#include "th03/hooks.h"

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
