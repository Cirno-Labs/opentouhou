#include "th01/assets/translator/apply.h"

#include "core/base/utils.h"
#include "pc98/translator/pi.h"

typedef struct {
    const char *path;
    PI_IMAGE *picture;
} M_PICTURE;

RESULT Translator_Apply(PROGRAM_ASSETS *const assets)
{
    // The pictures that keep the path of their loader. The stage
    // backgrounds take the paths that the stage groups name.
    PI_IMAGE *const sheets = assets->ending.sheets;
    const M_PICTURE pictures[] = {
        { "REIIDEN2.grp", &assets->title.title },
        { "REIIDEN3.grp", &assets->title.revealed },
        { "op_win.grp", &assets->title.window },
        { "GAME_O.GRP", &assets->name_entry.gameover },
        { "ED1A.GRP", &sheets[0] },
        { "ED1B.GRP", &sheets[1] },
        { "ED1C.GRP", &sheets[2] },
        { "ED1D.GRP", &sheets[3] },
        { "ED1E.GRP", &sheets[4] },
        { "ED2A.GRP", &sheets[5] },
        { "ED3A.GRP", &sheets[6] },
        { "ED3B.GRP", &sheets[7] },
        { "ED4A.GRP", &sheets[8] },
        { "ED5A.GRP", &sheets[9] },
        { "ED5B.GRP", &sheets[10] },
        { "ED5C.GRP", &sheets[11] },
        { "ENDB_A.GRP", &sheets[12] },
        { "ENDB_B.GRP", &sheets[13] },
        { "ENDM_A.GRP", &sheets[14] },
    };
    for (size_t i = 0; i < ARRAY_SIZE(pictures); i++) {
        const M_PICTURE *const entry = &pictures[i];
        TranslatorPi_Edits(entry->path, entry->picture);
    }
    GAMEPLAY_ASSETS *const gameplay = &assets->gameplay;
    for (int32_t i = 0; i < STAGE_GROUP_COUNT; i++) {
        const char *const path = gameplay->groups[i].background;
        TranslatorPi_Edits(path, &gameplay->backgrounds[i]);
    }
    return OK;
}
