#include "th09/session.h"

#include "core/base/assert.h"

#include <string.h>

static SESSION m_Session;
const SESSION *const g_Session = &m_Session;

void Session_Reset(void)
{
    memset(&m_Session, 0, sizeof(m_Session));
    m_Session.run.characters[SIDE_P2] = 1;
}

void Session_SetMode(const SESSION_MODE mode)
{
    m_Session.run.mode = mode;
}

void Session_SetMatch(const SESSION_MATCH match)
{
    m_Session.run.match = match;
}

void Session_SetDifficulty(const int32_t difficulty)
{
    m_Session.run.difficulty = difficulty;
}

void Session_SetCharacter(const SIDE_ID side, const int32_t character)
{
    ASSERT(side == SIDE_P1 || side == SIDE_P2);
    m_Session.run.characters[side] = character;
}

void Session_SetLives(const SIDE_ID side, const int32_t lives)
{
    ASSERT(side == SIDE_P1 || side == SIDE_P2);
    m_Session.run.lives[side] = lives;
}

void Session_SetCpu(const SIDE_ID side, const bool cpu)
{
    ASSERT(side == SIDE_P1 || side == SIDE_P2);
    m_Session.run.cpu[side] = cpu;
}

void Session_SetVariant(const SIDE_ID side, const int32_t variant)
{
    ASSERT(side == SIDE_P1 || side == SIDE_P2);
    m_Session.run.variants[side] = variant;
}

void Session_SetStage(const int32_t stage)
{
    m_Session.run.stage = stage;
}

void Session_SetStarted(const bool started)
{
    m_Session.run.started = started;
}
