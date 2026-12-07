#include "tests/th04/fakes/data.h"

#include "tests/th04/sound.h"
#include "th04/assets/loaders/data.h"

static bool m_FailMount;

void FakeData_FailMount(const bool fail)
{
    m_FailMount = fail;
}

RESULT Data_MountArchives(VFS *files)
{
    FAIL_IF(m_FailMount, "Damaged archive");
    TestSound_MountFiles(files, TEST_SOUND_VALID);
    return OK;
}
