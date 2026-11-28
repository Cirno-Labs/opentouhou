#include "th02/assets/archive.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

RESULT Archive_Mount(VFS *files)
{
    Fake_Called("Archive_Mount");
    return Fake_GetReturn("Archive_Mount", 0) != 0
        ? FAIL("Archive_Mount fake failure")
        : OK;
}
