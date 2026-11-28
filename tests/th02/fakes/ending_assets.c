#include "tests/th02/fakes/fake.h"
#include "th02/ending/assets.h"

#include <string.h>

RESULT EndingAssets_Load(
    VFS *files, const DRAW_TEXT_FONT *font, const ALLOCATOR *allocator,
    ENDING_ASSETS *out)
{
    Fake_Called("EndingAssets_Load");
    return Fake_GetReturn("EndingAssets_Load", 0) != 0
        ? FAIL("EndingAssets_Load fake failure")
        : OK;
}
