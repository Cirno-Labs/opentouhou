#include "tests/th02/fakes/fake.h"
#include "th02/opening/assets.h"

#include <string.h>

RESULT OpeningAssets_Load(
    VFS *files, TEXT_FONT *font, const ALLOCATOR *allocator,
    OPENING_ASSETS *assets)
{
    Fake_Called("OpeningAssets_Load");
    return Fake_GetReturn("OpeningAssets_Load", 0) != 0
        ? FAIL("OpeningAssets_Load fake failure")
        : OK;
}
