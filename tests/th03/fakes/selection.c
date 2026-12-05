#include "th03/scenes/selection.h"

#include "tests/th03/fakes/fake.h"

#include <string.h>

RESULT Selection_Load(

    VFS *const files, const ALLOCATOR *const allocator,
    SELECTION_ASSETS *const out)
{
    Fake_Called("Selection_Load");
    memset(out, 0, sizeof(*out));
    return OK;
}

void Selection_Init(void)
{
    Fake_Called("Selection_Init");
}
