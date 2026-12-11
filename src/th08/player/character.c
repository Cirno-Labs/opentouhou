#include "th08/player/character.h"

static PLAYER m_Player;
const PLAYER *const g_Player = &m_Player;

bool Player_IsYoukai(void)
{
    return m_Player.youkai;
}
