#include "th03/screens/selection.h"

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

void Selection_Begin(
    const SELECTION_ASSETS *const assets, const TEXT_GLYPH gaiji[256],
    SESSION *const session, WAIT_CLOCK *const clock, const SELECTION_KIND kind)
{
    Fake_Called("Selection_Begin");
    fake_Screens.selection_kind = kind;
}

SELECTION_KIND Selection_GetKind(void)
{
    return fake_Screens.selection_kind;
}

SELECTION_EVENTS Selection_Update(const INPUT_FRAME *const input)
{
    Fake_Called("Selection_Update");
    return fake_Screens.selection;
}
