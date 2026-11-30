#include "th03/assets/cutscene.h"

#include <string.h>

static CUTSCENE_SCRIPT M_Script(
    const ALLOCATOR *const allocator, const uint16_t tone)
{
    CUTSCENE_COMMAND *const commands =
        Allocator_AllocZ(allocator, 3 * sizeof(*commands));
    commands[0].kind = CUTSCENE_TONE;
    commands[0].value = tone;
    commands[1].kind = CUTSCENE_DELAY;
    commands[1].value = 16;
    commands[2].kind = CUTSCENE_END;
    return (CUTSCENE_SCRIPT) { commands, 3 };
}

RESULT Cutscene_LoadAssets(
    VFS *const files, const TEXT_FONT *const font, const TEXT_GLYPH gaiji[256],
    const ALLOCATOR *const allocator, CUTSCENE_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    for (size_t character = 0; character < 9; character++) {
        out->dialogue[character][0] = M_Script(allocator, 10 + character * 2);
        out->dialogue[character][1] = M_Script(allocator, 11 + character * 2);
        out->endings[character] = M_Script(allocator, 30 + character);
    }
    out->bonus = M_Script(allocator, 40);
    return OK;
}
