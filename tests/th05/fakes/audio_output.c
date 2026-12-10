#include "tests/th05/fakes/audio_output.h"

#include "pc98/pmd/output.h"

static PMD *m_Driver;
static uint64_t m_Hash;
static bool m_FailRender;

RESULT PmdOutput_Open(const ALLOCATOR *allocator, PMD_OUTPUT **out)
{
    return FAIL("Use the real output module for live audio tests");
}

RESULT PmdOutput_Render(PMD_OUTPUT *output, PMD *const pmd, size_t frames)
{
    m_Driver = pmd;
    while (frames != 0) {
        OPNA_FRAME samples[800];
        const size_t count =
            frames < ARRAY_SIZE(samples) ? frames : ARRAY_SIZE(samples);
        Pmd_Render(pmd, samples, count);
        for (size_t i = 0; i < count; i++) {
            for (size_t channel = 0; channel < 2; channel++) {
                m_Hash = (m_Hash ^ (uint32_t)samples[i].fm_rhythm[channel])
                    * UINT64_C(1099511628211);
            }
            for (size_t channel = 0; channel < 3; channel++) {
                m_Hash = (m_Hash ^ (uint32_t)samples[i].ssg[channel])
                    * UINT64_C(1099511628211);
            }
        }
        frames -= count;
    }
    if (m_FailRender) {
        m_FailRender = false;
        return FAIL("Injected output submission failure");
    }
    return OK;
}

void PmdOutput_Close(PMD_OUTPUT *output)
{
}

PMD *FakeAudioOutput_GetDriver(void)
{
    return m_Driver;
}

uint64_t FakeAudioOutput_GetHash(void)
{
    return m_Hash;
}

void FakeAudioOutput_Reset(void)
{
    m_Driver = nullptr;
    m_Hash = UINT64_C(14695981039346656037);
    m_FailRender = false;
}

void FakeAudioOutput_FailNextRender(void)
{
    m_FailRender = true;
}
