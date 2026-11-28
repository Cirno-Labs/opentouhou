#include "th02/assets/demos.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

RESULT Demos_Read(READER *reader, DEMO_RECORD *out)
{
    Fake_Called("Demos_Read");
    return Fake_GetReturn("Demos_Read", 0) != 0
        ? FAIL("Demos_Read fake failure")
        : OK;
}

RESULT Demos_Load(VFS *files, DEMO_RECORD out[3])
{
    Fake_Called("Demos_Load");
    return Fake_GetReturn("Demos_Load", 0) != 0
        ? FAIL("Demos_Load fake failure")
        : OK;
}
