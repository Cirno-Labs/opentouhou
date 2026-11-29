#include "th02/playfield.h"

#include "th02/display/video.h"

#include "core/base/assert.h"

#include <string.h>

static PLAYFIELD_PAGES m_Pages;
const PLAYFIELD_PAGES *const g_PlayfieldPages = &m_Pages;

void Playfield_Clear(void)
{
    memset(&m_Pages, 0, sizeof(m_Pages));
}

void Playfield_ResetPages(void)
{
    m_Pages.front = 1;
    m_Pages.back = 0;
}

void Playfield_SetScroll(const int16_t scroll)
{
    m_Pages.scroll = scroll;
}

void Playfield_Flip(void)
{
    ASSERT(m_Pages.front < 2 && m_Pages.back < 2);
    m_Pages.front = m_Pages.back;
    Video_ShowPage(m_Pages.front);
    m_Pages.back ^= 1;
    Video_AccessPage(m_Pages.back);
}
