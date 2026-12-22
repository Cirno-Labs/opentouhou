#include "th10/session.h"

#include <string.h>

static SESSION m_Session;
const SESSION *const g_Session = &m_Session;

void Session_Reset(void)
{
    memset(&m_Session, 0, sizeof(m_Session));
    m_Session.run.difficulty = DIFFICULTY_NORMAL;
}

void Session_SetCharacter(const int32_t character)
{
    m_Session.run.character = character;
}

void Session_SetShotType(const int32_t shot_type)
{
    m_Session.run.shot_type = shot_type;
}

void Session_SetDifficulty(const int32_t difficulty)
{
    m_Session.run.difficulty = difficulty;
}

void Session_SetPractice(const bool practice)
{
    m_Session.run.practice = practice;
}
