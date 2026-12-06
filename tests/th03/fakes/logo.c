#include "th03/assets/loaders/logo.h"

#include "tests/th03/fakes/fake.h"

#include <string.h>

RESULT LogoAssets_Load(
    VFS *const files, const ALLOCATOR *const allocator, BFNT *const out)
{
    Fake_Called("LogoAssets_Load");
    memset(out, 0, sizeof(*out));
    return OK;
}
