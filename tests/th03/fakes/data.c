#include "tests/th03/fakes/data.h"

#include "th03/assets/data.h"

bool fake_DataFailure;

RESULT Data_MountArchives(VFS *const files)
{
    FAIL_IF(fake_DataFailure, "Invalid TH03 archive");
    return OK;
}
