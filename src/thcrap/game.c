#include "thcrap/game.h"

#include "core/base/string.h"
#include "core/base/utils.h"

#include <string.h>

static const THCRAP_GAME *const m_Games[] = {
    &g_ThcrapGameTh01, &g_ThcrapGameTh02, &g_ThcrapGameTh03, &g_ThcrapGameTh04,
    &g_ThcrapGameTh05, &g_ThcrapGameTh06, &g_ThcrapGameTh07, &g_ThcrapGameTh08,
    &g_ThcrapGameTh09, &g_ThcrapGameTh10,
};

const THCRAP_GAME *ThcrapGame_Find(const char *const id)
{
    for (size_t i = 0; i < ARRAY_SIZE(m_Games); i++) {
        if (strcmp(m_Games[i]->id, id) == 0) {
            return m_Games[i];
        }
    }
    return nullptr;
}

// Returns the last component of path.
static const char *M_GetName(const char *const path)
{
    const char *const slash = strrchr(path, '/');
    return slash != nullptr ? slash + 1 : path;
}

static PATCH_FILE_KIND M_Classify(
    const void *const data, const char *const path)
{
    return ThcrapGame_Classify(data, path);
}

PATCH_GAME ThcrapGame_GetPatchGame(const THCRAP_GAME *const game)
{
    PATCH_GAME patch_game = game->patch_game;
    patch_game.classify = M_Classify;
    patch_game.classify_data = game;
    return patch_game;
}

PATCH_FILE_KIND ThcrapGame_Classify(
    const THCRAP_GAME *const game, const char *const path)
{
    const char *const name = M_GetName(path);
    if (!Str_EndsWith(name, ".anm")) {
        return PATCH_FILE_DATA;
    }
    for (int32_t i = 0; i < game->interface_anm_count; i++) {
        if (Str_StartsWith(name, game->interface_anms[i])) {
            return PATCH_FILE_DATA;
        }
    }
    return PATCH_FILE_IGNORED;
}

const char *ThcrapGame_GetFallback(
    const THCRAP_GAME *const game, const char *const path)
{
    if (!game->names_by_last_component) {
        return nullptr;
    }
    const char *const name = M_GetName(path);
    return name != path ? name : nullptr;
}
