#include "tests/th01/th01_assets.h"
#include "th01/bosses/fights/kikuri.c"

const void *Th01TestAssets_Kikuri(
    const ALLOCATOR *const a, const TH01_TEST_BOSS_BACKING *const backing)
{
    const GAMEPLAY_ASSETS *const assets = backing->assets;
    uint8_t *const pixels = backing->pixels;
    uint8_t *const coverage = backing->coverage;
    const PI_IMAGE image = backing->image;
    KIKURI_ASSETS *const out = Allocator_AllocZ(a, sizeof(*out));
    out->souls = (BOS) { 32, 32, 3, pixels, coverage };
    out->tears = (BOS) { 16, 16, 3, pixels, coverage };
    out->ripples = (PTN) { .count = 1, .pixels = pixels };
    out->background = image;
    out->next_group = assets->groups[6];
    return out;
}
