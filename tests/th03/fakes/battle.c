#include "th03/assets/battle.h"

#include <string.h>

static BFNT M_Patterns(
    const ALLOCATOR *const allocator, const int32_t width, const int32_t height,
    const int32_t count)
{
    return (BFNT) {
        .width = width,
        .height = height,
        .count = count,
        .bits_per_pixel = 4,
        .pixels = Allocator_AllocZ(allocator, (size_t)width * height * count),
    };
}

RESULT Battle_LoadAssets(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, BATTLE_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    for (uint8_t i = 0; i < 18; i++) {
        out->players[i] = M_Patterns(allocator, 32, 32, 9);
        out->bombs[i] = (SPRITE_BANK) {
            288, 184, 1,
            Allocator_AllocZ(allocator, 288 * 184 * sizeof(SPRITE_PIXEL))
        };
        out->portraits[i] = (SPRITE_BANK) {
            288, 184, 1,
            Allocator_AllocZ(allocator, 288 * 184 * sizeof(SPRITE_PIXEL))
        };
    }
    out->loss = M_Patterns(allocator, 64, 32, 4);
    out->round = M_Patterns(allocator, 32, 16, 22);
    out->rings = M_Patterns(allocator, 32, 16, 16);
    for (uint16_t i = 0; i < 256; i++) {
        out->gaiji[i].advance = 16;
    }
    const uint8_t *const script = Allocator_AllocZ(allocator, 1);
    out->formations.count = 2;
    for (uint8_t i = 0; i < 2; i++) {
        out->formations.items[i].count = 1;
        out->formations.items[i].scripts[0] = (ENEMY_SCRIPT) { script, 1 };
    }
    return OK;
}
