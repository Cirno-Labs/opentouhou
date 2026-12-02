#include "tests/th04/fakes/data.h"

#include "th04/assets/data.h"

static bool m_FailMount;

void FakeData_FailMount(const bool fail)
{
    m_FailMount = fail;
}

RESULT Data_MountArchives(VFS *files)
{
    FAIL_IF(m_FailMount, "Damaged archive");
    return OK;
}
