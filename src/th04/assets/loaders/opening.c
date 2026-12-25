#include "th04/assets/loaders/opening.h"

#include "th04/audio.h"
#include "th04/display/text.h"
#include "th04/high_scores.h"
#include "th04/session.h"

#include "core/base/assert.h"
#include "pc98/translator/bfnt.h"
#include "pc98/zun/math16.h"
#include "pc98/zun/palette.h"

#include <string.h>

static RESULT M_LoadBank(
    VFS *const files, const char *const name, const ALLOCATOR *const allocator,
    BFNT *const out)
{
    READER reader;
    MUST(Vfs_Open(files, name, VFS_STREAM, &reader));
    const RESULT result = Bfnt_Load(&reader, allocator, out);
    Reader_Close(&reader);
    return result;
}

RESULT OpeningAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, OPENING_ASSETS *const out)
{
    const SESSION *const session = g_Session;
    memset(out, 0, sizeof(*out));
    OPENING_ASSETS assets = {};
    assets.font = font;
    BFNT gaiji = {};
    MUST(M_LoadBank(files, "op/gameft.bft", allocator, &gaiji));
    TranslatorBfnt_Edits("op/gameft.bft", &gaiji, nullptr);
    MUST(FontAssets_LoadGaiji(&gaiji, assets.gaiji));
    if (!session->options.setup_complete) {
        MUST(SetupAssets_Load(files, font, allocator, &assets.setup));
    }
    if (!session->logo_shown) {
        MUST(Logo2_Load(files, allocator, &assets.logo));
    }
    MUST(TitleAssets_Load(files, allocator, &assets.title));
    MUST(M_LoadBank(files, "op/scnum.bft", allocator, &assets.score_numerals));
    MUST(M_LoadBank(files, "op/hi_m.bft", allocator, &assets.score_labels));
    FAIL_IF(
        assets.score_numerals.width != 16 || assets.score_numerals.height != 16
            || assets.score_numerals.count < 10
            || assets.score_numerals.bits_per_pixel != 4
            || assets.score_labels.width != 64
            || assets.score_labels.height != 16
            || assets.score_labels.count < 10
            || assets.score_labels.bits_per_pixel != 4,
        "Invalid OP ranking banks");
    MUST(MainMenuAssets_Load(files, font, allocator, &assets.menu));
    *out = assets;
    return OK;
}
