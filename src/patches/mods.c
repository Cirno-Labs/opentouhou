#include "core/mods.h"

#include "patches/overlay.h"
#include "patches/select.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "core/io/locale.h"

#include <string.h>

#define M_MAX_LOCALES 8

// Lists the games that take patches, and how their files lie in a patch.
static const OVERLAY_GAME m_Games[] = {
    { .id = "th01" },
    { .id = "th02" },
    { .id = "th03" },
    { .id = "th04" },
    { .id = "th05" },
    { .id = "th06", .by_last_component = true },
    { .id = "th07", .by_last_component = true, .embeds_images = true },
    { .id = "th08", .by_last_component = true, .embeds_images = true },
    { .id = "th09", .by_last_component = true, .embeds_images = true },
    { .id = "th095", .by_last_component = true, .embeds_images = true },
    { .id = "th10", .by_last_component = true, .embeds_images = true },
    { .id = "th11", .by_last_component = true, .embeds_images = true },
};

static const OVERLAY_GAME *M_FindGame(const char *const id)
{
    for (size_t i = 0; i < ARRAY_SIZE(m_Games); i++) {
        if (strcmp(m_Games[i].id, id) == 0) {
            return &m_Games[i];
        }
    }
    return nullptr;
}

// Logs the description of selection line by line.
static void M_Log(const PATCH_SELECTION *const selection)
{
    char *const text = Patch_DescribeSelection(selection);
    for (char *line = text; *line != '\0';) {
        char *const end = strchr(line, '\n');
        *end = '\0';
        LOG_INFO("%s", line);
        line = end + 1;
    }
    Mem_Free(text);
}

// Returns the names of the patches that load, in load order and separated
// by commas, or nullptr when none loads. Mem_Free releases them.
static char *M_JoinLoads(const PATCH_SELECTION *const selection)
{
    char *ids = nullptr;
    for (int32_t i = 0; i < Patch_GetLoadCount(selection); i++) {
        const char *const name = Patch_GetLoad(selection, i)->name;
        char *const longer =
            ids == nullptr ? Str_Dup(name) : Str_Format("%s,%s", ids, name);
        Mem_Free(ids);
        ids = longer;
    }
    return ids;
}

RESULT Mods_Open(
    const char *const game_id, const FOLDERS *const folders,
    const INI *const settings, VFS *const files, VFS_SOURCE **const out)
{
    *out = nullptr;
    const OVERLAY_GAME *const game = M_FindGame(game_id);
    if (game == nullptr) {
        return OK;
    }
    LOCALE locales[M_MAX_LOCALES];
    PATCH_CHOICE choice = {
        .locales = locales,
        .locale_count = Locale_ListPreferred(locales, M_MAX_LOCALES),
    };
    Patch_ReadChoice(settings, &choice);
    char *dir = nullptr;
    MUST(Patch_GetDir(folders, &dir));
    PATCH_SELECTION *selection = nullptr;
    RESULT result = Patch_Select(dir, game_id, &choice, &selection);
    if (IS_OK(result)) {
        M_Log(selection);
        if (Patch_IsLanguageMissing(selection)) {
            LOG_WARNING(
                "[patches] language = %s names no installed language pack, "
                "so the game uses the original language",
                choice.language);
        }
        char *const ids = M_JoinLoads(selection);
        if (ids != nullptr) {
            result = Overlay_Open(dir, game, ids, files, out);
        }
        Mem_Free(ids);
    }
    Patch_FreeSelection(selection);
    Mem_Free(dir);
    return result;
}

RESULT Mods_OpenStack(
    const char *const game_id, const char *const dir, const char *const ids,
    VFS *const files, VFS_SOURCE **const out)
{
    *out = nullptr;
    const OVERLAY_GAME *const game = M_FindGame(game_id);
    FAIL_IF(game == nullptr, "%s takes no mods", game_id);
    return Overlay_Open(dir, game, ids, files, out);
}

RESULT Mods_GetDir(const FOLDERS *const folders, char **const out)
{
    return Patch_GetDir(folders, out);
}
