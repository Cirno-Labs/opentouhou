#include "th05/session.h"

#include "core/base/hook.h"
#include "pc98/zun/random.h"

#include <string.h>

static SESSION m_Session;

const SESSION *const g_Session = &m_Session;

void Session_Init(void)
{
    memset(&m_Session, 0, sizeof(m_Session));
    m_Session.options = *g_Settings;
    Random_Reset();
}

void Session_Announce(void)
{
    Hook_Call(PROGRAM_EVENT_START, &m_Session);
}

void Session_ApplyOptions(const SETTINGS *const settings)
{
    m_Session.options = *settings;
}

void Session_AdvanceMenuSeed(void)
{
    m_Session.seed++;
}

void Session_MarkLogoShown(void)
{
    m_Session.logo_shown = true;
}
