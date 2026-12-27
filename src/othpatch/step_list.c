#include "othpatch/context.h"
#include "othpatch/step.h"
#include "patches/format.h"
#include "patches/language.h"

#include <string.h>

// Returns the index of the first installed patch name of any game, or -1.
static int32_t M_FindFirst(
    const PATCH_MANAGER *const manager, const char *const name)
{
    for (int32_t i = 0; i < PatchManager_GetCount(manager); i++) {
        if (strcmp(PatchManager_Get(manager, i)->name, name) == 0) {
            return i;
        }
    }
    return -1;
}

static bool M_IsInstalled(
    const PATCH_MANAGER *const manager, const char *const name)
{
    return M_FindFirst(manager, name) >= 0;
}

// Returns whether listed has files for a game of run, or for every game.
static bool M_IsForGames(
    const PATCH_LISTED *const listed, const APP_CONTEXT *const run)
{
    if (listed->games.count == 0 || run->games.count == 0) {
        return true;
    }
    for (int32_t i = 0; i < run->games.count; i++) {
        if (PatchFormat_HasName(&listed->games, run->games.items[i])) {
            return true;
        }
    }
    return false;
}

// Returns " [oth06 oth07]", the products of games, when games is not every
// game of run, or "". The string comes from the arena of run.
static const char *M_NoteGames(
    const APP_CONTEXT *const run, const PATCH_NAMES *const games)
{
    if (games->count == 0 || games->count >= run->games.count) {
        return "";
    }
    const char *note = " [";
    for (int32_t i = 0; i < games->count; i++) {
        char product[GAME_NAME_SIZE];
        Game_GetProductName(games->items[i], product);
        note = Console_Format(
            run->arena, "%s%s%s", note, i > 0 ? " " : "", product);
    }
    return Console_Format(run->arena, "%s]", note);
}

static void M_PrintLanguageLine(
    FILE *const out, const char *const code, const char *const title,
    const char *const games, const bool in_use, const bool installed)
{
    fprintf(
        out, "  %-8s %s%s%s\n", code, title, games,
        in_use //
            ? " (in use)"
            : installed //
                ? " (installed)"
                : "");
}

static bool M_List(APP_CONTEXT *const run)
{
    FILE *const out = run->out;
    ARENA *const arena = run->arena;
    const RESULT opened = App_OpenPatches(run);
    if (!IS_OK(opened)) {
        Console_Fail(
            out, opened, "Could not read the patches folder: %s.",
            opened.message);
        return false;
    }
    const PATCH_LISTED *listed;
    int32_t listed_count;
    const RESULT fetched =
        PatchManager_ListPatches(run->manager, &listed, &listed_count);
    if (!IS_OK(fetched)) {
        Console_Fail(
            out, fetched, "Could not download the patch list: %s.",
            fetched.message);
        return false;
    }
    const char *const code = StepPatches_ReadLanguage(run);
    const bool original = code != nullptr && StepPatches_IsOriginal(code);
    const PATCH_LISTED *const in_use = code != nullptr && !original
        ? StepPatches_FindLanguageOfCode(listed, listed_count, code)
        : nullptr;
    const PATCH_LISTED **packs;
    const int32_t pack_count =
        StepPatches_SortPacks(listed, listed_count, arena, &packs);
    fprintf(out, "Languages for %s:\n", StepPatches_ListProducts(run));
    bool listed_original = false;
    for (int32_t i = 0; i < pack_count; i++) {
        if (!M_IsForGames(packs[i], run)) {
            continue;
        }
        const char *const pack_code = StepPatches_GetPackCode(packs[i]);
        if (!listed_original
            && strcmp(PATCH_LANGUAGE_ORIGINAL, pack_code) < 0) {
            M_PrintLanguageLine(
                out, PATCH_LANGUAGE_ORIGINAL, APP_ORIGINAL_TITLE, "", original,
                false);
            listed_original = true;
        }
        M_PrintLanguageLine(
            out, pack_code, StepPatches_GetLanguageName(packs[i], run->arena),
            M_NoteGames(run, &packs[i]->games), in_use == packs[i],
            M_IsInstalled(run->manager, packs[i]->name));
    }
    if (!listed_original) {
        M_PrintLanguageLine(
            out, PATCH_LANGUAGE_ORIGINAL, APP_ORIGINAL_TITLE, "", original,
            false);
    }

    int32_t offered = 0;
    for (int32_t i = 0; i < listed_count; i++) {
        if (listed[i].language != nullptr || !M_IsForGames(&listed[i], run)) {
            continue;
        }
        if (offered++ == 0) {
            fprintf(out, "Mods for %s:\n", StepPatches_ListProducts(run));
        }
        const char *const mark =
            M_IsInstalled(run->manager, listed[i].name) ? " (installed)" : "";
        const char *const games = M_NoteGames(run, &listed[i].games);
        if (strcmp(listed[i].title, listed[i].name) != 0) {
            fprintf(
                out, "  %-8s %s%s%s\n", listed[i].name, listed[i].title, games,
                mark);
        } else {
            fprintf(out, "  %s%s%s\n", listed[i].name, games, mark);
        }
    }

    int32_t mods = 0;
    const int32_t count = PatchManager_GetCount(run->manager);
    for (int32_t i = 0; i < count; i++) {
        const PATCH_ENTRY *const entry = PatchManager_Get(run->manager, i);
        if (entry->role != PATCH_ROLE_MOD
            || M_FindFirst(run->manager, entry->name) != i) {
            continue;
        }
        if (mods++ == 0) {
            fputs("Installed mods:\n", out);
        }
        PATCH_NAMES games;
        Array_Create(&games, Arena_Allocator(arena));
        for (int32_t j = i; j < count; j++) {
            const PATCH_ENTRY *const other = PatchManager_Get(run->manager, j);
            if (strcmp(other->name, entry->name) == 0) {
                Array_Append(&games, other->game);
            }
        }
        const char *const note = M_NoteGames(run, &games);
        if (strcmp(entry->title, entry->name) != 0) {
            fprintf(out, "  %s (%s)%s\n", entry->title, entry->name, note);
        } else {
            fprintf(out, "  %s%s\n", entry->name, note);
        }
    }
    if (mods == 0) {
        fputs("Installed mods: none\n", out);
    }
    return true;
}

const APP_STEP g_StepList = { .run = M_List };
