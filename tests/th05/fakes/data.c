#include "tests/th05/fakes/data.h"

#include "tests/th05/sound.h"
#include "th05/assets/loaders/data.h"

static bool m_FailMount;

void FakeData_FailMount(const bool fail)
{
    m_FailMount = fail;
}

RESULT Data_MountArchives(VFS *const files)
{
    FAIL_IF(m_FailMount, "Damaged archive");
    TestSound_MountFiles(files, TEST_SOUND_VALID);
    return OK;
}
