#include "th03/audio.h"

#include "core/base/assert.h"

static const uint8_t m_Priorities[33] = {
    0,  0,  32, 16, 2,  18, 18, 18, 64, 16, 17, 2,
    17, 32, 18, 18, 18, 18, 32, 32, 18, 18, 14,
};

static const uint8_t m_Lengths[33] = {
    0,  0, 36, 16, 4,  16, 8,  10, 48, 80, 24, 17,
    11, 4, 80, 16, 48, 74, 50, 32, 24, 68, 0,
};

static PMD *m_Pmd;
static uint8_t m_Playing = 255;
static uint8_t m_Frame;

void Audio_InitEffects(PMD *const pmd)
{
    m_Pmd = pmd;
    Audio_ResetEffects();
}

void Audio_ResetEffects(void)
{
    m_Playing = 255;
    m_Frame = 0;
}

void Audio_PlayEffect(const int16_t id)
{
    if (m_Pmd == nullptr || id < 0) {
        return;
    }
    ASSERT(id < 33);
    if (m_Playing == 255) {
        m_Playing = (uint8_t)id;
    } else if (m_Priorities[m_Playing] <= m_Priorities[id]) {
        m_Playing = (uint8_t)id;
        m_Frame = 0;
    }
}

void Audio_UpdateEffects(void)
{
    if (m_Pmd == nullptr || m_Playing == 255) {
        return;
    }
    if (m_Frame == 0) {
        Pmd_Effect(m_Pmd, m_Playing);
    }
    if (++m_Frame > m_Lengths[m_Playing]) {
        Audio_ResetEffects();
    }
}
