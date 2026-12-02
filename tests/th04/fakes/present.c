#include "tests/th04/fakes/present.h"

#include "th04/display/present.h"

static bool m_FailInit;
static int m_DrawCount;

void FakePresent_FailInit(const bool fail)
{
    m_FailInit = fail;
}

int FakePresent_GetDrawCount(void)
{
    return m_DrawCount;
}

RESULT Present_Init(void)
{
    m_DrawCount = 0;
    FAIL_IF(m_FailInit, "Presentation unavailable");
    return OK;
}

void Present_Shutdown(void)
{
}

void Present_Draw(void)
{
    m_DrawCount++;
}
