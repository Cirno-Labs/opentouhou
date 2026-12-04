#include "th03/scenes/stage_intro.h"

#include "tests/th03/fakes/fake.h"

#include <string.h>

RESULT StageIntro_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, STAGE_INTRO_ASSETS *const out)
{
    Fake_Called("StageIntro_Load");
    memset(out, 0, sizeof(*out));
    return OK;
}
