#include "th03/screens/cutscene.h"

#include "tests/th03/fakes/fake.h"

#include <string.h>

RESULT Cutscene_Load(

    VFS *const files, const TEXT_FONT *const font, const TEXT_GLYPH gaiji[256],
    const ALLOCATOR *const allocator, CUTSCENE_ASSETS *const out)
{
    Fake_Called("Cutscene_Load");
    memset(out, 0, sizeof(*out));
    for (int32_t character = 0; character < 9; character++) {
        out->dialogue[character][0].count = 100 + character * 2;
        out->dialogue[character][1].count = 101 + character * 2;
        out->endings[character].count = 30 + character;
    }
    out->bonus.count = 40;
    return OK;
}

void Cutscene_Begin(
    const CUTSCENE_SCRIPT *const script, WAIT_CLOCK *const clock)
{
    Fake_Called("Cutscene_Begin");
    fake_Screens.script = script->count;
}

CUTSCENE_EVENTS Cutscene_Update(const INPUT_FRAME *const input)
{
    Fake_Called("Cutscene_Update");
    return fake_Screens.cutscene;
}
