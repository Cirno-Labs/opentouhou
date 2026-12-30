#include "th01/assets/translator/apply.h"

#include "core/base/utils.h"
#include "pc98/translator/image.h"
#include "pc98/translator/pi.h"

typedef struct {
    const char *path;
    PI_IMAGE *picture;
} M_PICTURE;

// A CLEAR pixel turns the mask's pixel off, and a colored one sets it on
// when the color is light, as a one-bit sprite sheet reads its PNG.
static void M_PasteGrf(void *const target, const IMAGE *const source)
{
    GRF *const grf = target;
    for (size_t i = 0; i < (size_t)GRF_WIDTH * GRF_HEIGHT; i++) {
        const uint8_t *const rgba = &source->pixels[i * 4];
        const TRANSLATOR_PIXEL kind = TranslatorImage_Pixel(rgba);
        if (kind == TRANSLATOR_PIXEL_CLEAR) {
            grf->coverage[i] = 0;
        } else if (kind == TRANSLATOR_PIXEL_COLOR) {
            const bool red = rgba[0] >= 128;
            const bool green = rgba[1] >= 128;
            grf->coverage[i] = red && green && rgba[2] >= 128;
        }
    }
}

RESULT Translator_Apply(PROGRAM_ASSETS *const assets)
{
    PI_IMAGE *const sheets = assets->ending.sheets;
    const M_PICTURE pictures[] = {
        { "REIIDEN2.grp", &assets->title.title },
        { "REIIDEN3.grp", &assets->title.revealed },
        { "op_win.grp", &assets->title.window },
        { "GAME_O.GRP", &assets->name_entry.gameover },
        { "CLEAR3.GRP", &assets->gameplay.total.background },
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
    if (gameplay->hud.coverage != nullptr) {
        TranslatorImage_Load(
            "MASK.GRF", GRF_WIDTH, GRF_HEIGHT, true, M_PasteGrf,
            &gameplay->hud);
    }
    return OK;
}
