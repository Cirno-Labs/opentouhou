#include "th03/scenes/title.h"

#include "tests/th03/fakes/fake.h"

#include <string.h>

RESULT Title_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, TITLE_ASSETS *const out)
{
    Fake_Called("Title_Load");
    memset(out, 0, sizeof(*out));
    return OK;
}
