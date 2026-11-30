#include "th03/assets/battle.h"

#include <string.h>

RESULT Battle_LoadAssets(
    VFS *const files, const ALLOCATOR *const allocator,
    BATTLE_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    return OK;
}
