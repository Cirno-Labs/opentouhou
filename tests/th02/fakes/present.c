#include "pc98/present.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

RESULT Present_Init(void)
{
    Fake_Called("Present_Init");
    return Fake_GetReturn("Present_Init", 0) != 0
        ? FAIL("Present_Init fake failure")
        : OK;
}

void Present_Shutdown(void)
{
    Fake_Called("Present_Shutdown");
}

void Present_Draw(PRESENT_SCANOUT, const GFX_COLOR[16], PRESENT_SCANOUT)
{
    Fake_Called("Present_Draw");
}
